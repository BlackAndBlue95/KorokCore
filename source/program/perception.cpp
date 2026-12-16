#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t MaxCallbacks = 32;
    constexpr uint32_t Senses = 6;
    constexpr uint32_t TargetSlots = 0x12;
    constexpr uint32_t DoActionUsers = 8;
    constexpr uint32_t DoActionTypes = 0x40;
    constexpr uint16_t NoiseTag = 0x200;
    constexpr uint16_t TerrorTag = 0x300;
    constexpr uint16_t TargetOptTag = 0x100;
    constexpr uint32_t Invalid = 1;

    constinit Callbacks<kc_prompt_fn, MaxCallbacks> prompts;

    void* Receiver(void* actor) { return actor ? At<void* (*)(void*)>(game::ReceiverOf)(actor) : nullptr; }
    void* Emitter(void* actor) { return actor ? At<void* (*)(void*)>(game::EmitterOf)(actor) : nullptr; }
    void* TargetRef(void* actor) { return actor ? At<void* (*)(void*)>(game::TargetRefOf)(actor) : nullptr; }

    // the attention sender and the player's receiver hang off the actor's component table
    void* Component(void* actor, uintptr_t offset) {
        void* table = actor ? Field<void*>(actor, 0x228) : nullptr;
        return table ? Field<void*>(table, offset) : nullptr;
    }

    // the emitter's object is 0x20 into the emitter component
    void* EmitterObject(void* actor) {
        void* e = kc::Emitter(actor);
        return e ? static_cast<char*>(e) + 0x20 : nullptr;
    }

    uint64_t (*PromptNext)(void*, uint32_t);
    uint64_t PromptAccepted(void* player, uint32_t flag) {
        prompts.Run(player, flag);
        return PromptNext(player, flag);
    }
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

int32_t kc_perceived(void* actor, uint32_t sense, kc_perceived_fn fn, void* user) {
    void* receiver = kc::Receiver(actor);
    if (!receiver || sense >= kc::Senses || !fn) return -1;
    void* list = Field<void*>(receiver, 0x40 + 8 * sense);
    if (!list) return 0;
    const uint32_t which = Field<uint32_t>(list, 0x40) < 2 ? Field<uint32_t>(list, 0x40) : 0;
    const uint32_t count = Field<uint32_t>(list, which * 0x20 + 0x48);
    void** entries = Field<void**>(list, which * 0x20 + 0x50);
    int32_t called = 0;
    for (uint32_t i = 0; entries && i < count; i++) {
        void* entry = entries[i];
        if (At<bool (*)(void*, void*)>(game::SenseFilter)(list, entry)) continue;
        fn(entry, user);
        called++;
    }
    return called;
}

bool kc_eqs_flee(void* actor, const float from[3], float radius, float out[3]) {
    float base[3];
    if (!actor || !from || !out || !(radius > 0.0f) || !kc_actor_pos(actor, base)) return false;
    alignas(8) float target[3] = {from[0], from[1], from[2]};
    alignas(8) float search = radius;
    alignas(8) bool valid = false;
    alignas(8) float spot[3] = {};
    alignas(8) char owner[0x200] = {};
    alignas(8) char context[0x10] = {};
    alignas(8) char node[0x50] = {};
    Field<void*>(context, 0x08) = owner;
    Field<void*>(owner, 0x1f8) = actor;
    Field<void*>(node, 0x08) = context;
    Field<uintptr_t>(node, 0x20) = reinterpret_cast<uintptr_t>(base);
    Field<uintptr_t>(node, 0x30) = reinterpret_cast<uintptr_t>(target);
    Field<uintptr_t>(node, 0x38) = reinterpret_cast<uintptr_t>(&search);
    Field<uintptr_t>(node, 0x40) = reinterpret_cast<uintptr_t>(&valid);
    Field<uintptr_t>(node, 0x48) = reinterpret_cast<uintptr_t>(spot);
    At<void (*)(void*)>(game::EqsFleeBuild)(node);
    if (!valid) return false;
    memcpy(out, spot, sizeof spot);
    return true;
}

uint32_t kc_perceived_target(void* entry) { return entry ? Field<uint32_t>(entry, 0x64) : 0xffffffff; }

bool kc_sense_scale(void* actor, uint32_t sense, float scale) {
    void* receiver = kc::Receiver(actor);
    if (!receiver || sense >= kc::Senses) return false;
    At<void (*)(void*, uint32_t, float)>(game::SenseScaleSet)(receiver, sense, scale);
    return true;
}

bool kc_perceive_enable(void* actor, bool on) {
    void* receiver = kc::Receiver(actor);
    if (!receiver) return false;
    uint16_t& flags = Field<uint16_t>(receiver, 0x34);
    flags = uint16_t((flags & 0xfffe) | (on ? 1 : 0));
    return true;
}

bool kc_emit_enable(void* actor, bool on) {
    void* object = kc::EmitterObject(actor);
    if (!object) return false;
    const uint32_t key = *At<const uint32_t*>(game::EmitterKey);
    At<void (*)(void*, const uint32_t*, bool)>(game::EmitEnable)(object, &key, on);
    return true;
}

bool kc_noise(void* actor, float level, bool loud, bool high_frequency, uint32_t target_id, const float last_pos[3]) {
    void* object = kc::EmitterObject(actor);
    if (!object || !last_pos) return false;
    alignas(8) char desc[0x20] = {};
    Field<uint16_t>(desc, 0x00) = kc::NoiseTag;
    Field<float>(desc, 0x04) = level;
    Field<uint32_t>(desc, 0x08) = target_id;
    memcpy(desc + 0x0c, last_pos, 3 * sizeof(float));
    Field<uint8_t>(desc, 0x18) = uint8_t((loud ? 1 : 0) | (high_frequency ? 2 : 0));
    At<void (*)(void*, const void*)>(game::EmitNoise)(object, desc);
    return true;
}

bool kc_terror(void* actor, float level, int32_t emit_type, float radius, const float offset[3]) {
    void* object = kc::EmitterObject(actor);
    if (!object || !offset || emit_type < 0 || emit_type > 31) return false;
    alignas(8) char desc[0x40] = {};
    Field<uint16_t>(desc, 0x00) = kc::TerrorTag;
    Field<float>(desc, 0x04) = level;
    Field<int32_t>(desc, 0x08) = -1;
    Field<uint8_t>(desc, 0x19) = 1;
    Field<uint32_t>(desc, 0x1c) = 1u << emit_type;
    Field<float>(desc, 0x20) = radius;
    memcpy(desc + 0x24, offset, 3 * sizeof(float));
    At<void (*)(void*, const void*)>(game::EmitTerror)(object, desc);
    return true;
}

bool kc_target_perceive(void* actor, int32_t slot, void* target, uint8_t param, uint32_t sense) {
    void* ref = kc::TargetRef(actor);
    if (!ref || !target || slot < 0 || uint32_t(slot) >= kc::TargetSlots) return false;
    void* info = At<void* (*)(void*, uint32_t)>(game::TargetSlotOf)(ref, uint32_t(slot));
    alignas(8) char opt[8] = {};
    Field<uint16_t>(opt, 0x00) = kc::TargetOptTag;
    Field<uint8_t>(opt, 0x02) = param;
    Field<uint32_t>(opt, 0x04) = sense;
    // the game takes the target as an actor link, as the set-target node holds it
    alignas(8) uint8_t link[kc::ActorLinkSize] = {};
    kc::InitActorLink(link);
    const bool linked = At<bool (*)(void*, void*, uint32_t)>(game::ActorLinkSet)(link, target, 0);
    if (linked) At<void (*)(void*, void*, const void*)>(game::TargetSetInfo)(info, link, opt);
    At<void (*)(void*)>(game::ActorLinkRelease)(link);
    return linked;
}

bool kc_attention(void* actor, uint32_t do_action, uint32_t user, bool on) {
    void* sender = kc::Component(actor, 0x130);
    if (!sender || user >= kc::DoActionUsers || !do_action || do_action >= kc::DoActionTypes) return false;
    At<void (*)(void*, uint32_t, uint32_t, uint32_t)>(game::AttentionDoAction)(sender, user, do_action, on ? 0 : 1);
    return true;
}

bool kc_attention_sender(void* actor, bool on) {
    void* sender = kc::Component(actor, 0x130);
    if (!sender) return false;
    uint32_t* flags = &Field<uint32_t>(sender, 0x20);
    uint32_t old = __atomic_load_n(flags, __ATOMIC_RELAXED);
    uint32_t next;
    do {
        next = (old & ~kc::Invalid) | (on ? 0u : kc::Invalid);
    } while (!__atomic_compare_exchange_n(flags, &old, next, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED));
    return true;
}

bool kc_attention_reserve(void* actor, uint32_t do_action, void* sender_link) {
    void* receiver = kc::Component(actor, 0x128);
    if (!receiver || !sender_link) return false;
    At<void (*)(void*, uint32_t, void*)>(game::AttentionReserve)(receiver, do_action, sender_link);
    return true;
}

int kc_on_prompt_accept(kc_plugin* p, kc_prompt_fn fn, void* user) {
    return kc::On(p, kc::prompts, 0, fn, user, game::PromptAccept, reinterpret_cast<void*>(kc::PromptAccepted),
                  reinterpret_cast<void**>(&kc::PromptNext));
}
