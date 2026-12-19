#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    // the actor's Transceiver component is inline here; the game's sender id is its id at +8
    constexpr uintptr_t TransceiverOffset = 0x378;

    constinit Callbacks<kc_game_message_fn> messages;

    // the delivery sites have the receiver in x0 and the game's message block in x1
    void Deliver(kc_regs* r, bool reply) {
        void* receiver = reinterpret_cast<void*>(r->x[0]);
        const kc_game_message* m = reinterpret_cast<const kc_game_message*>(r->x[1]);
        messages.Run(receiver, m, reply);
    }

    // 1.4.3 sets up the normal call only where it does not inline it: the receiver is still in x22, the message on
    // the stack
    void DeliverNormal(kc_regs* r, void*) {
        if (game::build != game::Build::V143) return Deliver(r, false);
        messages.Run(reinterpret_cast<void*>(r->x[22]), reinterpret_cast<const kc_game_message*>(r->sp), false);
    }
    void DeliverReply(kc_regs* r, void*) { Deliver(r, true); }

    // the game's send key: target transceiver id, message type, reply flag at +8
    struct SendKey {
        uint32_t to;
        uint32_t type;
        uint8_t reply;
        uint8_t pad[3];
    };
    static_assert(sizeof(SendKey) == 0xc);

    void* Transceiver(void* actor) { return static_cast<char*>(actor) + TransceiverOffset; }

    int32_t Send(void* from, uint32_t to, uint32_t type, const void* payload) {
        void* transceiver = Transceiver(from);
        const SendKey key = {to, type, 0, {}};
        return At<int32_t (*)(void*, const SendKey*, const void*)>(game::MessageSend)(transceiver, &key, payload);
    }
}
}

using kc::At;

int kc_on_message(kc_plugin* p, kc_game_message_fn fn, void* user) {
    int r = kc::On(p, kc::messages, 0, fn, user);
    if (r == KC_OK && kc::messages.count == 1) {
        r = kc::AddInline(&kc::core, kc::game::DeliverNormal, kc::CoreOrder, kc::DeliverNormal, nullptr);
        if (r == KC_OK) r = kc::AddInline(&kc::core, kc::game::DeliverReply, kc::CoreOrder, kc::DeliverReply, nullptr);
        if (r != KC_OK) kc::messages.count = 0;
    }
    return r;
}

int32_t kc_message_send(void* from, uint32_t to, uint32_t type) {
    if (!from) return -1;
    return kc::Send(from, to, type, nullptr);
}

int32_t kc_message_send_block(void* from, uint32_t to, uint32_t type, const void* data, uint32_t size) {
    if (!from || !data || !size) return -1;
    void* transceiver = kc::Transceiver(from);
    void* heap = At<void* (*)(void*)>(kc::game::TransceiverHeap)(transceiver);
    void* block = heap ? At<void* (*)(uint32_t, void*, uint64_t)>(kc::game::BlockAlloc)(size, heap, 0) : nullptr;
    if (!block) return -1;
    memcpy(block, data, size);
    return kc::Send(from, to, type, block);
}
