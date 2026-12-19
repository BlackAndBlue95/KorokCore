#include "core.hpp"

using kc::At;
using kc::Field;
namespace game = kc::game;

namespace kc {
namespace {
    constexpr uint32_t EquipUserRef = 47;
    constexpr uint32_t MemoryRef = 79;
    constexpr uint32_t ArmorRef = 11;
    constexpr uint32_t WeaponRef = 138;
    constexpr uint32_t LifeRef = 72;
    constexpr uint32_t KindSlot = 3;
    constexpr uint32_t LastHeldSlot = 4;
    constexpr uint32_t KindComponent = 35;
    constexpr uint32_t KindValue = 4;
    constexpr uint32_t ArmorSeriesCount = 45;
    constexpr uint32_t ArmorPieces = 12;
    constexpr uintptr_t SlotStride = 0x18;
    constexpr uintptr_t WeaponLink = 0x20;
    constexpr uintptr_t ArmorLink = 0xe0;
    constexpr uintptr_t LifeRecord = 0x1830;
    constexpr uintptr_t LifeValue = 8;
    constexpr uintptr_t LifeOwner = 0x18;
    constexpr size_t NameSize = 0x40;

    // the drop node's request block: origin NaN lets the game place the drop; 0x70 bytes
    struct DropRequest {
        float origin;
        uint8_t pad0[0x3c - 4];
        float offset[3];
        float velocity[3];
        float angular[3];
        int32_t owner;
        uint8_t reserved[2];
        uint8_t preserve;
        uint8_t pad1[0x70 - 0x67];
    };

    // the game's name buffer: data points at the bytes, capacity is their count; the game copies at most capacity - 1
    // bytes and ends them with a zero
    struct NameText {
        char* data;
        int32_t capacity;
        char bytes[NameSize];
    };

    void MakeBaseName(NameText& t, const char* src) {
        t.data = t.bytes;
        t.capacity = NameSize;
        t.bytes[0] = 0;
        At<void (*)(NameText*, const char**)>(game::NameBase)(&t, &src);
    }

    void StoreActor(void* actor, void* user) { *static_cast<void**>(user) = actor; }

    struct WeaponQuery {
        uint32_t type;
    };

    void WeaponOfLink(void* actor, void* user) {
        void* weapon = kc_component(actor, WeaponRef);
        static_cast<WeaponQuery*>(user)->type = At<uint32_t (*)(void**)>(game::WeaponType)(&weapon);
    }

    struct ArmorQuery {
        const char* name;
    };

    void ArmorOfLink(void* actor, void* user) {
        void* armor = kc_component(actor, ArmorRef);
        if (!armor) return;
        const uint32_t index = At<uint32_t (*)(void**)>(game::ArmorSeriesIndex)(&armor);
        if (index > ArmorSeriesCount) return;
        static_cast<ArmorQuery*>(user)->name = At<const char* const*>(game::ArmorSeriesNames)[index];
    }

    struct KindQuery {
        uint32_t kind;
    };

    void KindOfLink(void* actor, void* user) {
        if (kc_component(actor, KindComponent)) static_cast<KindQuery*>(user)->kind = KindValue;
    }

    constinit Callbacks<kc_durability_fn> durability;

    uint64_t (*DurabilityNext)(void*);
    uint64_t DurabilityHook(void* life) {
        const uint64_t r = DurabilityNext(life);
        void* record = Field<void*>(life, LifeRecord);
        if (durability.count && record) durability.Run(Field<void*>(life, LifeOwner), Field<int32_t>(record, LifeValue));
        return r;
    }

    // a slot holds something while its actor link is valid; 1.4.3 has no wrapper, and out-of-range slots read slot 0
    constexpr uintptr_t EquipSlots = 0x20, EquipSlotSize = 0x18;
    constexpr uint32_t EquipSlotCount = 8;

    bool Occupied(void* equip, uint32_t slot) {
        if (game::build != game::Build::V143) return At<bool (*)(void*, uint32_t)>(game::EquipOccupied)(equip, slot);
        void* link = static_cast<char*>(equip) + EquipSlots + (slot < EquipSlotCount ? slot : 0) * EquipSlotSize;
        return At<uint32_t (*)(void*)>(game::LinkValid)(link) & 1;
    }
}
}

uint32_t kc_weapon_type(void* actor, uint32_t slot) {
    void* equip = kc_component(actor, kc::EquipUserRef);
    if (!equip || slot > kc::KindSlot) return 0;
    if (slot == kc::KindSlot) {
        kc::KindQuery k = {0};
        kc_with_link(static_cast<char*>(equip) + slot * kc::SlotStride + kc::WeaponLink, kc::KindOfLink, &k);
        return k.kind;
    }
    kc::WeaponQuery q = {0};
    kc_with_link(static_cast<char*>(equip) + slot * kc::SlotStride + kc::WeaponLink, kc::WeaponOfLink, &q);
    return q.type;
}

namespace kc {
// the counters only: the life message, applied outside an enemy's own update, adds the life instead of setting it
bool SetHeldLife(const char* name, int32_t value) {
    void* player = kc_player_actor();
    bool set = false;
    for (uint32_t s = 0; player && s <= LastHeldSlot; ++s) {
        void* held = kc_equipped(player, s);
        if (held && !strcmp(kc_actor_name(held), name)) set = SetLifeCounters(held, value) || set;
    }
    return set;
}
}

void* kc_equipped(void* actor, uint32_t slot) {
    void* equip = kc_component(actor, kc::EquipUserRef);
    if (!equip || slot > kc::LastHeldSlot) return nullptr;
    void* held = nullptr;
    kc_with_link(static_cast<char*>(equip) + slot * kc::SlotStride + kc::WeaponLink, kc::StoreActor, &held);
    return held;
}

bool kc_equip_create(void* actor, uint32_t slot, const char* name, uint32_t state, const char* attach, uint32_t effect_type, uint32_t effect_value) {
    void* comp = kc_component(actor, kc::EquipUserRef);
    const uint32_t internal = kc_equip_slot(slot);
    if (!comp || !internal || !name || !*name) return false;

    kc::NameText base;
    kc::MakeBaseName(base, name);
    const char* baseName = base.data;

    kc::NameText attachText;
    const char* attachName = nullptr;
    const bool hasAttach = attach && *attach;
    if (hasAttach) {
        kc::MakeBaseName(attachText, attach);
        attachName = attachText.data;
    }
    const char* const* attachArg = hasAttach ? &attachName : At<const char* const*>(game::EmptyName);

    At<void (*)(void*, uint32_t, const char* const*, uint32_t, int32_t, int32_t, const char* const*, uint32_t, uint32_t, uint32_t, bool, int32_t)>(
        game::EquipCreate)(comp, internal, &baseName, state, -1, -1, attachArg, 1, effect_type, effect_value, false, -1);
    return true;
}

bool kc_drop_equipment(void* actor, uint32_t slot, const kc_drop_params* params) {
    void* equip = kc_component(actor, kc::EquipUserRef);
    if (!equip || !params || !kc::Occupied(equip, slot)) return false;

    void* root = *At<void**>(game::DropRateRoot);
    void* a = root ? Field<void*>(root, 0xc8) : nullptr;
    void* rateObj = a ? Field<void*>(a, 0xc0) : nullptr;
    if (!rateObj) return false;
    if (params->memory && kc_component(actor, kc::MemoryRef)) At<void (*)(void*, uint32_t)>(game::DropMemoryUnlink)(actor, slot);
    const float scale = Field<float>(rateObj, 0x70) < 1.0f ? *At<float*>(game::DropSlowScale) : 1.0f;

    kc::DropRequest r = {};
    r.origin = __builtin_nanf("");
    r.owner = -1;
    r.preserve = 1;
    for (int i = 0; i < 3; ++i) {
        r.offset[i] = params->offset[i];
        r.velocity[i] = params->velocity[i] * scale;
    }
    r.angular[0] = 0.25f * scale;
    r.angular[1] = 0.5f * scale * *At<float*>(game::DropSpinScale);
    r.angular[2] = 0.25f * scale;

    At<void (*)(void*, uint32_t, float*, float*)>(game::DropVectors)(equip, slot, r.velocity, r.angular);
    At<void (*)(void*, kc::DropRequest*, uint32_t, uint32_t, uint8_t, uint32_t)>(game::EquipDrop)(equip, &r, slot, 0, params->weapon_flag ? 1 : 0, 0);
    return true;
}

bool kc_durability(void* actor, int32_t* out) {
    void* table = actor ? Field<void*>(actor, 0x228) : nullptr;
    if (!table || !out) return false;
    void** life = &Field<void*>(table, 0xb8 + 8 * kc::LifeRef);
    if (!*life) return false;
    *out = At<int32_t (*)(void**)>(game::LifeRead)(life);
    return true;
}

int kc_on_durability(kc_plugin* p, kc_durability_fn fn, void* user) {
    return kc::On(p, kc::durability, 0, fn, user, kc::game::DurabilityNotify, reinterpret_cast<void*>(kc::DurabilityHook), reinterpret_cast<void**>(&kc::DurabilityNext));
}

const char* kc_armor_series(void* actor, uint32_t piece) {
    void* equip = kc_component(actor, kc::EquipUserRef);
    if (!equip || piece >= kc::ArmorPieces) return nullptr;
    kc::ArmorQuery q = {nullptr};
    kc_with_link(static_cast<char*>(equip) + kc::ArmorLink + piece * kc::SlotStride, kc::ArmorOfLink, &q);
    return q.name;
}

uint32_t kc_equip_slot(uint32_t value) { return At<uint32_t (*)(uint32_t)>(kc::game::EquipSlot)(value); }
