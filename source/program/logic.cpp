#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    constinit Callbacks<kc_logic_fn> logicRun;

    // the logic board is the pointer at actor+0x30; its byte at +0x980 bit 2 says whether writes go through
    constexpr uintptr_t ActorComponents = 0x228, LogicRoot = 0x180, LogicBoard = 0x30;
    constexpr uintptr_t BoardEnabled = 0x980;
    constexpr uint8_t BoardWritable = 4;
    constexpr uintptr_t BoolCount = 0x198, BoolData = 0x1a0, BoolQueue = 0x990;

    int32_t BoolIndex(void* board, uint32_t key) { return At<int32_t (*)(void*, uint32_t, int, int)>(game::LogicBoolIndex)(board, key, 1, 0); }

    // 1.4.3 inlines the bool lookup: the key's index, checked against the section's count
    const uint8_t* BoolValue(void* board, uint32_t key) {
        if (game::LogicBoolValue) return At<const uint8_t* (*)(void*, uint32_t)>(game::LogicBoolValue)(board, key);
        const int32_t i = BoolIndex(board, key);
        if (i < 0 || Field<int32_t>(board, BoolCount) <= i) return nullptr;
        const uint8_t* data = Field<const uint8_t*>(board, BoolData);
        return data ? data + i : nullptr;
    }

    // a Logic node reaches its instance board through node+8 (the instance) and instance+0x20
    constexpr uintptr_t NodeInstance = 0x8, InstanceBoard = 0x20;
    constexpr uintptr_t InstanceGetBool = 0x178, InstanceSetBool = 0x40;

    constexpr size_t MaxStamps = 64;
    struct Stamp {
        void* actor;
        uint64_t frame;
    };
    constinit Stamp stamps[MaxStamps];

    template <typename F> F Slot(void* obj, uintptr_t offset) {
        return reinterpret_cast<F>((*static_cast<void***>(obj))[offset / 8]);
    }

    void* InstanceBoardOfNode(void* node) {
        void* instance = node ? Field<void*>(node, NodeInstance) : nullptr;
        return instance ? Field<void*>(instance, InstanceBoard) : nullptr;
    }

    // an actor whose update runs a map logic graph has its root at component table +0x180
    bool HasLogic(void* actor) {
        void* table = Field<void*>(actor, ActorComponents);
        return table && Field<void*>(table, LogicRoot);
    }

    // +0x30 holds other things on actors without map logic
    void* LogicBoardOf(void* actor) { return actor && HasLogic(actor) ? Field<void*>(actor, LogicBoard) : nullptr; }

    // true the first time an actor is seen in the current frame; the two game sites both run the graph, so this
    // keeps the callbacks to one call per actor per frame. Game thread. The oldest stamp is evicted when the table is full.
    bool FirstThisFrame(void* actor) {
        const uint64_t now = kc_frame();
        Stamp* free = nullptr;
        Stamp* oldest = &stamps[0];
        for (Stamp& s : stamps) {
            if (s.actor == actor) {
                if (s.frame == now) return false;
                s.frame = now;
                return true;
            }
            if (!s.actor) {
                if (!free) free = &s;
            } else if (s.frame < oldest->frame) {
                oldest = &s;
            }
        }
        Stamp* slot = free ? free : oldest;
        slot->actor = actor;
        slot->frame = now;
        return true;
    }

    void LogicRunSite(kc_regs* r, void*) {
        void* actor = reinterpret_cast<void*>(r->x[0]);
        if (actor && HasLogic(actor) && FirstThisFrame(actor)) logicRun.Run(actor);
    }
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

bool kc_logic_flag_get(void* actor, const char* name, bool* out) {
    return kc_logic_flag_get_typed(actor, KC_BB_SHARED, name, out);
}

bool kc_logic_flag_set(void* actor, const char* name, bool value) {
    return kc_logic_flag_set_typed(actor, KC_BB_SHARED, name, value);
}

bool kc_logic_flag_get_typed(void* owner, int type, const char* name, bool* out) {
    if (!owner || !name || !out) return false;
    if (type == KC_BB_INSTANCE) {
        void* board = kc::InstanceBoardOfNode(owner);
        if (!board) return false;
        *out = kc::Slot<bool (*)(void*, const char**)>(board, kc::InstanceGetBool)(board, &name);
        return true;
    }
    if (type != KC_BB_SHARED) return false;
    void* board = kc::LogicBoardOf(owner);
    if (!board) return false;
    const uint8_t* v = kc::BoolValue(board, kc::Hash(name));
    if (!v) return false;
    *out = *v != 0;
    return true;
}

bool kc_logic_flag_set_typed(void* owner, int type, const char* name, bool value) {
    if (!owner || !name) return false;
    if (type == KC_BB_INSTANCE) {
        void* board = kc::InstanceBoardOfNode(owner);
        if (!board) return false;
        kc::Slot<void (*)(void*, const char**, bool)>(board, kc::InstanceSetBool)(board, &name, value);
        return true;
    }
    if (type != KC_BB_SHARED) return false;
    void* board = kc::LogicBoardOf(owner);
    if (!board || !(Field<uint8_t>(board, kc::BoardEnabled) & kc::BoardWritable)) return false;
    const uint32_t key = kc::Hash(name);
    const int32_t index = kc::BoolIndex(board, key);
    if (index < 0) return false;
    const uint8_t v = value;
    if (game::LogicBoolSet) At<void (*)(void*, uint32_t, const uint8_t*)>(game::LogicBoolSet)(board, key, &v);
    else At<void (*)(void*, int32_t, const uint8_t*)>(game::LogicBoolQueue)(Field<void*>(board, kc::BoolQueue), index, &v);
    return true;
}

int kc_on_logic_run(kc_plugin* p, kc_logic_fn fn, void* user) {
    const int r = kc::On(p, kc::logicRun, 0, fn, user);
    if (r != KC_OK || kc::logicRun.count != 1) return r;
    int armed = kc::AddInline(&kc::core, game::LogicRunActor, kc::CoreOrder, kc::LogicRunSite, nullptr);
    if (armed == KC_OK) armed = kc::AddInline(&kc::core, game::LogicRunActorUpdate, kc::CoreOrder, kc::LogicRunSite, nullptr);
    if (armed == KC_OK && game::build == game::Build::V143) armed = kc::ForceSlotCall(game::ActorUpdateInlined);
    if (armed != KC_OK) kc::logicRun.count = 0;
    return armed;
}
