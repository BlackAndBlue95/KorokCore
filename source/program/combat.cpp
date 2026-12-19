#include <cstring>

#include "core.hpp"
#include "hash.hpp"

using kc::At;
using kc::Field;
namespace game = kc::game;

namespace kc {
namespace {
    constexpr uint32_t ConditionRef = 30;
    constexpr uint32_t LifeRef = 72;
    constexpr uint32_t SensorHitRef = 110;
    constexpr uint32_t ShooterRef = 114;
    constexpr uint32_t GameBalanceClientRef = 54;
    constexpr uint32_t TargetRef = 127;
    constexpr uint32_t WeakPointUserRef = 137;
    constexpr size_t ShotSize = 0x1980;
    constexpr uintptr_t ShotHeader = 0x1920, ShotFlags = 0x1939, ShotType = 0x1928, ShotOffset = 0x193c, ShotKey = 0x1948;
    constexpr uint64_t ShotHeaderValue = 0x10000000a;
    constexpr uint8_t ShotFlagBits = 0x14;
    constexpr uintptr_t WeakPointCountOffset = 0x20, WeakPointListOffset = 0x28, WeakPointEntrySize = 0x20;

    // the shooter's reserve request: the shootable's key, its value list, where it starts; the shot request reuses it
    constexpr size_t ReserveSize = 0x19c0;
    constexpr uintptr_t ReserveDefaultAt = 0x8, ReserveIds = 0x10, ReservePos = 0x1930, ReserveRotationAt = 0x193c;
    constexpr uintptr_t ReserveTail = 0x1960, ReserveOn = 0x1970;
    constexpr uintptr_t ValueList = 0x18, ValueCap = 0x0, ValueItems = 0x8, ValueCount = 0x10, ValueFirst = 0x30;
    constexpr uintptr_t ValueSize = 0xc8, ValueName = 0x8, ValueNameCap = 0x10, ValueNameAt = 0x14;
    constexpr uint32_t ValueNameBytes = 0x80;
    constexpr uint64_t ReserveIdsValue = 0xffffffff00000000, ReserveTail0 = 0x000000127fc00000, ReserveTail1 = 0x3f80000000000001;
    constexpr size_t RotationSize = 0x24;
    // the cannon's launch: the shot leaves from the reserved position
    constexpr uint64_t CannonHeader = 0x10000000e;
    constexpr uintptr_t CannonZero = 0x1930, CannonScale = 0x1934;
    constexpr uint8_t CannonFlagBits = 0x16;
    static_assert(ReserveSize >= ShotSize && ValueFirst + KC_SHOT_PARAMS * ValueSize == ReservePos);

    constexpr uint32_t AIScheduleRef = 8;
    constexpr uintptr_t AIInfoOffset = 0x88, AINodeOffset = 0x8;
    constexpr uintptr_t AIFlags = 0x51, AIMoveOffset = 0x38, AIRedirectLink = 0x10, AIRedirectTarget = 0x18;
    constexpr uintptr_t AIRedirectKey = 0x20, AIBattleFlags = 0x12b, AIBattleValue = 0xff;

    constexpr uintptr_t CondCount = 0x140, CondEntries = 0x148, CondEntrySize = 0x100;
    constexpr uintptr_t CondFlags24 = 0x24, CondFlags2c = 0x2c;
    constexpr uint32_t CondFrozen = 1u << 3, CondLightShock = 1u << 5;
    constexpr uint32_t CondHealLightShock = 0x40, CondDefrost = 0x20;

    constexpr uintptr_t LifeWeakPointMask = 0x114a;
    constexpr uint32_t WeakPointCount = 8;

    constexpr uint32_t TargetSlotCount = 0x12, TargetSlotSize = 0xe8;
    constexpr uintptr_t TargetState = 0x10a;

    constexpr uint32_t EquipUserRef = 47;
    constexpr uintptr_t BowGate = 0x4600;  // on the equipment user
    constexpr uint32_t BowDrawn = 1u << 24;
    constexpr uintptr_t ShotOwner = 0x18;

    constexpr uintptr_t JustAvoidMiss = 0x27, JustAvoidKind = 0x20;
    constexpr uint32_t BalanceAdd = 1;

    // one step of the game's battle redirect: the object behind the link when its key matches, else null
    void* RedirectStep(void* node, uintptr_t sentinel) {
        void* link = Field<void*>(node, AIRedirectTarget);
        if (!Field<void*>(node, AIRedirectLink) || !link || Field<uint32_t>(link, 0xc) != Field<uint32_t>(node, AIRedirectKey)) return nullptr;
        void* obj = Field<void*>(link, 0);
        if (!obj) return nullptr;
        void* arg = At<void* (*)()>(sentinel)();
        void** vt = *static_cast<void***>(obj);
        return reinterpret_cast<void* (*)(void*, void*)>(vt[0])(obj, arg);
    }

    bool InBattle(void* actor) {
        void* sched = kc_component(actor, AIScheduleRef);
        void* info = sched ? Field<void*>(sched, AIInfoOffset) : nullptr;
        void* node = info ? Field<void*>(info, AINodeOffset) : nullptr;
        if (!node) return false;
        while (!(Field<uint8_t>(node, AIFlags) & 1)) {
            void* next = RedirectStep(node, game::AiRedirectArgA);
            if (!next) break;
            node = next;
        }
        void* move = Field<void*>(node, AIMoveOffset);
        if (!move) return false;
        if (!(Field<uint8_t>(move, AIBattleFlags) & 1) && Field<void*>(move, AIRedirectLink)) {
            while (true) {
                void* next = RedirectStep(move, game::AiRedirectArgB);
                if (!next) break;
                move = next;
                if ((Field<uint8_t>(move, AIBattleFlags) & 1) || !Field<void*>(move, AIRedirectLink)) break;
            }
        }
        return Field<uint8_t>(move, AIBattleValue) != 0;
    }

    template <typename F> void ForEachCondition(void* actor, F f) {
        void* cond = kc_component(actor, ConditionRef);
        if (!cond) return;
        const uint32_t count = Field<uint32_t>(cond, CondCount);
        char* entry = Field<char*>(cond, CondEntries);
        for (uint32_t i = 0; entry && i < count; i++, entry += CondEntrySize) f(entry);
    }

    bool AnyCondition(void* actor, uint32_t bit) {
        bool any = false;
        ForEachCondition(actor, [&](char* entry) { any = any || (Field<uint32_t>(entry, CondFlags2c) & bit); });
        return any;
    }

    void OrConditions(void* actor, uintptr_t offset, uint32_t bits) {
        ForEachCondition(actor, [&](char* entry) { Field<uint32_t>(entry, offset) |= bits; });
    }

    constinit Callbacks<kc_shot_fn> shots;
    constinit Callbacks<kc_attack_fn> attacks;
    constinit Callbacks<kc_just_avoid_fn> avoids;
    constinit Callbacks<kc_frozen_fn> frozenChanges;

    uint64_t (*LaunchNext)(void*, void*, void*, void*, uint32_t, void*);
    uint64_t Launch(void* shooter, void* launch, void* req, void* pos, uint32_t flag, void* dir) {
        const uint64_t r = LaunchNext(shooter, launch, req, pos, flag, dir);
        shots.Run(Field<void*>(shooter, ShotOwner), req);
        return r;
    }

    uint64_t (*AttackNext)(void*, const void*);
    uint64_t Attack(void* victim, const void* info) {
        const uint64_t r = AttackNext(victim, info);
        attacks.Run(victim, info);
        return r;
    }

    int ArmAttack() {
        static constinit int armed = -1;
        if (armed >= 0) return armed;
        armed = AddFunc(&core, game::HitAttack, CoreOrder, reinterpret_cast<void*>(Attack), reinterpret_cast<void**>(&AttackNext));
        if (armed == KC_OK && game::build == game::Build::V143) armed = ForceSlotCall(game::HitAttackInlined);
        return armed;
    }

    void (*JustAvoidNext)(void*);
    void JustAvoid(void* ctx) {
        JustAvoidNext(ctx);
        if (!avoids.count || Field<uint8_t>(ctx, JustAvoidMiss) != 0) return;
        void* actor = At<void* (*)(void*)>(game::JustAvoidActor)(ctx);
        void* client = actor ? kc_component(actor, GameBalanceClientRef) : nullptr;
        void* record = client ? At<void* (*)(void*)>(game::JustAvoidRecord)(client) : nullptr;
        if (!record) return;
        void* attacker = At<void* (*)(void*)>(game::JustAvoidAttacker)(record);
        avoids.Run(actor, Field<uint32_t>(record, JustAvoidKind), attacker);
    }

    // frozen edges: each frame the game's registry is scanned and compared with the actors frozen the frame before
    constexpr size_t MaxFrozen = 64;
    struct FrozenScan {
        void* was[MaxFrozen];
        bool seen[MaxFrozen];
        size_t wasCount;
        void* now[MaxFrozen];
        size_t nowCount;
    };
    constinit FrozenScan scan;

    bool Holds(void* const* list, size_t count, void* actor) {
        for (size_t i = 0; i < count; i++)
            if (list[i] == actor) return true;
        return false;
    }

    // under the registry lock: no callbacks here
    void ScanActor(void* actor, void*) {
        for (size_t i = 0; i < scan.wasCount; i++)
            if (scan.was[i] == actor) scan.seen[i] = true;
        if (scan.nowCount < MaxFrozen && AnyCondition(actor, CondFrozen)) scan.now[scan.nowCount++] = actor;
    }

    void TickFrozen(void*) {
        for (size_t i = 0; i < scan.wasCount; i++) scan.seen[i] = false;
        scan.nowCount = 0;
        kc_actor_each(ScanActor, nullptr);
        for (size_t i = 0; i < scan.nowCount; i++)
            if (!Holds(scan.was, scan.wasCount, scan.now[i])) frozenChanges.Run(scan.now[i], true);
        // an actor that left the registry while frozen gets no thaw
        for (size_t i = 0; i < scan.wasCount; i++)
            if (scan.seen[i] && !Holds(scan.now, scan.nowCount, scan.was[i])) frozenChanges.Run(scan.was[i], false);
        for (size_t i = 0; i < scan.nowCount; i++) scan.was[i] = scan.now[i];
        scan.wasCount = scan.nowCount;
    }
}
}

namespace {
    struct LifeQuery {
        int32_t life;
        int32_t rest;
    };

    void LifeOfLink(void* actor, void* user) {
        void* life = kc_component(actor, kc::LifeRef);
        auto* q = static_cast<LifeQuery*>(user);
        q->life = At<int32_t (*)(void**)>(kc::game::LifeRead)(&life);
        q->rest = At<int32_t (*)(void**)>(kc::game::LifeRest)(&life);
    }
}

bool kc_attack(void* actor, const kc_attack_req* req) {
    void* sensor = kc_component(actor, kc::SensorHitRef);
    if (!sensor || !req || req->type == 0) return false;
    At<void (*)(void*, const kc_attack_req*)>(kc::game::AttackSensor)(sensor, req);
    return true;
}

int kc_on_shot(kc_plugin* p, kc_shot_fn fn, void* user) {
    return kc::On(p, kc::shots, 0, fn, user, kc::game::ShotLaunch, reinterpret_cast<void*>(kc::Launch), reinterpret_cast<void**>(&kc::LaunchNext));
}

namespace kc {
namespace {
    void ShotInit(uint8_t* req, uint32_t type, const float offset[3], const kc_shot_key* key) {
        if (game::ShotInit) return At<void (*)(void*, uint32_t, const float*, const kc_shot_key*)>(game::ShotInit)(req, type, offset, key);
        At<void (*)(void*)>(game::ShotCtor)(req);
        Field<void*>(req, 0) = At<void*>(game::ShotVtable);
        Field<uint32_t>(req, ShotType) = type;
        std::memcpy(req + ShotOffset, offset, 12);
        std::memcpy(req + ShotKey, key, 12);
    }

    // the game's default reserve request; 1.4.3 builds it inline, and this does the same
    void ReserveInit(uint8_t* req) {
        if (game::ReserveInit) return At<void (*)(void*)>(game::ReserveInit)(req);
        std::memset(req, 0, ReserveSize);
        Field<uint32_t>(req, 0) = 0xffffffff;
        Field<const void*>(req, ReserveDefaultAt) = At<const void*>(game::ReserveDefault);
        Field<uint64_t>(req, ReserveIds) = ReserveIdsValue;
        uint8_t* list = req + ValueList;
        Field<uint32_t>(list, ValueCap) = KC_SHOT_PARAMS;
        Field<uint8_t*>(list, ValueItems) = req + ValueFirst;
        for (uint32_t i = 0; i < KC_SHOT_PARAMS; i++) {
            uint8_t* v = req + ValueFirst + i * ValueSize;
            Field<char*>(v, ValueName) = reinterpret_cast<char*>(v + ValueNameAt);
            Field<uint32_t>(v, ValueNameCap) = ValueNameBytes;
        }
        std::memcpy(req + ReserveRotationAt, At<const void*>(game::ReserveRotation), RotationSize);
        Field<uint64_t>(req, ReserveTail) = ReserveTail0;
        Field<uint64_t>(req, ReserveTail + 8) = ReserveTail1;
        Field<uint16_t>(req, ReserveOn) = 1;
    }

    void ReserveValue(uint8_t* req, const kc_shot_param& p) {
        uint8_t* list = req + ValueList;
        const char* name = p.name;
        const game::Ver set = p.type == KC_PARAM_VEC3 ? game::ReserveVec3 : game::ReserveFloat;
        if (game::build == game::Build::V143) {
            At<void (*)(void*, const char**, const float*)>(set)(list, &name, p.value);
            return;
        }
        uint32_t& count = Field<uint32_t>(list, ValueCount);
        At<void (*)(void*, uint32_t, const char**, const float*)>(set)(list, count, &name, p.value);
        count++;
    }
}
}

bool kc_attack_shot(void* actor, uint32_t type, const float offset[3], const kc_shot_key* key) {
    void* shooter = actor ? kc_component(actor, kc::ShooterRef) : nullptr;
    if (!shooter || !offset || !key) return false;
    alignas(16) uint8_t req[kc::ShotSize];
    kc::ShotInit(req, type, offset, key);
    *reinterpret_cast<uint64_t*>(req + kc::ShotHeader) = kc::ShotHeaderValue;
    req[kc::ShotFlags] = static_cast<uint8_t>(req[kc::ShotFlags] | kc::ShotFlagBits);
    return At<bool (*)(void*, const void*)>(kc::game::ShotSend)(shooter, req);
}

bool kc_shoot(void* actor, const char* shootable, const float pos[3], const kc_shot_param* params, uint32_t count) {
    void* shooter = actor ? kc_component(actor, kc::ShooterRef) : nullptr;
    if (!shooter || !shootable || !*shootable || !pos || (count && !params) || count > KC_SHOT_PARAMS) return false;
    for (uint32_t i = 0; i < count; i++)
        if (!params[i].name || (params[i].type != KC_PARAM_FLOAT && params[i].type != KC_PARAM_VEC3)) return false;
    const uint32_t key = kc::Hash(shootable);
    alignas(16) uint8_t req[kc::ReserveSize];
    kc::ReserveInit(req);
    Field<uint32_t>(req, 0) = key;
    std::memcpy(req + kc::ReservePos, pos, 12);
    for (uint32_t i = 0; i < count; i++) kc::ReserveValue(req, params[i]);
    if (At<int32_t (*)(void*, void*)>(game::ShotReserve)(shooter, req) < 0) return false;
    const kc_shot_key none = {};
    kc::ShotInit(req, key, pos, &none);
    Field<uint64_t>(req, kc::ShotHeader) = kc::CannonHeader;
    Field<uint32_t>(req, kc::CannonZero) = 0;
    Field<float>(req, kc::CannonScale) = 1.0f;
    req[kc::ShotFlags] = static_cast<uint8_t>(req[kc::ShotFlags] | kc::CannonFlagBits);
    return At<bool (*)(void*, const void*)>(game::ShotSend)(shooter, req);
}

bool kc_bow_release(void* player, float speed) {
    void* equip = player ? kc_component(player, kc::EquipUserRef) : nullptr;
    if (!equip || !(Field<uint32_t>(equip, kc::BowGate) & kc::BowDrawn)) return false;
    At<void (*)(void*, const float*)>(kc::game::BowRelease)(equip, &speed);
    return true;
}

int kc_on_attack(kc_plugin* p, kc_attack_fn fn, void* user) {
    if (!p || !fn) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const int r = kc::ArmAttack();
    return r == KC_OK ? kc::attacks.Add(0, fn, user) : r;
}

bool kc_hit_stop(uint32_t reason) {
    void* mgr = *At<void**>(kc::game::HitStopMgr);
    return mgr && At<bool (*)(void*, uint32_t)>(kc::game::HitStop)(mgr, reason);
}

bool kc_light_shock(void* actor) { return kc::AnyCondition(actor, kc::CondLightShock); }

bool kc_light_shock_heal(void* actor) {
    if (!kc_component(actor, kc::ConditionRef)) return false;
    kc::OrConditions(actor, kc::CondFlags24, kc::CondHealLightShock);
    return true;
}

bool kc_is_frozen(void* actor) { return kc::AnyCondition(actor, kc::CondFrozen); }

int kc_on_frozen(kc_plugin* p, kc_frozen_fn fn, void* user) {
    int r = kc::On(p, kc::frozenChanges, 0, fn, user);
    if (r == KC_OK && kc::frozenChanges.count == 1) {
        r = kc_on_frame(p, 0, kc::TickFrozen, nullptr);
        if (r != KC_OK) kc::frozenChanges.count = 0;
    }
    return r;
}

bool kc_defrost(void* actor) {
    if (!kc_component(actor, kc::ConditionRef)) return false;
    kc::OrConditions(actor, kc::CondFlags24, kc::CondDefrost);
    return true;
}

bool kc_weak_point(void* actor, uint32_t index, bool on) {
    void* life = kc_component(actor, kc::LifeRef);
    if (!life || index >= kc::WeakPointCount) return false;
    uint8_t& mask = Field<uint8_t>(life, kc::LifeWeakPointMask);
    const uint8_t bit = static_cast<uint8_t>(1u << index);
    mask = on ? (mask | bit) : (mask & ~bit);
    return true;
}

int kc_on_just_avoid(kc_plugin* p, kc_just_avoid_fn fn, void* user) {
    return kc::On(p, kc::avoids, 0, fn, user, kc::game::JustAvoidRead, reinterpret_cast<void*>(kc::JustAvoid), reinterpret_cast<void**>(&kc::JustAvoidNext));
}

bool kc_just_avoid_add(void* actor) {
    void* client = actor ? kc_component(actor, kc::GameBalanceClientRef) : nullptr;
    void* module = *At<void**>(kc::game::BalanceModule);
    if (!client || !module) return false;
    struct {
        void* client;
        uint32_t type;
    } msg = {client, kc::BalanceAdd};
    At<void (*)(void*, const void*)>(kc::game::JustAvoidDispatch)(module, &msg);
    return true;
}

bool kc_in_battle(void* actor) { return kc::InBattle(actor); }

int32_t kc_target_info_state(void* actor, uint32_t slot) {
    void* target = actor ? kc_component(actor, kc::TargetRef) : nullptr;
    if (!target || slot >= kc::TargetSlotCount) return -1;
    return Field<uint8_t>(target, slot * kc::TargetSlotSize + kc::TargetState);
}

bool kc_target_set(void* actor, uint32_t slot, void* target) {
    // the set-target node's own default: param 0, sense 1
    return kc_target_perceive(actor, int32_t(slot), target, 0, 1);
}

bool kc_weak_point_life(void* actor, uint32_t index, int32_t* life, int32_t* rest) {
    void* wp = actor ? kc_component(actor, kc::WeakPointUserRef) : nullptr;
    if (!wp || !life || !rest || index >= Field<uint32_t>(wp, kc::WeakPointCountOffset)) return false;
    char* list = Field<char*>(wp, kc::WeakPointListOffset);
    if (!list) return false;
    LifeQuery q = {0, 0};
    kc_with_link(list + index * kc::WeakPointEntrySize, LifeOfLink, &q);
    *life = q.life;
    *rest = q.rest;
    return true;
}

bool kc_target_reset(void* actor, uint32_t slot) {
    void* target = actor ? kc_component(actor, kc::TargetRef) : nullptr;
    if (!target || slot >= kc::TargetSlotCount) return false;
    At<void (*)(void*, uint32_t)>(kc::game::TargetReset)(target, slot);
    return true;
}

bool kc_target_clear(void* actor) {
    void* target = actor ? kc_component(actor, kc::TargetRef) : nullptr;
    if (!target) return false;
    At<void (*)(void*)>(kc::game::TargetClear)(target);
    return true;
}
