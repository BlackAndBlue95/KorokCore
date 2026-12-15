#include <atomic>
#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constinit std::atomic<void*> player;

    void* Life(void* actor) { return kc_component(actor, KC_COMPONENT_LIFE); }

    struct LifeMessage {
        int32_t life;
        int32_t maxLife;
        int32_t extraLife;
        int32_t breakLife;
        uint16_t flags;
    };

    struct Message {
        int32_t from;
        uint32_t type;
        int32_t to;
        const void* payload;
    };
    static_assert(sizeof(Message) == 0x18);

    // flags as the game's set-life nodes use them: 0x10 adds the max
    bool SendLife(void* actor, const LifeMessage& m) {
        void* life = Life(actor);
        if (!life) return false;
        const Message msg = {-1, 0x46030000, -1, &m};
        void** vt = *static_cast<void***>(life);
        reinterpret_cast<void (*)(void*, const Message*)>(vt[0x90 / 8])(life, &msg);
        return true;
    }
}

void SeenPlayer(void* actor) { player.store(actor, std::memory_order_relaxed); }

void ForgetActor(void* actor) {
    void* p = player.load(std::memory_order_relaxed);
    if (!actor || p == actor) player.compare_exchange_strong(p, nullptr, std::memory_order_relaxed);
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

void* kc_player_actor(void) { return kc::player.load(std::memory_order_relaxed); }

bool kc_actor_pos(void* actor, float out[3]) {
    if (!actor || !out) return false;
    memcpy(out, &Field<float>(actor, 0x2b4), 3 * sizeof(float));
    return true;
}

bool kc_actor_rot(void* actor, float out[9]) {
    if (!actor || !out) return false;
    memcpy(out, &Field<float>(actor, 0x2c0), 9 * sizeof(float));
    return true;
}

void* kc_component(void* actor, uint32_t index) {
    void* c = actor && index < 145 ? Field<void*>(actor, 0x228) : nullptr;
    return c ? Field<void*>(c, 0xb8 + 8 * index) : nullptr;
}

bool kc_life_get(void* actor, int32_t* out) {
    void* life = kc::Life(actor);
    void* v = life && out ? Field<void*>(life, 0x1830) : nullptr;
    if (!v) return false;
    *out = Field<int32_t>(v, 8);
    return true;
}

bool kc_life_set(void* actor, int32_t life, int32_t extra_life, int32_t break_life) {
    return kc::SendLife(actor, {life, 0, extra_life, break_life, 0x281});
}

bool kc_life_set_max(void* actor, int32_t life, int32_t max_life, int32_t extra_life, int32_t break_life) {
    return kc::SendLife(actor, {life, max_life, extra_life, break_life, 0x291});
}

bool kc_delete(void* actor, uint32_t reason) {
    return actor && (At<uint32_t (*)(void*, uint32_t)>(game::ActorRequestDelete)(actor, reason) & 1);
}

bool kc_kill(void* actor, uint32_t reason) {
    void* death = kc_component(actor, KC_COMPONENT_DEATH);
    if (!death) return false;
    At<void (*)(void*, uint32_t, void*, uint32_t)>(game::DeathRequest)(death, reason, nullptr, 0);
    return true;
}

bool kc_spawn(const char* name, const float pos[3], const float rot[9], const char* tag, kc_handle* handle) {
    void* creator = name && pos && handle ? **At<void***>(game::ActorCreator) : nullptr;
    if (!creator) return false;
    alignas(16) char info[0xa0] = {};
    memcpy(info, pos, 3 * sizeof(float));
    memcpy(info + 0xc, rot ? static_cast<const void*>(rot) : *At<const void**>(game::IdentityRotation), 9 * sizeof(float));
    memcpy(info + 0x30, *At<const void**>(game::UnitScale), 3 * sizeof(float));
    Field<const char*>(info, 0x40) = tag ? tag : "";
    info[0x90] = 1;   // position is valid
    using Create = void (*)(void*, const char**, void*, void*, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
    At<Create>(game::CreateActor)(creator, &name, info, handle->data, 0, 0, 0, 0, 0, 0, 0);
    return true;
}

void* kc_spawned(kc_handle* handle) {
    if (!handle) return nullptr;
    void* entry = Field<void*>(handle->data, 0x10);
    return entry && Field<int32_t>(handle->data, 0x18) != -1 ? Field<void*>(entry, 0x40) : nullptr;
}

void kc_release(kc_handle* handle) {
    if (!handle) return;
    if ((At<uint32_t (*)(void*)>(game::HandleAlive)(handle->data) & 1) && !(At<uint32_t (*)(void*)>(game::HandleFailed)(handle->data) & 1))
        At<void (*)(void*, uint32_t)>(game::HandleRelease)(handle->data, 1);
}
