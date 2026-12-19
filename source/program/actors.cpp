#include <atomic>
#include <cstring>

#include "core.hpp"
#include "hash.hpp"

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

    // an enemy's Life keeps its life in its own counter; the message waits for the Life update, which an actor
    // that sleeps never runs, so the counters are set here too
    constexpr uintptr_t LifeValue = 0x1830, LifeMax = 0x1838, LifeDamage = 0x1848, CounterValue = 8;
    constexpr uintptr_t LifeState = 0x196c, LifeWriter = 0x48;
    constexpr size_t LifeCounters = 4;

    // the pause table's named bits: a map of name hashes to bit indexes, then the bit words
    constexpr uintptr_t PauseBits = 0x30, PauseBitMap = 0x40, MapKeys = 0, MapIndex = 8, MapCapacity = 0x14;
    constexpr uint32_t LifeSaveOff = 0xce9622ba;

    bool PauseBit(uint32_t hash) {
        void* table = Global(game::PauseTable);
        void* map = table ? Field<void*>(table, PauseBitMap) : nullptr;
        const uint32_t n = map ? Field<uint32_t>(map, MapCapacity) : 0;
        const uint32_t* keys = n ? Field<const uint32_t*>(map, MapKeys) : nullptr;
        if (!keys) return false;
        const uint32_t start = hash % n;
        uint32_t i = start;
        do {
            if (keys[i] == hash) {
                const uint8_t* index = Field<const uint8_t*>(map, MapIndex);
                if (!index) return false;
                const uint32_t bit = index[i];
                return (&Field<uint32_t>(table, PauseBits))[bit >> 5] >> (bit & 31) & 1;
            }
            if (!keys[i]) return false;
            i = i + 1 >= n ? 0 : i + 1;
        } while (i != start);
        return false;
    }

    // the life update's save of the counters tied to game data (1.4.3 inlines it, so KC does it on both)
    void LifeSave(void* comp) {
        if (static_cast<uint32_t>(Field<int32_t>(comp, LifeState) - 1) > 1 || PauseBit(LifeSaveOff)) return;
        void* writer = static_cast<char*>(comp) + LifeWriter;
        void** counters = &Field<void*>(comp, LifeValue);
        if (Virtual<uint32_t (*)(void*)>(writer, 0x8)(writer) & 1)
            Virtual<void (*)(void*, void*, void*, void*, void*)>(writer, 0)(writer, counters[0], counters[1], counters[2], counters[3]);
        for (size_t i = 0; i < LifeCounters; i++)
            if (void* c = counters[i]) Virtual<void (*)(void*)>(c, 0x10)(c);
    }

    bool SetCounters(void* actor, int32_t life, const int32_t* max_life) {
        void* comp = Life(actor);
        void* value = comp ? Field<void*>(comp, LifeValue) : nullptr;
        void* max = comp ? Field<void*>(comp, LifeMax) : nullptr;
        if (!value || !max) return false;
        if (max_life) Field<int32_t>(max, CounterValue) = *max_life;
        const int32_t top = Field<int32_t>(max, CounterValue);
        const int32_t v = life < 0 ? 0 : life > top ? top : life;
        if (void* damage = Field<void*>(comp, LifeDamage)) Field<int32_t>(damage, CounterValue) = top - v;
        Field<int32_t>(value, CounterValue) = v;
        // counters tied to game data get the values now, not at the next life update
        LifeSave(comp);
        return true;
    }

    // the game moves a character's body itself; a prop's main body gets the same matrix the game gives a character's
    void Place(void* actor, const float m[12], uint32_t move) {
        At<void (*)(void*, const float*, uint32_t)>(game::SetTransform)(actor, m, move);
        if (At<void* (*)(void*)>(game::CctBody)(actor)) return;
        if (void* body = kc_body(actor)) At<void (*)(void*, const float*)>(game::BodySetMatrix)(body, m);
    }
}

void SeenPlayer(void* actor) { player.store(actor, std::memory_order_relaxed); }

void ForgetActor(void* actor) {
    void* p = player.load(std::memory_order_relaxed);
    if (!actor || p == actor) player.compare_exchange_strong(p, nullptr, std::memory_order_relaxed);
}

    constexpr uintptr_t RegistryTree = 0x38;
    constexpr uintptr_t NodeLeft = 0, NodeRight = 8, NodeBucket = 8;
    constexpr uintptr_t BucketEntry = 0x28, BucketNext = 0x38;
    constexpr uintptr_t InfoName = 0x54;
    constexpr uintptr_t ActorScale = 0x2e4;
    constexpr uintptr_t ActorFlags = 0x444;
    constexpr uint32_t IsVisible = 0x800000;
    constexpr uintptr_t AttachmentState = 0x420;
    constexpr uint32_t Attached = 4;
    constexpr uintptr_t LodFlags = 0x5c, LodHolds = 0x90;
    constexpr uint32_t ForbidModelOnly = 0x10000;
    constexpr uint32_t HoldShift = 3, MaxHold = 28;

    // the game's actor handle, returned through x8; held is the byte at +8 that releases it
    struct ActorRef {
        void* actor;
        uint8_t held;
        uint8_t pad[15];
    };
    static_assert(sizeof(ActorRef) == 0x18);

    void* Registry() {
        return **At<void***>(game::ActorRegistry);
    }

    bool ValidEntry(void* entry) {
        return At<uint32_t (*)(void*)>(game::EntryValid)(entry) & 1;
    }

    // one registry walk, under the registry lock; keep filters, fn runs for each kept actor
    struct Walk {
        bool (*keep)(void* actor, const void* arg);
        const void* arg;
        kc_actor_fn fn;
        void* user;
        uint32_t count;
    };

    // each tree node sits inside its first bucket; buckets chain through BucketNext
    void Node(void* node, Walk& w) {
        for (void* cur = node; cur; cur = Field<void*>(cur, NodeRight)) {
            if (void* left = Field<void*>(cur, NodeLeft)) Node(left, w);
            for (void* b = static_cast<char*>(cur) - NodeBucket; b; b = Field<void*>(b, BucketNext)) {
                void* entry = Field<void*>(b, BucketEntry);
                if (!entry || !ValidEntry(entry)) continue;
                void* actor = game::build == game::Build::V143 ? Typed(entry, game::EntryKey) : At<void* (*)(void*)>(game::EntryActor)(entry);
                if (!actor || (w.keep && !w.keep(actor, w.arg))) continue;
                w.count++;
                w.fn(actor, w.user);
            }
        }
    }

    uint32_t WalkRegistry(bool (*keep)(void*, const void*), const void* arg, kc_actor_fn fn, void* user) {
        void* mgr = Registry();
        if (!mgr || !fn) return 0;
        Walk w = {keep, arg, fn, user, 0};
        At<void (*)(void*)>(game::MutexLock)(mgr);
        Node(Field<void*>(mgr, RegistryTree), w);
        At<void (*)(void*)>(game::MutexUnlock)(mgr);
        return w.count;
    }

    bool HasTagKeep(void* actor, const void* tag) { return kc_has_tag(actor, static_cast<const char*>(tag)); }

    struct Sphere {
        float center[3];
        float r2;
    };

    bool InSphere(void* actor, const void* arg) {
        const Sphere& s = *static_cast<const Sphere*>(arg);
        float p[3];
        if (!kc_actor_pos(actor, p)) return false;
        const float dx = p[0] - s.center[0], dy = p[1] - s.center[1], dz = p[2] - s.center[2];
        return dx * dx + dy * dy + dz * dz <= s.r2;
    }

    struct Named {
        const char* name;
        const char* instance;
        void* found;
    };

    bool NameMatches(void* actor, const void* arg) {
        const Named& n = *static_cast<const Named*>(arg);
        if (n.found || strcmp(kc_actor_name(actor), n.name) != 0) return false;
        if (!n.instance || !*n.instance) return true;
        const char* instance = kc_actor_instance_name(actor);
        return instance && strcmp(instance, n.instance) == 0;
    }

    void Found(void* actor, void* user) { static_cast<Named*>(user)->found = actor; }

    // a match on the live registry, as QueryActorSearchByName does
    void* FindByName(const char* name, const char* instance) {
        if (!name) return nullptr;
        Named n = {name, instance, nullptr};
        WalkRegistry(NameMatches, &n, Found, &n);
        return n.found;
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

namespace kc {
bool SetLifeCounters(void* actor, int32_t life) { return SetCounters(actor, life, nullptr); }
}

// bit 0 of the flags sets the life, 0x10 the max; the player's set-life node sends 0x281
bool kc_life_set(void* actor, int32_t life, int32_t extra_life, int32_t break_life) {
    const bool player = actor == kc_player_actor();
    if (!kc::SendLife(actor, {life, 0, extra_life, break_life, uint16_t(player ? 0x281 : 0x1)})) return false;
    return player || kc::SetCounters(actor, life, nullptr);
}

bool kc_life_set_max(void* actor, int32_t life, int32_t max_life, int32_t extra_life, int32_t break_life) {
    const bool player = actor == kc_player_actor();
    if (!kc::SendLife(actor, {life, max_life, extra_life, break_life, uint16_t(player ? 0x291 : 0x11)})) return false;
    return player || kc::SetCounters(actor, life, &max_life);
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

namespace kc {
namespace {
    // put away keeps its reasons in six bits of the actor's flags; wake clears a mask of the eleven below them
    constexpr uint32_t PutAwayReasons = 6, WakeReasons = 0x7ff;
    // the request wake hands on: the position first, then at +0x48 what to apply (1 = the position)
    constexpr size_t WakeRequestSize = 0x50;
    constexpr uintptr_t WakeApply = 0x48;
    constexpr uint8_t ApplyPosition = 1;
}
}

bool kc_actor_put_away(void* actor, uint32_t reason) {
    return actor && reason < kc::PutAwayReasons && (At<uint32_t (*)(void*, uint32_t)>(game::PutAway)(actor, reason) & 1);
}

bool kc_actor_wake(void* actor, uint32_t reasons, const float pos[3]) {
    if (!actor || !pos || !reasons || (reasons & ~kc::WakeReasons)) return false;
    alignas(16) uint8_t request[kc::WakeRequestSize] = {};
    memcpy(request, pos, 3 * sizeof(float));
    request[kc::WakeApply] = kc::ApplyPosition;
    return At<uint32_t (*)(void*, uint32_t, void*)>(game::Wake)(actor, reasons, request) & 1;
}

namespace kc {
namespace {
    // the game's create parameters: capacity, entry array and count, then entries of 0xc8 bytes holding a type
    // (1 = string), a pointer to the key's own buffer and its size, the buffer, and the value
    constexpr uintptr_t ParamCapacity = 0, ParamEntries = 0x8, ParamCount = 0x10, ParamFirst = 0x18;
    constexpr size_t ParamSize = 0xc8;
    constexpr uintptr_t EntryType = 0, EntryKey = 0x8, EntryKeySize = 0x10, EntryKeyText = 0x14, EntryValue = 0x98;
    constexpr uint32_t StringParam = 1;
    constexpr size_t KeySize = 0x80;
    static_assert(ParamFirst + KC_SPAWN_PARAMS_MAX * ParamSize <= sizeof(kc_spawn_params));

    // a spawn handle keeps the request at +0 and an actor link at +8, whose id (+0x10 of the link) is -1 when empty
    constexpr uintptr_t HandleLink = 0x8, LinkId = 0x10;
    constexpr int32_t NoId = -1;

    char* LinkOf(kc_handle* handle) { return reinterpret_cast<char*>(handle->data) + HandleLink; }

    // a zeroed handle gets the empty link the game's own handles start with
    void PrepareLink(kc_handle* handle) {
        char* link = LinkOf(handle);
        if (Field<void*>(link, 0)) return;
        Field<void*>(link, 0) = At<void*>(game::SpawnLinkVt);
        Field<int32_t>(link, LinkId) = NoId;
    }

    bool HasLink(kc_handle* handle) {
        char* link = LinkOf(handle);
        return Field<void*>(link, 0) && Field<int32_t>(link, LinkId) != NoId;
    }

    // the block's pointers point into itself; set them again in case the caller copied it
    void PointParams(kc_spawn_params* params) {
        char* p = reinterpret_cast<char*>(params->data);
        const uint32_t count = Field<uint32_t>(p, ParamCount);
        Field<char*>(p, ParamEntries) = p + ParamFirst;
        Field<uint32_t>(p, ParamCapacity) = KC_SPAWN_PARAMS_MAX;
        for (uint32_t i = 0; i < count; i++) {
            char* e = p + ParamFirst + i * ParamSize;
            Field<char*>(e, EntryKey) = e + EntryKeyText;
        }
    }

    bool Spawn(const char* name, const float pos[3], const float rot[9], const char* tag, kc_spawn_params* params, kc_handle* handle) {
        void* creator = name && pos && handle ? **At<void***>(game::ActorCreator) : nullptr;
        if (!creator) return false;
        alignas(16) char info[0xa0] = {};
        memcpy(info, pos, 3 * sizeof(float));
        memcpy(info + 0xc, rot ? static_cast<const void*>(rot) : *At<const void**>(game::IdentityRotation), 9 * sizeof(float));
        memcpy(info + 0x30, *At<const void**>(game::UnitScale), 3 * sizeof(float));
        Field<const char*>(info, 0x40) = tag ? tag : "";
        if (params) {
            PointParams(params);
            Field<void*>(info, 0x58) = params->data;
        }
        info[0x90] = 1;   // position is valid
        PrepareLink(handle);
        using Create = void (*)(void*, const char**, void*, void*, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
        At<Create>(game::CreateActor)(creator, &name, info, handle->data, 0, 0, 0, 0, 0, 0, 0);
        return true;
    }
}
}

bool kc_spawn(const char* name, const float pos[3], const float rot[9], const char* tag, kc_handle* handle) {
    return kc::Spawn(name, pos, rot, tag, nullptr, handle);
}

bool kc_spawn_params_add(kc_spawn_params* params, const char* key, const char* value) {
    if (!params || !key || !value) return false;
    char* p = reinterpret_cast<char*>(params->data);
    const uint32_t count = Field<uint32_t>(p, kc::ParamCount);
    const size_t len = strlen(key);
    if (count >= KC_SPAWN_PARAMS_MAX || len >= kc::KeySize) return false;
    char* e = p + kc::ParamFirst + count * kc::ParamSize;
    memset(e, 0, kc::ParamSize);
    Field<uint32_t>(e, kc::EntryType) = kc::StringParam;
    Field<uint32_t>(e, kc::EntryKeySize) = kc::KeySize;
    memcpy(e + kc::EntryKeyText, key, len + 1);
    Field<const char*>(e, kc::EntryValue) = value;
    Field<uint32_t>(p, kc::ParamCount) = count + 1;
    kc::PointParams(params);
    return true;
}

bool kc_spawn_with(const char* name, const float pos[3], const float rot[9], const char* tag, kc_spawn_params* params, kc_handle* handle) {
    return kc::Spawn(name, pos, rot, tag, params, handle);
}

int32_t kc_spawn_state(const kc_handle* handle) {
    void* h = handle ? const_cast<uint8_t*>(handle->data) : nullptr;
    if (!h || !Field<void*>(h, 0)) return KC_SPAWN_NONE;
    if (At<uint32_t (*)(void*)>(game::HandleReady)(h) & 1) return KC_SPAWN_READY;
    if (At<uint32_t (*)(void*)>(game::HandleFailed)(h) & 1) return KC_SPAWN_FAILED;
    if (At<uint32_t (*)(void*)>(game::HandleFinished)(h) & 1) return KC_SPAWN_DONE;
    return KC_SPAWN_PENDING;
}

bool kc_spawn_take(kc_handle* handle) {
    if (kc_spawn_state(handle) != KC_SPAWN_READY) return false;
    kc::PrepareLink(handle);
    // the take's wake flag: a made actor waits asleep until something wakes it, and nothing does for one made here
    return At<uint32_t (*)(void*, void*, uint32_t, uint32_t)>(game::HandleTake)(handle->data, kc::LinkOf(handle), 1, 0) & 1;
}

bool kc_with_spawned(kc_handle* handle, kc_actor_fn fn, void* user) {
    return handle && kc::HasLink(handle) && kc_with_link(kc::LinkOf(handle), fn, user);
}

void* kc_spawned(kc_handle* handle) {
    return handle && kc::HasLink(handle) ? At<void* (*)(void*)>(game::LinkTarget)(kc::LinkOf(handle)) : nullptr;
}

void kc_release(kc_handle* handle) {
    if (!handle) return;
    if ((At<uint32_t (*)(void*)>(game::HandleFinished)(handle->data) & 1) && !(At<uint32_t (*)(void*)>(game::HandleFailed)(handle->data) & 1))
        At<void (*)(void*, uint32_t)>(game::HandleRelease)(handle->data, 1);
}

void kc_actor_each(kc_actor_fn fn, void* user) { kc::WalkRegistry(nullptr, nullptr, fn, user); }

void* kc_actor_find(const char* name, const char* instance) { return kc::FindByName(name, instance); }

void* kc_actor_from_link(void* link) {
    if (!link || !(At<uint32_t (*)(void*)>(game::LinkValid)(link) & 1)) return nullptr;
    kc::ActorRef ref = At<kc::ActorRef (*)(void*)>(game::LinkToActor)(link);
    void* actor = ref.actor;
    At<void (*)(kc::ActorRef*)>(game::ActorRefRelease)(&ref);
    return actor;
}

const char* kc_actor_name(void* actor) {
    if (!actor) return "";
    void* a = actor;
    return *At<const char* const* (*)(void**)>(game::NameOf)(&a);
}

const char* kc_actor_instance_name(void* actor) { return actor ? At<const char* (*)(void*)>(game::InstanceNameOf)(actor) : nullptr; }

uint32_t kc_actor_find_tag(const char* tag, kc_actor_fn fn, void* user) {
    return tag ? kc::WalkRegistry(kc::HasTagKeep, tag, fn, user) : 0;
}

uint32_t kc_actor_near(const float pos[3], float radius, kc_actor_fn fn, void* user) {
    if (!pos || radius < 0) return 0;
    const kc::Sphere s = {{pos[0], pos[1], pos[2]}, radius * radius};
    return kc::WalkRegistry(kc::InSphere, &s, fn, user);
}

const char* kc_actor_info_by_hash(uint32_t hash) {
    void* table = **At<void***>(game::InfoTable);
    void* record = table && hash ? At<void* (*)(void*, uint32_t)>(game::InfoFind)(table, hash) : nullptr;
    return record ? static_cast<char*>(record) + kc::InfoName : nullptr;
}

bool kc_actor_transform_set(void* actor, const float m[12]) {
    if (!actor || !m) return false;
    kc::Place(actor, m, 0);
    return true;
}

bool kc_actor_move_to(void* actor, const float m[12]) {
    if (!actor || !m) return false;
    kc::Place(actor, m, 1);
    return true;
}

bool kc_actor_scale(void* actor, float out[3]) {
    if (!actor || !out) return false;
    memcpy(out, &Field<float>(actor, kc::ActorScale), 3 * sizeof(float));
    return true;
}

bool kc_actor_scale_set(void* actor, const float scale[3]) {
    if (!actor || !scale) return false;
    At<void (*)(void*, const float*)>(game::SetScale)(actor, scale);
    return true;
}

bool kc_actor_show(void* actor, bool on) {
    if (!actor) return false;
    if (on) {
        __atomic_fetch_or(&Field<uint32_t>(actor, kc::ActorFlags), kc::IsVisible, __ATOMIC_RELAXED);
    } else {
        __atomic_fetch_and(&Field<uint32_t>(actor, kc::ActorFlags), ~kc::IsVisible, __ATOMIC_RELAXED);
    }
    return true;
}

bool kc_actor_detach(void* actor) {
    void* attachment = actor ? At<void* (*)(void*)>(game::AttachmentOf)(actor) : nullptr;
    if (!attachment || Field<uint32_t>(attachment, kc::AttachmentState) != kc::Attached) return false;
    At<void (*)(void*)>(game::DetachAttachment)(attachment);
    return true;
}

bool kc_holder_connect(void* actor, const char* key, void* link) {
    if (!actor || !key || !link || !(At<uint32_t (*)(void*)>(game::LinkValid)(link) & 1)) return false;
    void* holder = At<void* (*)(void*)>(game::HolderOf)(actor);
    if (!holder) return false;
    const char* k = key;
    return At<uint32_t (*)(void*, const char**, void*)>(game::HolderConnect)(holder, &k, link) & 1;
}

bool kc_lod_forbid_model_only(void* actor, bool on) {
    void* lod = actor ? At<void* (*)(void*)>(game::LodOf)(actor) : nullptr;
    if (!lod) return false;
    uint32_t& flags = Field<uint32_t>(lod, kc::LodFlags);
    flags = on ? (flags | kc::ForbidModelOnly) : (flags & ~kc::ForbidModelOnly);
    return true;
}

bool kc_lod_hold(void* actor, uint32_t k, bool on) {
    void* lod = actor && k <= kc::MaxHold ? At<void* (*)(void*)>(game::LodOf)(actor) : nullptr;
    if (!lod) return false;
    if (on) {
        At<void (*)(void*, uint32_t)>(game::LodHoldSet)(lod, k);
    } else {
        __atomic_fetch_and(&Field<uint32_t>(lod, kc::LodHolds), ~(1u << (k + kc::HoldShift)), __ATOMIC_RELAXED);
    }
    return true;
}

bool kc_actor_pause_mask(void* actor, const char* mask, uint32_t flags, bool on) {
    if (!actor || !mask) return false;
    const uint32_t id = kc::Hash(mask);
    if (on) {
        At<void (*)(void*, uint32_t, uint32_t)>(game::PauseMaskPush)(actor, id, flags);
        return true;
    }
    return At<uint32_t (*)(void*, uint32_t)>(game::PauseMaskErase)(actor, id) & 1;
}

