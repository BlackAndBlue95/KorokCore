#include <atomic>
#include <cmath>
#include <cstring>

#include "core.hpp"

using kc::At;
using kc::Field;
namespace game = kc::game;

namespace kc {
namespace {
    constexpr size_t MaxCallbacks = 32;
    constexpr uintptr_t ChildIndex = 0x1e;          // selector node: the current child (byte)
    constexpr uintptr_t ChildCount = 0x94;          // selector node: the child link count (byte)
    constexpr uintptr_t PlayerHolder = 0x228;
    constexpr uintptr_t PlayerSlot = 0x3a8;         // holder slot of the player component
    constexpr uintptr_t StaminaBlock = 0x1388;
    constexpr uintptr_t TemperatureValue = 0x14c;
    constexpr uintptr_t LockWord = 0x28;
    constexpr uintptr_t BuffDisabled = 0x1a8;
    constexpr uintptr_t SlowMotionReason = 0x130c;  // u32
    constexpr uintptr_t SlowMotionActive = 0x1314;  // u8, the start's flag argument; the end clears it
    constexpr uint32_t FlurryReason = 5;
    constexpr int32_t JustAvoidAttackVerb = 144;
    constexpr int TemperatureLock = 35;
    constexpr uint32_t StaminaSetKind = 0x4b240002;
    constexpr uint32_t SlowMotionFlag = 1;

    // the game's request for stamina and energy; the payload's 8 bytes hold the float in the high word
    struct Message {
        int32_t from;
        uint32_t kind;
        int32_t to;
        int32_t unused;
        const void* payload;
    };
    static_assert(sizeof(Message) == 0x18);

    struct Pair {
        uint32_t pad;
        float value;
    };

    // a 24-byte result, returned through x8
    struct Sret {
        void* a;
        void* b;
        void* c;
    };

    void* OwnerOf(void* node) { return At<void* (*)(void*)>(game::NodeActor)(node); }
    void* PlayerComp(void* actor) { return actor ? kc_component(actor, KC_COMPONENT_PLAYER) : nullptr; }

    // the Main selector node, captured from the player AI's chooser
    constinit std::atomic<void*> mainNode{nullptr};

    // the name of child index i, read from the node's link table the way the game's child lookup reads it
    const char* ChildName(void* node, uint32_t index) {
        if (!node || index >= Field<uint8_t>(node, ChildCount)) return nullptr;
        using Get = void* (*)(void*);
        void* table = reinterpret_cast<Get>(static_cast<void**>(*static_cast<void* const*>(node))[0x98 / 8])(node);
        if (!table) return nullptr;
        char* links = static_cast<char*>(Field<void*>(Field<void*>(Field<void*>(node, 0x8), 0x10), 0x10));
        const uint32_t k = Field<uint8_t>(table, 0x95) + index;
        const int32_t entry = Field<int32_t>(table, 0xa4 + 4 * k);
        const int32_t name = Field<int32_t>(links + entry, 4);
        return links + Field<int32_t>(links, 0x24) + name;
    }

    void MainChooser(kc_regs* r, void*) {
        void* node = reinterpret_cast<void*>(r->x[0]);
        if (node && *static_cast<void* const*>(node) == At<void*>(game::MainSelectorVtable))
            mainNode.store(node, std::memory_order_relaxed);
    }

    Callbacks<kc_state_fn, MaxCallbacks> states;

    // runs before the switch, so the node still holds the old child
    void Switched(kc_regs* r, void*) {
        void* node = reinterpret_cast<void*>(r->x[0]);
        const uint32_t to = static_cast<uint32_t>(r->x[1] & 0xff);
        if (!node || to == 0xff || *static_cast<void* const*>(node) != At<void*>(game::MainSelectorVtable)) return;
        const uint32_t from = Field<uint8_t>(node, ChildIndex);
        if (from != to) states.Run(ChildName(node, from), ChildName(node, to));
    }

    Callbacks<kc_flurry_fn, MaxCallbacks> flurry;

    void FlurryStart(kc_regs* r, void*) { flurry.Run(OwnerOf(reinterpret_cast<void*>(r->x[0])), true); }
    void FlurryEnd(kc_regs* r, void*) { flurry.Run(OwnerOf(reinterpret_cast<void*>(r->x[0])), false); }
}

// the chooser hook is always in, so kc_player_state has the node without a state callback
void StartPlayer() { AddInline(&core, game::MainChooser, CoreOrder, MainChooser, nullptr); }

int OnState(const kc_plugin* p, kc_state_fn fn, void* user) {
    int r = On(p, states, 0, fn, user);
    if (r == KC_OK && states.count == 1 && (r = AddInline(&core, game::NodeSwitch, CoreOrder, Switched, nullptr)) != KC_OK)
        states.count = 0;
    return r;
}

int OnFlurry(const kc_plugin* p, kc_flurry_fn fn, void* user) {
    int r = On(p, flurry, 0, fn, user);
    if (r == KC_OK && flurry.count == 1) {
        if ((r = AddInline(&core, game::FlurryStart, CoreOrder, FlurryStart, nullptr)) != KC_OK ||
            (r = AddInline(&core, game::FlurryEnd, CoreOrder, FlurryEnd, nullptr)) != KC_OK)
            flurry.count = 0;
    }
    return r;
}

const char* PlayerState() {
    void* node = mainNode.load(std::memory_order_relaxed);
    if (!node || OwnerOf(node) != kc_player_actor()) return nullptr;
    return ChildName(node, Field<uint8_t>(node, ChildIndex));
}

bool SetTemperatureLock(void* actor, bool on) {
    void* comp = PlayerComp(actor);
    if (!comp) return false;
    uint64_t& word = Field<uint64_t>(comp, LockWord);
    const uint64_t bit = uint64_t(1) << TemperatureLock;
    if (on) word |= bit;
    else word &= ~bit;
    return true;
}
}

const char* kc_player_state(void) { return kc::PlayerState(); }

int kc_on_player_state(kc_plugin* p, kc_state_fn fn, void* user) { return kc::OnState(p, fn, user); }

bool kc_stamina_add(float delta) {
    void* comp = kc::PlayerComp(kc_player_actor());
    if (!comp) return false;
    At<void (*)(void*, float)>(game::StaminaAdd)(comp, delta);
    return true;
}

bool kc_stamina_set(float value) {
    void* comp = kc::PlayerComp(kc_player_actor());
    if (!comp) return false;
    const kc::Pair pair = {0, value};
    const kc::Message msg = {-1, kc::StaminaSetKind, -1, 0, &pair};
    return At<uint32_t (*)(void*, const kc::Message*)>(game::StaminaSet)(static_cast<char*>(comp) + kc::StaminaBlock, &msg) & 1;
}

bool kc_buff_flag(void* actor, uint32_t bit) {
    void* weapon = actor ? At<void* (*)(void*)>(game::WeaponComp)(actor) : nullptr;
    if (!weapon) return false;
    const kc::Sret sret = At<kc::Sret (*)(void*)>(game::BuffList)(static_cast<char*>(weapon) + 0x20);
    void* list = sret.a;
    if (!list) return false;
    void* object = At<void* (*)(void**)>(game::BuffGet)(&list);
    if (!object) return false;
    return At<uint32_t (*)(void**, uint32_t)>(game::BuffBit)(&object, bit) & 1;
}

bool kc_buff_disable(void* actor) {
    void* ref = actor ? At<void* (*)(void*)>(game::BuffRef)(actor) : nullptr;
    if (!ref) return false;
    Field<uint8_t>(ref, kc::BuffDisabled) = 1;
    return true;
}

bool kc_player_warp(const float m[12]) {
    void* actor = kc_player_actor();
    if (!actor || !m) return false;
    At<void (*)(void*, const float*)>(game::PlayerWarp)(actor, m);
    return true;
}

int kc_on_flurry(kc_plugin* p, kc_flurry_fn fn, void* user) { return kc::OnFlurry(p, fn, user); }

bool kc_flurry_active(void* actor) {
    void* comp = kc::PlayerComp(actor);
    return comp && Field<uint32_t>(comp, kc::SlowMotionReason) == kc::FlurryReason && Field<uint8_t>(comp, kc::SlowMotionActive);
}

bool kc_slow_motion(uint32_t reason, float scale, bool on) {
    void* comp = kc::PlayerComp(kc_player_actor());
    if (!comp) return false;
    if (on) At<void (*)(void*, const uint32_t*, float, uint32_t)>(game::SlowMotion)(comp, &reason, scale, kc::SlowMotionFlag);
    else At<void (*)(void*)>(game::SlowMotionEnd)(comp);
    return true;
}

bool kc_respawn_point(float out[3]) {
    void* actor = kc_player_actor();
    void* holder = actor ? Field<void*>(actor, kc::PlayerHolder) : nullptr;
    if (!holder || !Field<void*>(holder, kc::PlayerSlot) || !out) return false;
    const float* pos = At<const float* (*)(void*)>(game::RestartPos)(static_cast<char*>(holder) + kc::PlayerSlot);
    if (!pos) return false;
    memcpy(out, pos, 3 * sizeof(float));
    return true;
}

bool kc_respawn_yaw(float* out) {
    void* actor = kc_player_actor();
    void* holder = actor ? Field<void*>(actor, kc::PlayerHolder) : nullptr;
    if (!holder || !Field<void*>(holder, kc::PlayerSlot) || !out) return false;
    *out = At<float (*)(void*)>(game::RestartYaw)(static_cast<char*>(holder) + kc::PlayerSlot);
    return true;
}

bool kc_player_temperature(float* out) {
    void* actor = kc_player_actor();
    void* world = actor ? At<void* (*)(void*)>(game::Temperature)(actor) : nullptr;
    if (!world || !out) return false;
    const float t = Field<float>(world, kc::TemperatureValue);
    if (std::isnan(t)) return false;
    *out = t;
    return true;
}

bool kc_player_temperature_lock(bool on) { return kc::SetTemperatureLock(kc_player_actor(), on); }

bool kc_flurry_force(void) {
    void* player = kc_player_actor();
    return player && kc_action_verb(player, 0, kc::JustAvoidAttackVerb);
}
