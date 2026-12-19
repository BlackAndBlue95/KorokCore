#include <cstring>

#include "core.hpp"
#include "hash.hpp"

using kc::At;
using kc::Field;
namespace game = kc::game;

namespace kc {
namespace {
    constexpr uint32_t BsaRef = 20;
    // a spawn handle's actor link
    constexpr uintptr_t HandleLink = 0x8;
    constexpr uint32_t AISchedule = 8;
    constexpr uint32_t SageUnsummonMessage = 0x22771b19;
    constexpr uintptr_t TalkedByte = 0x104;
    constexpr uint8_t TalkedBusyBit = 1u << 0;
    constexpr uint8_t TalkedBit = 1u << 3;
    constexpr uint8_t TalkedSetBit = 1u << 2;
    constexpr uint32_t HaveTalkedHash = 0x81fb8547;
    constexpr uintptr_t ScheduleOwnerOffset = 0x18;
    constexpr uintptr_t ActorNameOffset = 0x18;
    constexpr uintptr_t HolderOffset = 0x228;
    constexpr uintptr_t HolderStateOffset = 0xf0;
    constexpr uintptr_t StateValueOffset = 0x28;
    constexpr int32_t TalkedStateFirst = 7;
    constexpr uint32_t TalkedStateCount = 2;
    constexpr uintptr_t AffiliationTypeOffset = 0x28;
    // the rider's order: bits at +0xf8 (0x8000 is the move), the target at +0x10c and the gear at +0x118
    constexpr uintptr_t OrderBits = 0xf8, OrderTarget = 0x10c, OrderGear = 0x118;
    constexpr uint64_t OrderMove = 0x8000;
    constexpr int32_t MoveGearMin = 1, MoveGearMax = 3;
    constexpr uintptr_t HorseSpeedRow = 0x34;
    constexpr int32_t HorseSpeedRows = 5, HorseGears = 4;
    // the bsa state record: five current state ids from +0x84; the game has 0x11c states and 64 flag bits
    constexpr uintptr_t BsaCurrent = 0x84;
    constexpr uint32_t BsaFlagBits = 64;

    // a GameData reference as the game passes it: entry, index, valid byte
    struct GameRef {
        void* entry;
        uint32_t index;
        uint8_t valid;
    };

    void* GameMgr() {
        return *At<void**>(game::GameDataMgr);
    }

    bool GameRefChild(void* gmd, GameRef* out, const GameRef* parent, uint32_t hash) {
        return At<bool (*)(void*, GameRef*, const GameRef*, uint32_t)>(game::StructChild)(gmd, out, parent, hash);
    }
}
}

bool kc_sage_unsummon(void* actor) {
    void* bsa = actor ? kc_component(actor, kc::BsaRef) : nullptr;
    if (!bsa) return false;
    const uint32_t message = kc::SageUnsummonMessage;
    At<void (*)(void*, const uint32_t*)>(kc::game::BsaPush)(bsa, &message);
    return true;
}

int32_t kc_sage_type(void* actor) {
    if (!actor) return -1;
    void* param = At<void* (*)(void*)>(kc::game::SageParam)(actor);
    if (!param) return -1;
    // 1.2.1 returns the type, 1.4.3 a pointer to it
    if (kc::game::build != kc::game::Build::V143) return static_cast<int32_t>(At<uint32_t (*)(void*)>(kc::game::SageParamItem)(param));
    const uint32_t* type = At<const uint32_t* (*)(void*)>(kc::game::SageParamItem)(param);
    return type ? static_cast<int32_t>(*type) : -1;
}

namespace {
    constexpr uint32_t SageItem = 22;
    constexpr uintptr_t SageFormationOffset = 0xf50;
    constexpr uintptr_t SageFollowMaskOffset = 0x10b0;
    constexpr uint32_t SageFollowBits = 32;
    constexpr uint32_t SageTypeCount = 6;

    void* SageMgr() {
        void* scene = *At<void**>(game::SystemScene);
        if (game::build == game::Build::V143) return kc::Typed(kc::SceneSystem(scene, SageItem), game::SageMgrKey);
        return scene ? At<void* (*)(void*, uint32_t)>(game::SystemItem)(scene, SageItem) : nullptr;
    }
}

bool kc_sage_slot(uint32_t* out) {
    void* mgr = out ? SageMgr() : nullptr;
    if (!mgr) return false;
    *out = Field<uint32_t>(mgr, SageFormationOffset);
    return true;
}

bool kc_sage_command(kc_sage_kind kind, float x, float z, uint32_t value, bool flag) {
    if (kind == KC_SAGE_FOLLOW && value >= SageFollowBits) return false;
    if (kind == KC_SAGE_BRAKE_AWAY && value >= SageTypeCount) return false;
    void* mgr = SageMgr();
    if (!mgr) return false;
    switch (kind) {
    case KC_SAGE_WARP:
        At<void (*)(void*, float, float)>(game::SageWarp)(mgr, x, z);
        At<void (*)(void*)>(game::SageFormationStep)(mgr);
        return true;
    case KC_SAGE_WARP_SOUL:
        At<void (*)(void*, float, float)>(game::SageWarpSoul)(mgr, x, z);
        return true;
    case KC_SAGE_FOLLOW: {
        const uint32_t bit = 1u << value;
        uint32_t& mask = Field<uint32_t>(mgr, SageFollowMaskOffset);
        if (flag) __atomic_fetch_or(&mask, bit, __ATOMIC_SEQ_CST);
        else __atomic_fetch_and(&mask, ~bit, __ATOMIC_SEQ_CST);
        return true;
    }
    case KC_SAGE_BRAKE_AWAY:
        At<void (*)(void*, uint32_t)>(game::SageBrakeAway)(mgr, value);
        return true;
    }
    return false;
}

namespace {
    constexpr uint32_t SageSoulFirstItem = 6;
    constexpr uint32_t SageSoulLastItem = 25;
    constexpr uint32_t SageSoulItems = 0x3e007c0;
    constexpr uint32_t SageSoulGateHash = 0x060890b0;
    constexpr uint32_t SageSoulElemHash = 0x42026d93;
    constexpr uint32_t SageSoulSetHash = 0xe2d35fd8;
    constexpr uint32_t HorseSystemItem = 21;
    constexpr uintptr_t PlayerDataCount = 0x50;
    constexpr uintptr_t PlayerDataItems = 0x58;
    constexpr uintptr_t HorseItemOffset = HorseSystemItem * 8;

    // the game's item name table, searched as its own lookup does: by pointer, then by text
    bool ItemNameIndex(const char* name, uint32_t* out) {
        void* table = kc::Global(game::ItemNames);
        if (!table) return false;
        const char* const* names = &Field<const char*>(table, game::ItemNamesAt);
        for (uint32_t i = 0; i < game::ItemNameCount; i++) {
            if (names[i] && (names[i] == name || !strcmp(names[i], name))) {
                *out = i;
                return true;
            }
        }
        return false;
    }
}

bool kc_sage_summon(const char* name) {
    if (!name) return false;
    uint32_t item = 0;
    if (!ItemNameIndex(name, &item)) return false;
    if (item < SageSoulFirstItem || item > SageSoulLastItem || !(SageSoulItems & (1u << item))) return false;
    void* gmd = kc::GameMgr();
    if (!gmd) return false;
    kc::GameRef gate = {nullptr, 0, 0};
    if (!At<bool (*)(void*, kc::GameRef*, uint32_t)>(game::StructFind)(gmd, &gate, SageSoulGateHash)) return false;
    kc::GameRef elem = {nullptr, 0, 0};
    if (!kc::GameRefChild(gmd, &elem, &gate, SageSoulElemHash)) return false;
    const uint32_t hash = At<const uint32_t*>(game::SageSoulHashes)[item - SageSoulFirstItem];
    kc::GameRef soul = {nullptr, 0, 0};
    if (!kc::GameRefChild(gmd, &soul, &elem, hash)) return false;
    At<void (*)(void*, bool, kc::GameRef*, uint32_t)>(game::StructSetBool)(gmd, true, &soul, SageSoulSetHash);
    return true;
}

bool kc_mount(void* rider, void* horse, uint32_t kind, uint32_t seat) {
    void* comp = rider && horse ? At<void* (*)(void*)>(game::RiderComp)(rider) : nullptr;
    if (!comp) return false;
    alignas(8) uint8_t link[kc::ActorLinkSize] = {};
    kc::InitActorLink(link);
    bool mounted = false;
    if (At<bool (*)(void*, void*, uint32_t)>(game::ActorLinkSet)(link, horse, 0))
        mounted = At<bool (*)(void*, void*, uint32_t, uint32_t)>(game::Mount)(comp, link, kind, seat);
    At<void (*)(void*)>(game::ActorLinkRelease)(link);
    return mounted;
}

bool kc_mount_spawned(void* rider, kc_handle* mount, uint32_t kind, uint32_t seat) {
    void* comp = rider && kc_spawned(mount) ? At<void* (*)(void*)>(game::RiderComp)(rider) : nullptr;
    if (!comp) return false;
    return At<bool (*)(void*, void*, uint32_t, uint32_t)>(game::Mount)(comp, mount->data + kc::HandleLink, kind, seat);
}

bool kc_dismount(void* rider, uint32_t mode, bool flag) {
    void* comp = rider ? At<void* (*)(void*)>(game::RiderComp)(rider) : nullptr;
    if (!comp) return false;
    return At<bool (*)(void*, uintptr_t, bool)>(game::Dismount)(comp, mode, flag);
}

bool kc_bsa_states(void* actor, uint32_t out[KC_BSA_STATES]) {
    void* bsa = kc_component(actor, kc::BsaRef);
    void* record = nullptr;
    if (bsa && out)
        record = game::build == game::Build::V143 ? kc::Typed(bsa, game::BsaKey) : At<void* (*)(void**)>(game::BsaStates)(&bsa);
    if (!record) return false;
    memcpy(out, static_cast<char*>(record) + kc::BsaCurrent, KC_BSA_STATES * sizeof(uint32_t));
    return true;
}

bool kc_bsa_flag(void* actor, uint32_t bit) {
    void* bsa = kc_component(actor, kc::BsaRef);
    return bsa && bit < kc::BsaFlagBits && (At<uint32_t (*)(void**, uint32_t)>(game::BsaFlag)(&bsa, bit) & 1);
}

int32_t kc_ride_state(void* ridable, int32_t seat) {
    void* comp = kc_component(ridable, KC_COMPONENT_RIDABLE);
    return comp ? int32_t(At<uint32_t (*)(void*, int32_t)>(game::SeatRiderState)(comp, seat)) : 0;
}

bool kc_riding(void* rider) {
    void* comp = rider ? At<void* (*)(void*)>(game::RiderComp)(rider) : nullptr;
    return comp && (At<uint32_t (*)(void*)>(game::RiderRiding)(comp) & 1);
}

bool kc_ride_move(void* rider, const float pos[3], int32_t gear) {
    void* comp = rider && pos ? At<void* (*)(void*)>(game::RiderComp)(rider) : nullptr;
    if (!comp || gear < kc::MoveGearMin || gear > kc::MoveGearMax) return false;
    Field<uint64_t>(comp, kc::OrderBits) |= kc::OrderMove;
    memcpy(&Field<float>(comp, kc::OrderTarget), pos, 3 * sizeof(float));
    Field<int32_t>(comp, kc::OrderGear) = gear;
    At<void (*)(void*)>(game::RiderOrder)(comp);
    return true;
}

float kc_horse_gear_speed(void* horse, int32_t gear) {
    void* comp = kc_component(horse, KC_COMPONENT_HORSE);
    return comp && gear >= 0 && gear <= kc::HorseGears ? At<float (*)(void*, uint32_t)>(game::HorseGearSpeed)(comp, uint32_t(gear)) : 0.0f;
}

int32_t kc_horse_speed_row(void* horse) {
    void* comp = kc_component(horse, KC_COMPONENT_HORSE);
    return comp ? Field<int32_t>(comp, kc::HorseSpeedRow) : -1;
}

bool kc_horse_speed_row_set(void* horse, int32_t row) {
    void* comp = kc_component(horse, KC_COMPONENT_HORSE);
    if (!comp || row < 0 || row >= kc::HorseSpeedRows) return false;
    Field<int32_t>(comp, kc::HorseSpeedRow) = row;
    return true;
}

namespace {
    // the horse registry: the player's system item 21, read as the game's horse query reads it
    void* HorseComp() {
        void* root = *At<void**>(game::SystemScene);
        void* data = root ? At<void* (*)(void*)>(game::SceneSystems)(root) : nullptr;
        if (!data || Field<int32_t>(data, PlayerDataCount) < static_cast<int32_t>(HorseSystemItem + 1)) return nullptr;
        void* items = Field<void*>(data, PlayerDataItems);
        void* item = items ? Field<void*>(items, HorseItemOffset) : nullptr;
        if (game::build == game::Build::V143) return kc::Typed(item, game::HorseKey);
        return item ? At<void* (*)(void*)>(game::HorseOfItem)(item) : nullptr;
    }
}

bool kc_horse_register(void* horse, bool on) {
    void* comp = horse ? HorseComp() : nullptr;
    if (!comp) return false;
    alignas(8) uint8_t link[kc::ActorLinkSize] = {};
    kc::InitActorLink(link);
    bool done = false;
    if (At<bool (*)(void*, void*, uint32_t)>(game::ActorLinkSet)(link, horse, 0)) {
        if (on) {
            At<void (*)(void*, void*, uint32_t)>(game::HorseRegister)(comp, link, 0);
            done = true;
        } else if (At<bool (*)(void*, void*)>(game::HorseRegistered)(comp, link)) {
            At<void (*)(void*, void*, uint32_t)>(game::HorseRegister)(comp, nullptr, 0);
            done = true;
        }
    }
    At<void (*)(void*)>(game::ActorLinkRelease)(link);
    return done;
}

bool kc_horse_familiarity(float* out) {
    void* comp = out ? HorseComp() : nullptr;
    if (!comp) return false;
    *out = At<float (*)(void*)>(game::HorseFamiliarity)(comp);
    return true;
}

bool kc_affiliation(void* actor, int32_t* out) {
    void* comp = actor && out ? At<void* (*)(void*)>(game::AffiliationComp)(actor) : nullptr;
    if (!comp) return false;
    *out = Field<int32_t>(comp, kc::AffiliationTypeOffset);
    return true;
}

bool kc_talked_get(void* actor, bool* talked) {
    void* gmd = kc::GameMgr();
    if (!actor || !talked || !gmd) return false;
    kc::GameRef ref = {nullptr, 0, 0};
    bool value = true;
    if (At<bool (*)(void*, kc::GameRef*, uint32_t)>(game::StructFind)(gmd, &ref, kc::HaveTalkedHash)) {
        const uint32_t id = kc::Hash(Field<const char*>(actor, kc::ActorNameOffset));
        uint8_t local = 1;
        At<void (*)(void*, uint8_t*, kc::GameRef*, uint32_t)>(game::StructGetBool)(gmd, &local, &ref, id);
        value = local != 0;
    }
    *talked = value;
    return true;
}

namespace {
    // the schedule update's talked write: the same gates, then the HaveTalked bool; a closed gate leaves the request set for the update
    void TalkedWrite(void* schedule) {
        void* owner = Field<void*>(schedule, kc::ScheduleOwnerOffset);
        uint8_t& flags = Field<uint8_t>(schedule, kc::TalkedByte);
        if (!owner || (flags & kc::TalkedBusyBit)) return;
        void* holder = Field<void*>(owner, kc::HolderOffset);
        void* state = holder ? Field<void*>(holder, kc::HolderStateOffset) : nullptr;
        if (!state || static_cast<uint32_t>(Field<int32_t>(state, kc::StateValueOffset) - kc::TalkedStateFirst) >= kc::TalkedStateCount) return;
        void* comp = At<void* (*)(void*)>(game::TalkedOwnerComp)(owner);
        if (!comp || At<bool (*)(void*, uintptr_t)>(game::TalkedBusy)(comp, 0)) return;
        void* gmd = kc::GameMgr();
        if (!gmd) return;
        flags = static_cast<uint8_t>(flags & ~kc::TalkedSetBit);
        kc::GameRef ref = {nullptr, 0, 0};
        At<bool (*)(void*, kc::GameRef*, uint32_t)>(game::StructFind)(gmd, &ref, kc::HaveTalkedHash);
        const uint32_t id = kc::Hash(Field<const char*>(owner, kc::ActorNameOffset));
        At<void (*)(void*, bool, kc::GameRef*, uint32_t)>(game::TalkedWrite)(gmd, (flags & kc::TalkedBit) != 0, &ref, id);
    }
}

bool kc_talked_set(void* actor, bool talked) {
    void* schedule = actor ? kc_component(actor, kc::AISchedule) : nullptr;
    if (!schedule) return false;
    uint8_t& flags = Field<uint8_t>(schedule, kc::TalkedByte);
    flags = static_cast<uint8_t>(flags | kc::TalkedSetBit);
    flags = talked ? static_cast<uint8_t>(flags | kc::TalkedBit) : static_cast<uint8_t>(flags & ~kc::TalkedBit);
    TalkedWrite(schedule);
    return true;
}

namespace kc {
namespace {
    constexpr uintptr_t RiderOwner = 0x18, RiderLink = 0x20;

    constinit Callbacks<kc_ride_filter_fn> rides;

    struct RideQuery {
        void* rider;
        kc_ride_rule rule;
        bool value;
        bool asked;
    };

    bool AskRide(void* rider, void* ridden, kc_ride_rule rule, bool value) {
        const uint32_t n = rides.Size();
        const auto* e = rides.Items();
        for (uint32_t i = 0; i < n; i++) value = e[i].fn(rider, ridden, rule, value, e[i].user);
        return value;
    }

    void AskLinked(void* ridden, void* q) {
        RideQuery& r = *static_cast<RideQuery*>(q);
        r.value = AskRide(r.rider, ridden, r.rule, r.value);
        r.asked = true;
    }

    uintptr_t RideTie(kc_regs* r, uintptr_t site, void*) {
        bool set = static_cast<uint8_t>(r->x[8]) != 0;
        if (rides.Size()) {
            void* rider = Field<void*>(reinterpret_cast<void*>(r->x[19]), RiderOwner);
            void* ridden = *reinterpret_cast<void**>(r->x[29] - game::RideTieRidden);
            set = AskRide(rider, ridden, KC_RIDE_BREAKABLE, set);
        }
        return set ? site + (game::RideTieSet - game::RideTieTest) : site + 4;
    }

    uintptr_t RideMessage(kc_regs* r, uintptr_t site, void*) {
        bool set = static_cast<uint8_t>(r->x[8]) != 0;
        if (rides.Size()) {
            char* comp = reinterpret_cast<char*>(r->x[19]);
            RideQuery q = {Field<void*>(comp, RiderOwner), KC_RIDE_MESSAGE_GET_OFF, set, false};
            kc_with_link(comp + RiderLink, AskLinked, &q);
            set = q.asked ? q.value : AskRide(q.rider, nullptr, q.rule, set);
        }
        return set ? site + (game::RideMessageSet - game::RideMessageTest) : site + 4;
    }

    // fcmp s1, s0 then b.pl: the ride goes on unless the limit is below the tilt
    uintptr_t StickTilt(kc_regs* r, uintptr_t site, void*) {
        bool fail = r->v[1].s[0] < r->v[0].s[0];
        if (rides.Size()) {
            RideQuery q = {reinterpret_cast<void*>(r->x[20]), KC_RIDE_TILT_FAIL, fail, false};
            kc_with_ridden(q.rider, AskLinked, &q);
            fail = q.asked ? q.value : AskRide(q.rider, nullptr, q.rule, fail);
        }
        return fail ? site + 4 : site + (game::StickTiltKeep - game::StickTiltTest);
    }

    int ArmRides() {
        static constinit int armed = -1;
        if (armed >= 0) return armed;
        armed = AddBranch(&core, game::RideTieTest, RideTie, nullptr);
        if (armed == KC_OK) armed = AddBranch(&core, game::RideMessageTest, RideMessage, nullptr);
        if (armed == KC_OK) armed = AddBranch(&core, game::StickTiltTest, StickTilt, nullptr);
        return armed;
    }
}
}

int kc_filter_ride(kc_plugin* p, int order, kc_ride_filter_fn fn, void* user) {
    if (!p || !fn) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const int r = kc::ArmRides();
    return r == KC_OK ? kc::rides.Add(order, fn, user) : r;
}
