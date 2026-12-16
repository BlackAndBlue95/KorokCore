#include "core.hpp"

using kc::At;
namespace game = kc::game;

namespace kc {
namespace {
    using Name = const char* const*;
    using AddFn = void (*)(void*, Name, Name, int32_t, int32_t, int32_t, int32_t, bool, int32_t, int32_t, int32_t, int32_t,
                           int32_t, int32_t, int32_t*, bool);

    void* Pouch(const char* name, int32_t count, kc_pouch_reason reason) {
        if (!name || count < 1 || reason > KC_POUCH_AUTOBUILDER) return nullptr;
        return *At<void**>(game::Pouch);
    }

    constexpr uint32_t PouchLists = 12;

    struct Lookup {
        const char* name;
        int32_t index;
    };

    // the item's category from the info table is not the number of its pouch list, so every list is searched
    int32_t IndexOf(const char* name) {
        Lookup l = {name, -1};
        for (uint32_t c = 0; c < PouchLists && l.index < 0; ++c) {
            kc_pouch_each(c, [](const char* n, int32_t i, int32_t, int32_t, bool, void* user) {
                Lookup& l = *static_cast<Lookup*>(user);
                if (l.index < 0 && !strcmp(n, l.name)) l.index = i;
            }, &l);
        }
        return l.index;
    }

    // the arguments the game's node passes; it never sets the four -1s
    int32_t Add(const char* name, int32_t count, kc_pouch_reason reason, int32_t effectType, int32_t effectValue) {
        void* pouch = Pouch(name, count, reason);
        int32_t category = 0;
        if (!pouch || !At<bool (*)(int32_t*, Name)>(game::ItemCategory)(&category, &name)) return -1;
        const int32_t before = kc_pouch_count(name);
        int32_t index = -1;
        At<AddFn>(game::PouchAdd)(pouch, &name, At<Name>(game::EmptyName), category, count, 1, reason, false, effectType,
                                   effectValue, -1, -1, -1, -1, &index, true);
        // the game gives the index only when the item takes a new element; one that stacks is looked up
        if (index < 0 && kc_pouch_count(name) > before) index = IndexOf(name);
        return index;
    }
}
}

int32_t kc_pouch_add(const char* name, int32_t count, kc_pouch_reason reason) { return kc::Add(name, count, reason, 0, -1); }

int32_t kc_pouch_add_effect(const char* name, kc_pouch_reason reason, int32_t effect_type, int32_t effect_value) {
    return kc::Add(name, 1, reason, effect_type, effect_value);
}

bool kc_pouch_remove(const char* name, int32_t count, kc_pouch_reason reason) {
    void* pouch = kc::Pouch(name, count, reason);
    if (!pouch) return false;
    if (reason == KC_POUCH_SELL) {
        At<void (*)(void*, kc::Name, int32_t)>(game::PouchSell)(pouch, &name, count);
        return true;
    }
    if (!At<bool (*)(void*, kc::Name, int32_t, bool, bool)>(game::PouchCanRemove)(pouch, &name, count, false, true)) return false;
    At<void (*)(void*, kc::Name, int32_t, bool, int32_t, bool)>(game::PouchRemove)(pouch, &name, count, true, reason, false);
    return true;
}

int32_t kc_pouch_count(const char* name) {
    void* pouch = name ? *At<void**>(game::Pouch) : nullptr;
    return pouch ? At<int32_t (*)(void*, kc::Name, int32_t)>(game::PouchCount)(pouch, &name, 0) : 0;
}
