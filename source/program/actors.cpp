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
                void* actor = At<void* (*)(void*)>(game::EntryActor)(entry);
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

    // the named-actor lookup that QueryFindActorPositionByName uses, with no flags; the event manager keeps the names
    void* FindByName(const char* name, const char* instance) {
        void* registry = *At<void**>(game::EventMgr);
        if (!registry || !name) return nullptr;
        const char* nameRef = name;
        const char* instanceRef = instance ? instance : "";
        void* link = At<void* (*)(void*, const char**, const char**)>(game::FindNamedActor)(registry, &nameRef, &instanceRef);
        if (!link) return nullptr;
        ActorRef ref = At<ActorRef (*)(void*)>(game::LinkToActorRef)(link);
        void* actor = ref.actor;
        At<void (*)(ActorRef*)>(game::ActorRefRelease)(&ref);
        return actor;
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
    At<void (*)(void*, const float*, uint32_t)>(game::SetTransform)(actor, m, 0);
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

