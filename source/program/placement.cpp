#include <atomic>
#include <cstring>

#include "core.hpp"
#include "kc/world.h"

namespace kc {
namespace {
    constexpr size_t MaxFilters = 32;
    // a name given to an entry is kept once and for good, since the game holds the pointer as long as the entry lives
    constexpr size_t NameBytes = 0x2000, NameSlots = 1024, LongestName = 127;

    // the placement entry's Name (a string pointer) and Hash (u64)
    constexpr uintptr_t EntryName = 0x30, EntryHash = 0x38;
    // an actor's instance record, whose instance id (the placement's Hash) QueryGenericGetInstanceId reads
    constexpr uintptr_t ActorRecord = 0x370, RecordId = 0x88;

    constinit Callbacks<kc_placement_fn, MaxFilters> placements;
    constinit char names[NameBytes];
    // offsets into names; 0 is an empty slot, so the first name starts at 1
    constinit std::atomic<uint32_t> nameSlots[NameSlots];
    constinit std::atomic<uint32_t> namesUsed{1};
    constinit std::atomic<bool> namesFullSaid;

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

    uint32_t NameHash(const char* s, size_t n) {
        uint32_t h = 2166136261u;
        for (size_t i = 0; i < n; i++) h = (h ^ uint8_t(s[i])) * 16777619u;
        return h;
    }

    // the kept copy of a name, made the first time it's seen; null once the store is full. Loader threads race here,
    // so a copy is only published by the slot's compare-exchange, and a loser keeps probing
    const char* KeepName(const char* name, size_t n) {
        uint32_t mine = 0;
        for (uint32_t k = 0, i = NameHash(name, n) % NameSlots; k < NameSlots; k++, i = (i + 1) % NameSlots) {
            uint32_t at = nameSlots[i].load(std::memory_order_acquire);
            if (!at) {
                if (!mine) {
                    if (namesUsed.load(std::memory_order_relaxed) + n + 1 > NameBytes) return nullptr;
                    mine = namesUsed.fetch_add(uint32_t(n + 1), std::memory_order_relaxed);
                    if (mine + n + 1 > NameBytes) return nullptr;
                    std::memcpy(names + mine, name, n);
                    names[mine + n] = 0;
                }
                if (nameSlots[i].compare_exchange_strong(at, mine, std::memory_order_release, std::memory_order_acquire))
                    return names + mine;
            }
            if (!std::strncmp(names + at, name, n) && !names[at + n]) return names + at;
        }
        return nullptr;
    }

    int SetPlacementName(void* entry, const char* name) {
        const size_t n = strnlen(name, LongestName + 1);
        if (n > LongestName) return KC_EARGS;
        const char* kept = KeepName(name, n);
        if (!kept) {
            if (!namesFullSaid.exchange(true, std::memory_order_relaxed))
                kc_log("korokcore: the %zu bytes for placement names are used up; entries keep the names they have", NameBytes);
            return KC_EFULL;
        }
        Field<const char*>(entry, EntryName) = kept;
        return KC_OK;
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

int kc_placement_set_name(void* entry, const char* name) { return entry && name ? kc::SetPlacementName(entry, name) : KC_EARGS; }

void kc_placement_set_hash(void* entry, uint64_t hash) {
    if (entry) kc::Field<uint64_t>(entry, kc::EntryHash) = hash;
}

void* kc_actor_find_hash(uint64_t hash) { return hash ? kc::FindPlaced(hash) : nullptr; }
