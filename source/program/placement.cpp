#include <cstring>

#include "core.hpp"
#include "kc/world.h"

namespace kc {
namespace {
    constexpr size_t MaxFilters = 32;
    constexpr size_t PoolNames = 1024;
    constexpr size_t PoolSize = 128;

    // the placement entry's Name (a string pointer) and Hash (u64)
    constexpr uintptr_t EntryName = 0x30, EntryHash = 0x38;
    // an actor's instance record, whose instance id (the placement's Hash) QueryGenericGetInstanceId reads
    constexpr uintptr_t ActorRecord = 0x370, RecordId = 0x88;

    constinit Callbacks<kc_placement_fn, MaxFilters> placements;
    constinit char pool[PoolNames][PoolSize];
    constinit uint32_t poolCursor;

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

    struct Lookup {
        uint64_t hash;
        void* actor;
    };

    void* FindPlaced(uint64_t hash) {
        Lookup l = {hash, nullptr};
        kc_actor_each([](void* actor, void* user) {
            Lookup& l = *static_cast<Lookup*>(user);
            void* record = Field<void*>(actor, ActorRecord);
            if (!l.actor && record && Field<uint64_t>(record, RecordId) == l.hash) l.actor = actor;
        }, &l);
        return l.actor;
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
