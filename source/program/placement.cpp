#include <cstring>

#include "core.hpp"
#include "kc/world.h"

namespace kc {
namespace {
    constexpr size_t MaxFilters = 32;
    constexpr size_t Buckets = 16384;
    constexpr size_t PoolNames = 1024;
    constexpr size_t PoolSize = 128;

    // the placement entry's Name (a string pointer) and Hash (u64)
    constexpr uintptr_t EntryName = 0x30, EntryHash = 0x38;

    // the placement walk's frame: the entry's Hash at sp+0x148, the create's out slot at x29-0x30
    constexpr uintptr_t WalkHash = 0x148, WalkSlot = 0x30;

    // a slot item is the instance record its actor keeps at +0x370; its flags word has the alive bit at bit 4
    constexpr uintptr_t ItemFlags = 0x98, ActorRecord = 0x370;
    constexpr uint32_t Alive = 1u << 4;

    // a live placement: its hash (the game's walk key), its slot record and the record's index
    struct Placed {
        uint64_t hash;
        void* item;
        uint32_t slot;
    };

    // a bucket whose record was reused by another create; probes continue past it
    void* const Dropped = reinterpret_cast<void*>(uintptr_t(1));

    // the bucket of the newest entry for a record index, bucket + 1 (0 when none)
    struct SlotRef {
        uint32_t slot;
        uint32_t bucket1;
    };

    constinit Callbacks<kc_placement_fn, MaxFilters> placements;
    constinit Placed table[Buckets];
    constinit SlotRef bySlot[Buckets];
    constinit char pool[PoolNames][PoolSize];
    constinit uint32_t poolCursor;

    size_t Bucket(uint64_t hash) { return size_t((hash ^ (hash >> 29)) & (Buckets - 1)); }
    size_t SlotBucket(uint32_t slot) { return size_t((slot * 0x9e3779b1u) >> 18) & (Buckets - 1); }

    // the entry for a record index, or the first free one to claim; NULL when the index table is full
    SlotRef* SlotFor(uint32_t slot) {
        for (size_t i = SlotBucket(slot), n = 0; n < Buckets; n++, i = (i + 1) & (Buckets - 1)) {
            SlotRef& s = bySlot[i];
            if (s.bucket1 == 0 || s.slot == slot) return &s;
        }
        return nullptr;
    }

    void Created(kc_regs* r, void*) {
        void* item = reinterpret_cast<void*>(r->x[0]);
        if (!item) return;
        const uint64_t hash = Field<uint64_t>(reinterpret_cast<void*>(r->sp), WalkHash);
        if (hash == 0) return;
        const uint32_t slot = Field<uint32_t>(reinterpret_cast<void*>(r->x[29] - WalkSlot), 0);
        SlotRef* ref = SlotFor(slot);
        if (!ref) return;

        // the record was reused: the older entry for this record index is no longer its placement
        if (ref->bucket1) {
            Placed& old = table[ref->bucket1 - 1];
            void* cur = __atomic_load_n(&old.item, __ATOMIC_ACQUIRE);
            if (cur && cur != Dropped && old.slot == slot && old.hash != hash) __atomic_store_n(&old.item, Dropped, __ATOMIC_RELEASE);
        }

        size_t target = Buckets;
        size_t i = Bucket(hash);
        for (size_t n = 0; n < Buckets; n++, i = (i + 1) & (Buckets - 1)) {
            Placed& e = table[i];
            void* cur = __atomic_load_n(&e.item, __ATOMIC_ACQUIRE);
            if (!cur) {
                if (target == Buckets) target = i;
                break;
            }
            if (cur == Dropped) {
                if (target == Buckets) target = i;
            } else if (e.hash == hash) {
                target = i;
                break;
            }
        }
        if (target == Buckets) return;

        Placed& e = table[target];
        e.hash = hash;
        e.slot = slot;
        __atomic_store_n(&e.item, item, __ATOMIC_RELEASE);
        ref->slot = slot;
        ref->bucket1 = uint32_t(target + 1);
    }

    uint64_t (*EntryNext)(void*, void*);
    uint64_t Entry(void* out, void* node) {
        const uint64_t r = EntryNext(out, node);
        if (placements.count) placements.Run(out);
        return r;
    }

    int ArmPlacement() {
        static constinit int armed = -1;
        if (armed < 0) armed = AddFunc(&core, game::PlacementEntry, CoreOrder, reinterpret_cast<void*>(Entry), reinterpret_cast<void**>(&EntryNext));
        return armed;
    }

    void ClearOnScene(int what, void*) {
        if (what != int(KC_SCENE_LOAD_START)) return;
        for (Placed& e : table) {
            e.hash = 0;
            __atomic_store_n(&e.item, nullptr, __ATOMIC_RELEASE);
            e.slot = 0;
        }
        for (SlotRef& s : bySlot) s = SlotRef{0, 0};
    }

    struct Owner {
        void* record;
        void* actor;
    };

    // the record holds no pointer to its actor, so the live actors are searched for the one that keeps it
    void* ActorOf(void* item) {
        Owner o = {item, nullptr};
        kc_actor_each([](void* actor, void* user) {
            Owner& o = *static_cast<Owner*>(user);
            if (!o.actor && Field<void*>(actor, ActorRecord) == o.record) o.actor = actor;
        }, &o);
        return o.actor;
    }

    void* FindPlaced(uint64_t hash) {
        for (size_t i = Bucket(hash), n = 0; n < Buckets; n++, i = (i + 1) & (Buckets - 1)) {
            Placed& e = table[i];
            void* item = __atomic_load_n(&e.item, __ATOMIC_ACQUIRE);
            if (!item) return nullptr;
            if (item == Dropped || e.hash != hash) continue;
            const uint32_t flags = __atomic_load_n(&Field<uint32_t>(item, ItemFlags), __ATOMIC_ACQUIRE);
            return flags & Alive ? ActorOf(item) : nullptr;
        }
        return nullptr;
    }

    void SetPlacementName(void* entry, const char* name) {
        char* slot = pool[poolCursor++ % PoolNames];
        std::strncpy(slot, name, PoolSize - 1);
        slot[PoolSize - 1] = 0;
        Field<const char*>(entry, EntryName) = slot;
    }

    int PlacementFilter(const kc_plugin* p, int order, kc_placement_fn fn, void* user) {
        if (!p || !fn) return KC_EARGS;
        if (Closed()) return KC_ECLOSED;
        const int r = ArmPlacement();
        return r == KC_OK ? placements.Add(order, fn, user) : r;
    }
}

void StartPlacement() {
    AddInline(&core, game::PlacementCreated, CoreOrder, Created, nullptr);
    OnScene(ClearOnScene, nullptr);
}
}

int kc_filter_placement(kc_plugin* p, int order, kc_placement_fn fn, void* user) { return kc::PlacementFilter(p, order, fn, user); }

const char* kc_placement_name(void* entry) { return entry ? kc::Field<const char*>(entry, kc::EntryName) : nullptr; }

uint64_t kc_placement_hash(void* entry) { return entry ? kc::Field<uint64_t>(entry, kc::EntryHash) : 0; }

void kc_placement_set_name(void* entry, const char* name) {
    if (entry && name) kc::SetPlacementName(entry, name);
}

void kc_placement_set_hash(void* entry, uint64_t hash) {
    if (entry) kc::Field<uint64_t>(entry, kc::EntryHash) = hash;
}

void* kc_actor_find_hash(uint64_t hash) { return hash ? kc::FindPlaced(hash) : nullptr; }
