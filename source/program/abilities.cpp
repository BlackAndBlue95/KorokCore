#include <cmath>
#include <cstring>

#include "core.hpp"
#include "hash.hpp"

using kc::At;
using kc::Field;
namespace game = kc::game;

namespace kc {
namespace {
    constexpr size_t KindCount = 9;
    // link positions in the special power selector, by kc_ability; 0 is no child (None, Map)
    constexpr uint32_t AbilityChild[KindCount] = {0, 1, 4, 3, 2, 6, 5, 0, 7};
    // the GameData enum that holds the chosen power, and the hash of each value's name
    constexpr uint32_t PowerEnum = 0xf6e7eacd;
    constexpr uint32_t PowerName[KindCount] = {
        Hash("None"), Hash("UltraHand"), Hash("OneTouchBond"), Hash("CeilingClipper"), Hash("ReverseRecorder"),
        Hash("AutoBuilder"), Hash("SheikahCamera"), Hash("Map"), Hash("Amiibo"),
    };
    constexpr uintptr_t ChildIndex = 0x1e;
    constexpr uintptr_t ReceiverSlot = 0x480;
    constexpr uintptr_t ReceiverForbid = 0x20;
    constexpr uint64_t ForbidAll = 4;
    constexpr uintptr_t IntegratorSlot = 0x328;
    // what 1.2.1's EnergyOf and IntegratorOf look up before their cast
    constexpr uint32_t EnergySystem = 0x1f;
    constexpr uintptr_t IntegratorObject = 0xb48;
    constexpr uintptr_t EquipmentSlot = 0x230;
    constexpr uintptr_t PlayerHolder = 0x228;
    constexpr uintptr_t EnergyFlags = 0xe8;
    constexpr uint8_t EnergyAllowFill = 0x2;
    constexpr uint8_t EnergyForbidFill = 0x10;
    constexpr uint32_t EnergySetKind = 0x334e0002;
    constexpr uint32_t EnergyFillKind = 3;
    constexpr size_t BondParamBytes = 0x30;
    constexpr size_t BondMatrixBytes = 0x30;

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

    void* OwnerOf(void* node) { return At<void* (*)(void*)>(game::NodeActor)(node); }
    void* HolderOf(void* actor) { return actor ? Field<void*>(actor, PlayerHolder) : nullptr; }
    void* ReceiverOf(void* actor) { return actor ? At<void* (*)(void*)>(game::Receiver)(actor) : nullptr; }
    // the game's receiver tests take the address of the holder's slot, not the receiver itself
    void* ReceiverSlotOf(void* actor) {
        void* holder = HolderOf(actor);
        return holder && Field<void*>(holder, ReceiverSlot) ? static_cast<char*>(holder) + ReceiverSlot : nullptr;
    }

    void* EnergyOf() {
        void* system = *At<void**>(game::SystemScene);
        if (game::build == game::Build::V143) return Typed(SceneSystem(system, EnergySystem), game::EnergyKey);
        return system ? At<void* (*)(void*)>(game::EnergyOf)(system) : nullptr;
    }

    bool KindOf(uint32_t child, kc_ability* kind) {
        for (size_t i = 0; i < KindCount; i++) {
            if (AbilityChild[i] && AbilityChild[i] == child) {
                *kind = static_cast<kc_ability>(i);
                return true;
            }
        }
        return false;
    }

    Callbacks<kc_ability_fn> abilities;
    Callbacks<kc_ascend_fn> ascend;
    Callbacks<kc_attach_fn> attachments;

    // runs before the switch, so the node still holds the old child
    void SwitchedAbility(kc_regs* r, void*) {
        void* node = reinterpret_cast<void*>(r->x[0]);
        const uint32_t to = static_cast<uint32_t>(r->x[1] & 0xff);
        if (!node || to == 0xff || *static_cast<void* const*>(node) != At<void*>(game::SpecialPowerVtable)) return;
        const uint32_t from = Field<uint8_t>(node, ChildIndex);
        if (from == to) return;
        kc_ability kind;
        void* actor = OwnerOf(node);
        if (KindOf(from, &kind)) abilities.Run(kind, false, actor);
        if (KindOf(to, &kind)) abilities.Run(kind, true, actor);
    }

    void AscendEnter(kc_regs* r, void*) { ascend.Run(OwnerOf(reinterpret_cast<void*>(r->x[0])), true); }
    void AscendLeave(kc_regs* r, void*) { ascend.Run(OwnerOf(reinterpret_cast<void*>(r->x[0])), false); }

    void AttachDone(kc_regs* r, void*) { attachments.Run(reinterpret_cast<void*>(r->x[19]), reinterpret_cast<void*>(r->x[20])); }

    // the integrator is the linked actor's component: its holder's slot, then the game's lookup
    bool Integrator(void* actor, void (*op)(void*)) {
        void* holder = HolderOf(actor);
        void* link = holder ? Field<void*>(holder, IntegratorSlot) : nullptr;
        void* integrator = nullptr;
        if (game::build == game::Build::V143)
            integrator = link ? Typed(Field<void*>(link, IntegratorObject), game::IntegratorKey) : nullptr;
        else
            integrator = link ? At<void* (*)(void*)>(game::IntegratorOf)(link) : nullptr;
        if (!integrator) return false;
        op(integrator);
        return true;
    }

    // the bond's parameter block, as the game's node fills it
    void FillBondParam(float* p, const float pos[3]) {
        p[0] = 1.0f;
        p[3] = pos[0];
        p[5] = 1.0f;
        p[7] = pos[1];
        p[10] = 1.0f;
        p[11] = pos[2];
    }
}

}

int kc_on_ability(kc_plugin* p, kc_ability_fn fn, void* user) {
    int r = kc::On(p, kc::abilities, 0, fn, user);
    if (r != KC_OK || kc::abilities.count != 1) return r;
    r = kc::AddInline(&kc::core, kc::game::NodeSwitchTo, kc::CoreOrder, kc::SwitchedAbility, nullptr);
    // 1.4.3 also inlines the switch into its selector's wrapper, past the wrapper's checks; x0 and x1 still hold node and child
    if (r == KC_OK && kc::game::NodeSwitchInlined)
        r = kc::AddInline(&kc::core, kc::game::NodeSwitchInlined, kc::CoreOrder, kc::SwitchedAbility, nullptr);
    if (r != KC_OK) kc::abilities.count = 0;
    return r;
}

int kc_on_ascend(kc_plugin* p, kc_ascend_fn fn, void* user) {
    int r = kc::On(p, kc::ascend, 0, fn, user);
    if (r == KC_OK && kc::ascend.count == 1) {
        if ((r = kc::AddInline(&kc::core, kc::game::AscendEnter, kc::CoreOrder, kc::AscendEnter, nullptr)) == KC_OK)
            r = kc::AddInline(&kc::core, kc::game::AscendLeave, kc::CoreOrder, kc::AscendLeave, nullptr);
        if (r != KC_OK) kc::ascend.count = 0;
    }
    return r;
}

int kc_on_attach_complete(kc_plugin* p, kc_attach_fn fn, void* user) {
    int r = kc::On(p, kc::attachments, 0, fn, user);
    if (r == KC_OK && kc::attachments.count == 1 && (r = kc::AddInline(&kc::core, kc::game::AttachStored, kc::CoreOrder, kc::AttachDone, nullptr)) != KC_OK)
        kc::attachments.count = 0;
    return r;
}

bool kc_combined(void* actor) {
    if (!actor) return false;
    void* ref = actor;
    if (At<uint32_t (*)(void**)>(game::CombinedSelf)(&ref) & 1) return true;
    void* receiver = kc::ReceiverOf(actor);
    if (!receiver) return false;
    const uint32_t flagged = At<uint32_t (*)(void*)>(game::ManipulatedWithFlag)(receiver);
    const uint32_t unflagged = At<uint32_t (*)(void*)>(game::ManipulatedNoFlag)(receiver);
    return (flagged | unflagged) & 1;
}

bool kc_ability_grabbed(void* actor) {
    void* slot = kc::ReceiverSlotOf(actor);
    return slot && At<uint32_t (*)(void*)>(game::ReceiverGrabbed)(slot) & 1;
}

bool kc_ability_manipulated(void* actor) {
    void* slot = kc::ReceiverSlotOf(actor);
    return slot && At<uint32_t (*)(void*)>(game::ReceiverManipulated)(slot) & 1;
}

bool kc_ability_rewinding(void* actor) {
    void* slot = kc::ReceiverSlotOf(actor);
    return slot && At<uint32_t (*)(void*)>(game::ReceiverRewinding)(slot) & 1;
}

bool kc_rewound(void* actor) {
    void* receiver = kc::ReceiverOf(actor);
    return receiver && At<uint32_t (*)(void*)>(game::ReceiverRewound)(receiver) & 1;
}

uint32_t kc_ability_state(void* actor) {
    uint32_t state = 0;
    if (kc_ability_grabbed(actor)) state |= KC_ABILITY_STATE_GRABBED;
    if (kc_ability_manipulated(actor)) state |= KC_ABILITY_STATE_MANIPULATED;
    if (kc_ability_rewinding(actor)) state |= KC_ABILITY_STATE_REWINDING;
    if (kc_rewound(actor)) state |= KC_ABILITY_STATE_REWOUND;
    return state;
}

bool kc_ability_forbid(void* actor, bool on) {
    void* receiver = kc::ReceiverOf(actor);
    if (!receiver) return false;
    uint64_t& flags = Field<uint64_t>(receiver, kc::ReceiverForbid);
    if (on) flags |= kc::ForbidAll;
    else flags &= ~kc::ForbidAll;
    return true;
}

bool kc_integrator_fire(void* actor) {
    return kc::Integrator(actor, [](void* i) { At<void (*)(void*)>(game::IntegratorFire)(i); });
}

bool kc_integrator_ignore(void* actor) {
    return kc::Integrator(actor, [](void* i) { At<void (*)(void*)>(game::IntegratorIgnore)(i); });
}

bool kc_special_power_user(void* actor, bool on) {
    void* comp = actor ? At<void* (*)(void*)>(game::SpecialPowerUser)(actor) : nullptr;
    if (!comp) return false;
    At<void (*)(void*, bool)>(game::SetSpecialPowerUser)(comp, on);
    return true;
}

bool kc_bond_create(void* actor, void* other, uint32_t self_id, uint32_t other_id, const float pos[3]) {
    void* receiver = kc::ReceiverOf(actor);
    void* self = actor ? At<void* (*)(void*)>(game::PhysicsComponent)(actor) : nullptr;
    void* slot = self ? At<void* (*)(void*, uint32_t)>(game::BondSelfSlot)(self, self_id) : nullptr;
    if (!receiver || !slot || !other || !pos) return false;
    // the check fills a 3x4 matrix
    alignas(16) float check[12] = {NAN};
    At<void (*)(void*, float*)>(game::BondCheck)(slot, check);
    if (std::isnan(check[0])) return false;
    void* owner = At<void* (*)(void*)>(game::BondOtherOwner)(other);
    void* other_comp = owner ? At<void* (*)(void*, uint32_t)>(game::BondOtherSlot)(owner, other_id) : nullptr;
    if (!other_comp) return false;
    alignas(16) float matrix[kc::BondMatrixBytes / sizeof(float)];
    memcpy(matrix, At<const void*>(game::BondMatrix), kc::BondMatrixBytes);
    alignas(16) float param[kc::BondParamBytes / sizeof(float)] = {};
    kc::FillBondParam(param, pos);
    At<void (*)(void*, uint32_t, void*, const float*, const float*)>(game::BondCreate)(receiver, self_id, other_comp, matrix, param);
    return true;
}

bool kc_bond_remove_all(void* actor) {
    void* receiver = kc::ReceiverOf(actor);
    if (!receiver) return false;
    At<void (*)(void*, uint32_t, uint32_t)>(game::BondRemoveAll)(receiver, 0, 0);
    return true;
}

bool kc_attachment_on(void* actor, uint32_t slot, bool on) {
    void* holder = kc::HolderOf(actor);
    void* equipment = holder ? Field<void*>(holder, kc::EquipmentSlot) : nullptr;
    if (!equipment) return false;
    if (on) {
        bool value = true;
        At<void (*)(void*, bool*, uint32_t)>(game::AttachOn)(equipment, &value, slot);
    } else {
        At<void (*)(void*, uint32_t)>(game::AttachOff)(equipment, slot);
    }
    return true;
}

bool kc_energy_set(float value) {
    void* energy = kc::EnergyOf();
    if (!energy || !(Field<uint8_t>(energy, kc::EnergyFlags) & kc::EnergyAllowFill)) return false;
    const kc::Pair pair = {0, value};
    const kc::Message msg = {-1, kc::EnergySetKind, -1, 0, &pair};
    return At<uint32_t (*)(void*, const kc::Message*)>(game::EnergySet)(static_cast<char*>(energy) + 0x18, &msg) & 1;
}

bool kc_energy_capacity(float* out) { return kc_flag_get_float(game::EnergyCapacity, -1, out); }

bool kc_energy_capacity_set(float value) { return kc_flag_set_float(game::EnergyCapacity, -1, value); }

bool kc_energy_fill(void) {
    void* energy = kc::EnergyOf();
    if (!energy) return false;
    At<void (*)(void*, uint32_t)>(game::EnergyFill)(energy, kc::EnergyFillKind);
    return true;
}

bool kc_energy_fill_forbid(bool on) {
    void* energy = kc::EnergyOf();
    if (!energy) return false;
    uint8_t& flags = Field<uint8_t>(energy, kc::EnergyFlags);
    if (on) flags |= kc::EnergyForbidFill;
    else flags &= ~kc::EnergyForbidFill;
    return true;
}

kc_ability kc_ability_selected(void) {
    uint32_t value = 0;
    if (!kc_flag_get_enum(kc::PowerEnum, -1, &value)) return KC_ABILITY_NONE;
    for (size_t i = 0; i < kc::KindCount; i++) {
        if (kc::PowerName[i] == value) return static_cast<kc_ability>(i);
    }
    return KC_ABILITY_NONE;
}

bool kc_ability_select(kc_ability power) {
    if (static_cast<size_t>(power) >= kc::KindCount) return false;
    return kc_flag_set_enum(kc::PowerEnum, -1, kc::PowerName[power]);
}

bool kc_ability_start(kc_ability power) { return kc_ability_select(power) && kc_input_press(KC_PAD_L, 1); }
