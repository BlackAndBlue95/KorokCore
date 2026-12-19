#include <cstring>

#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    // the MapData GameData array flags
    constexpr uint32_t StampSlots = 300, PinSlots = 6;
    constexpr uint32_t StampPos = 0xf24fc2e7, StampType = 0x14d7f4c4, StampLayer = 0xd2025694;
    constexpr uint32_t PinPos = 0x5f93e70f, PinType = 0x1b62aa42;
    constexpr uint32_t InvalidType = Hash("Invalid");

    constexpr uint32_t MapScreen = Hash("AppMap_00");
    constexpr uintptr_t ScreenQueue = 0xb0;

    // the emphasized type and name the map object keeps, and the layout part that shows the type
    constexpr uintptr_t MapObject = 0x210, EmphasizeType = 0x1078, EmphasizeName = 0x107c;
    constexpr uintptr_t ScreenLayout = 0x160, LayoutPart = 0x98, PartType = 0x14, LayoutDirty = 0x88;

    // the field root's state holds the map's field mask
    constexpr uintptr_t FieldState = 0x128, FieldMask = 0xa58;

    void* Mask() {
        void* root = Global(game::FieldRoot);
        void* state = root ? Field<void*>(root, FieldState) : nullptr;
        return state ? Field<void*>(state, FieldMask) : nullptr;
    }

    // one per actor with an icon; the layout matches the game's icon node (entry at +0x20, link at +0x40, flag at +0x58)
    struct MapIcon {
        uint8_t pad[0x20];
        uint8_t entry[0x20];
        uint8_t link[0x18];
        uint8_t on;
        void* actor;
    };
    constexpr size_t MaxIcons = 64;
    constexpr uintptr_t RecordOwner = 0x10;   // the list a record is queued on; 0 once the game has taken it off
    constinit MapIcon icons[MaxIcons];

    // an icon is off and its record is not queued, so the slot can be reused
    bool Released(const MapIcon& icon) { return !icon.on && !*reinterpret_cast<void* const*>(icon.entry + RecordOwner); }

    MapIcon* IconFor(void* actor, bool create) {
        MapIcon* free = nullptr;
        for (MapIcon& icon : icons) {
            if (actor && icon.actor == actor) return &icon;
            if (!free && Released(icon)) free = &icon;
        }
        if (!create || !free) return nullptr;
        memset(free, 0, sizeof *free);
        At<void (*)(void*)>(game::MapIconInit)(free->entry);
        free->actor = actor;
        return free;
    }

    void* Screen() {
        void* screens = Global(game::ScreenMgr);
        return screens ? At<void* (*)(void*, uint32_t)>(game::MapScreenFind)(screens, MapScreen) : nullptr;
    }
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

uint32_t kc_map_stamp_list(kc_map_stamp* out, uint32_t cap) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < kc::StampSlots; i++) {
        uint32_t type = 0;
        if (!kc_flag_get_enum(kc::StampType, i, &type) || type == kc::InvalidType) continue;
        if (n < cap && out) {
            kc_map_stamp& s = out[n];
            kc_flag_get_vec2(kc::StampPos, i, s.pos);
            s.type = type;
            kc_flag_get_enum(kc::StampLayer, i, &s.layer);
            s.slot = static_cast<int32_t>(i);
        }
        n++;
    }
    return n < cap ? n : cap;
}

bool kc_map_stamp_add(const float pos[2], uint32_t type, uint32_t layer, int32_t* slot) {
    if (!pos || !slot) return false;
    for (uint32_t i = 0; i < kc::StampSlots; i++) {
        uint32_t current = 0;
        if (!kc_flag_get_enum(kc::StampType, i, &current) || current != kc::InvalidType) continue;
        if (!kc_flag_set_vec2(kc::StampPos, i, pos) || !kc_flag_set_enum(kc::StampLayer, i, layer) || !kc_flag_set_enum(kc::StampType, i, type))
            return false;
        *slot = static_cast<int32_t>(i);
        return true;
    }
    return false;
}

bool kc_map_stamp_remove(int32_t slot) {
    return slot >= 0 && static_cast<uint32_t>(slot) < kc::StampSlots && kc_flag_set_enum(kc::StampType, slot, kc::InvalidType);
}

uint32_t kc_map_pin_list(kc_map_pin* out, uint32_t cap) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < kc::PinSlots; i++) {
        uint32_t type = 0;
        if (!kc_flag_get_enum(kc::PinType, i, &type) || type == kc::InvalidType) continue;
        if (n < cap && out) {
            kc_map_pin& p = out[n];
            kc_flag_get_vec3(kc::PinPos, i, p.pos);
            p.type = type;
            p.slot = static_cast<int32_t>(i);
        }
        n++;
    }
    return n < cap ? n : cap;
}

bool kc_map_pin_add(const float pos[3], uint32_t type, int32_t* slot) {
    if (!pos || !slot) return false;
    for (uint32_t i = 0; i < kc::PinSlots; i++) {
        uint32_t current = 0;
        if (!kc_flag_get_enum(kc::PinType, i, &current) || current != kc::InvalidType) continue;
        if (!kc_flag_set_vec3(kc::PinPos, i, pos) || !kc_flag_set_enum(kc::PinType, i, type)) return false;
        *slot = static_cast<int32_t>(i);
        return true;
    }
    return false;
}

bool kc_map_pin_remove(int32_t slot) {
    return slot >= 0 && static_cast<uint32_t>(slot) < kc::PinSlots && kc_flag_set_enum(kc::PinType, slot, kc::InvalidType);
}

bool kc_map_emphasize(int32_t type, const char* name) {
    void* screen = kc::Screen();
    if (!screen) return false;
    // as the game's own emphasize does (1.4.3 inlines it into its callers)
    void* map = Field<void*>(screen, kc::MapObject);
    Field<int32_t>(map, kc::EmphasizeType) = type;
    Field<uint32_t>(map, kc::EmphasizeName) = kc::Hash(name ? name : "");
    void* layout = Field<void*>(Field<void*>(screen, kc::ScreenLayout), 8);
    void* part = Field<void*>(layout, kc::LayoutPart);
    if (Field<int32_t>(part, kc::PartType) != type) {
        Field<int32_t>(part, kc::PartType) = type;
        Field<uint64_t>(layout, kc::LayoutDirty) |= 0x20;
    }
    return true;
}

bool kc_map_show(const float center[3], int32_t zoom, bool icon, bool navi, bool challenge) {
    void* screen = kc::Screen();
    if (!screen || !center) return false;
    At<void (*)(void*, const float*, int32_t, uint8_t, uint8_t, uint8_t)>(game::MapShow)(screen, center, zoom, icon, navi, challenge);
    return true;
}

bool kc_map_icon(void* actor, bool on) {
    void* screen = kc::Screen();
    if (!screen || !actor) return false;
    kc::MapIcon* icon = kc::IconFor(actor, on);
    if (!icon) return !on;
    icon->on = on ? 1 : 0;
    At<void (*)(void*, void*, uint32_t)>(game::ActorLinkSet)(icon->link, actor, 0);
    At<void (*)(void*, void*)>(game::ListPush)(static_cast<char*>(screen) + kc::ScreenQueue, icon->entry);
    return true;
}

bool kc_map_reveal_depths(void) {
    void* mask = kc::Mask();
    if (!mask) return false;
    At<void (*)(void*)>(game::MapRevealDepths)(mask);
    return true;
}

bool kc_map_reveal_all(void) {
    void* mask = kc::Mask();
    if (!mask) return false;
    At<void (*)(void*)>(game::MapRevealClear)(mask);
    At<void (*)(void*)>(game::MapRevealRest)(mask);
    return true;
}
