#include "core.hpp"

using kc::At;
using kc::Field;
namespace game = kc::game;

namespace kc {
namespace {
    constexpr uint32_t BsaRef = 20;
    constexpr uint32_t AISchedule = 8;
    constexpr uint32_t SageUnsummonMessage = 0x22771b19;
    constexpr uintptr_t SageTypeOffset = 0xc4;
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
    constexpr size_t LinkSize = 0x20;
    constexpr uintptr_t LinkVtOffset = 0x10;
    constexpr uintptr_t LinkIdOffset = 0x10;
    constexpr uintptr_t LinkActiveOffset = 0x14;
    constexpr int32_t NoLinkId = -1;
    constexpr uint8_t LinkActive = 1;
    constexpr uintptr_t EventListOffset = 0xeb8, EventIndexOffset = 0xf18, EventNameOffset = 0x98;
    constexpr uintptr_t AffiliationTypeOffset = 0x28;

    constinit Callbacks<kc_talk_end_fn, 32> talkEnds;

    // the finished-event branch: x19 is the event manager, its current event is at the index held in the manager
    void TalkEndHook(kc_regs* r, void*) {
        char* mgr = reinterpret_cast<char*>(r->x[19]);
        if (!mgr || !talkEnds.count) return;
        void** events = Field<void**>(mgr, EventListOffset);
        const int32_t index = Field<int32_t>(mgr, EventIndexOffset);
        void* event = events ? events[index] : nullptr;
        if (!event) return;
        talkEnds.Run(static_cast<const char*>(event) + EventNameOffset, event);
    }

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

    // an ActorLink the game can use, filled from an actor by the caller
    void InitLink(void* link) {
        *reinterpret_cast<void**>(link) = At<char*>(game::ActorLinkVt) + kc::LinkVtOffset;
        Field<int32_t>(link, kc::LinkIdOffset) = kc::NoLinkId;
        Field<uint8_t>(link, kc::LinkActiveOffset) = kc::LinkActive;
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
    void* item = At<void* (*)(void*)>(kc::game::SageParamItem)(param);
    return item ? static_cast<int32_t>(Field<uint32_t>(item, kc::SageTypeOffset)) : -1;
}

namespace {
    constexpr uint32_t SageItem = 22;
    constexpr uintptr_t SageFormationOffset = 0xf50;
    constexpr uintptr_t SageFollowMaskOffset = 0x10b0;
    constexpr uint32_t SageFollowBits = 32;
    constexpr uint32_t SageTypeCount = 6;

    void* SageMgr() {
        void* gmd = *At<void**>(game::GameDataMgr);
        return gmd ? At<void* (*)(void*, uint32_t)>(game::SystemItem)(gmd, SageItem) : nullptr;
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
}

bool kc_sage_summon(const char* name) {
    if (!name) return false;
    uint32_t item = 0;
    const char* key = name;
    if (!At<bool (*)(uint32_t*, const char**)>(game::ItemNameIndex)(&item, &key)) return false;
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
    alignas(8) uint8_t link[kc::LinkSize] = {};
    kc::InitLink(link);
    bool mounted = false;
    if (At<bool (*)(void*, void*, uint32_t)>(game::ActorLinkSet)(link, horse, 0))
        mounted = At<bool (*)(void*, void*, uint32_t, uint32_t)>(game::Mount)(comp, link, kind, seat);
    At<void (*)(void*)>(game::ActorLinkRelease)(link);
    return mounted;
}

bool kc_dismount(void* rider, uint32_t mode, bool flag) {
    void* comp = rider ? At<void* (*)(void*)>(game::RiderComp)(rider) : nullptr;
    if (!comp) return false;
    return At<bool (*)(void*, uintptr_t, bool)>(game::Dismount)(comp, mode, flag);
}

namespace {
    // the horse registry: the player's system item 21, read as the game's horse query reads it
    void* HorseComp() {
        void* root = *At<void**>(game::PlayerDataRoot);
        void* data = root ? At<void* (*)(void*)>(game::PlayerData)(root) : nullptr;
        if (!data || Field<int32_t>(data, PlayerDataCount) < static_cast<int32_t>(HorseSystemItem + 1)) return nullptr;
        void* items = Field<void*>(data, PlayerDataItems);
        void* item = items ? Field<void*>(items, HorseItemOffset) : nullptr;
        return item ? At<void* (*)(void*)>(game::HorseOfItem)(item) : nullptr;
    }
}

bool kc_horse_register(void* horse, bool on) {
    void* comp = horse ? HorseComp() : nullptr;
    if (!comp) return false;
    alignas(8) uint8_t link[kc::LinkSize] = {};
    kc::InitLink(link);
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
        const uint32_t id = At<uint32_t (*)(const char*, uint32_t)>(game::ActorIdHash)(Field<const char*>(actor, kc::ActorNameOffset), 0);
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
        const uint32_t id = At<uint32_t (*)(const char*, uint32_t)>(game::ActorIdHash)(Field<const char*>(owner, kc::ActorNameOffset), 0);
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

int kc_on_talk_end(kc_plugin* p, kc_talk_end_fn fn, void* user) {
    int r = kc::On(p, kc::talkEnds, 0, fn, user);
    if (r == KC_OK && kc::talkEnds.count == 1 && (r = kc::AddInline(&kc::core, kc::game::EventEndBranch, kc::CoreOrder, kc::TalkEndHook, nullptr)) != KC_OK)
        kc::talkEnds.count = 0;
    return r;
}
