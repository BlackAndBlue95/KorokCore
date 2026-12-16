#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    // nn::ui2d::Pane
    constexpr uintptr_t Translate = 0x30, Flags = 0x58;
    constexpr uint8_t Visible = 0x1, Moved = 0x10;
}
}

using kc::At;
using kc::Field;

void* kc_screen_find(const char* name) {
    void* mgr = name ? *At<void**>(kc::game::ScreenMgr) : nullptr;
    void* names = mgr ? Field<void*>(mgr, 0x28) : nullptr;
    if (!names) return nullptr;
    const uint32_t i = kc::Virtual<uint32_t (*)(void*, uint32_t)>(names, 0x48)(names, kc::Hash(name));
    return i < Field<uint32_t>(mgr, 8) ? Field<void**>(mgr, 0x10)[i] : nullptr;
}

void* kc_screen_layout(void* screen) { return screen ? Field<void*>(screen, 0x28) : nullptr; }

void* kc_pane_find(void* layout, const char* name) { return layout ? kc_pane_find_in(Field<void*>(layout, 0x18), name) : nullptr; }

void* kc_pane_find_in(void* pane, const char* name) {
    return pane && name ? kc::Virtual<void* (*)(void*, const char*, bool)>(pane, 0x80)(pane, name, true) : nullptr;
}

bool kc_pane_visible(void* pane) { return pane && (Field<uint8_t>(pane, kc::Flags) & kc::Visible); }

void kc_pane_show(void* pane, bool visible) {
    if (!pane) return;
    uint8_t& f = Field<uint8_t>(pane, kc::Flags);
    f = visible ? f | kc::Visible : f & ~kc::Visible;
}

void kc_pane_move(void* pane, float x, float y) {
    if (!pane) return;
    Field<float>(pane, kc::Translate) = x;
    Field<float>(pane, kc::Translate + 4) = y;
    Field<uint8_t>(pane, kc::Flags) |= kc::Moved;
}

// the pane's property setter, id 0x10 being alpha
void kc_pane_alpha(void* pane, uint8_t alpha) {
    if (pane) kc::Virtual<void (*)(void*, uint32_t, uint8_t)>(pane, 0x38)(pane, 0x10, alpha);
}

namespace kc {
namespace {
    // the screen registry and the UI manager, as the screen calls take them
    void* Registry() { return *At<void**>(game::ScreenMgr); }

    constexpr uint32_t CtrlGuide = Hash("CtrlGuide_00");
    constexpr uint32_t ActionGuide = Hash("ActionGuide_00");
    constexpr uint32_t DoCommand = Hash("DoCommand_00");

}
}

using kc::At;

bool kc_screen_open(const char* name, int32_t mode) {
    void* screen = kc_screen_find(name);
    if (!screen) return false;
    kc::Virtual<void (*)(void*, int32_t)>(screen, 0x28)(screen, mode);
    return true;
}

bool kc_screen_close(const char* name, int32_t mode) {
    void* screen = kc_screen_find(name);
    if (!screen) return false;
    kc::Virtual<void (*)(void*, int32_t)>(screen, 0x30)(screen, mode);
    return true;
}

void* kc_screen_load(const char* name) {
    void* ui = kc::Global(kc::game::UiMgr);
    void* mgr = ui && name ? *At<void**>(kc::game::ScreenMgr) : nullptr;
    void* names = mgr ? Field<void*>(mgr, 0x28) : nullptr;
    if (!names) return nullptr;
    // the game marks an unknown name's index as loaded and builds a loaded screen a second time
    const uint32_t hash = kc::Hash(name);
    const uint32_t i = kc::Virtual<uint32_t (*)(void*, uint32_t)>(names, 0x48)(names, hash);
    if (i >= Field<uint32_t>(mgr, 8) || Field<void**>(mgr, 0x10)[i]) return nullptr;
    return At<void* (*)(void*, uint32_t)>(kc::game::ScreenLoad)(ui, hash);
}

void kc_screen_unload(const char* name) {
    void* ui = kc::Global(kc::game::UiMgr);
    if (ui && name) At<void (*)(void*, uint32_t)>(kc::game::ScreenUnload)(ui, kc::Hash(name));
}

bool kc_pane_text(void* layout, const char* pane, const uint16_t* text, uint32_t length) {
    if (!layout || !pane || (!text && length)) return false;
    kc::Text t = {text, length, ~uint64_t(0)};
    At<void (*)(void*, const char*, void*, bool, uint64_t)>(kc::game::PaneText)(layout, pane, &t, true, 0);
    return true;
}

bool kc_pane_colour(void* pane, uint32_t corner, uint32_t rgba) {
    if (!pane || corner > 3) return false;
    for (uint32_t i = 0; i < 4; i++) kc::Virtual<void (*)(void*, uint32_t, uint8_t)>(pane, 0x48)(pane, corner * 4 + i, uint8_t(rgba >> (24 - 8 * i)));
    return true;
}

bool kc_layout_load(const char* category) {
    void* registry = kc::Registry();
    if (!registry || !category) return false;
    // the loader's object: the GOT slot holds a variable's address, and that variable holds the object
    void** var = reinterpret_cast<void**>(*At<void**>(kc::game::LayoutLoaderGot));
    void* obj = var ? *var : nullptr;
    void* loader = Field<void*>(registry, kc::game::LayoutLoaderSlot);
    if (!obj || !loader) return false;
    const char* c = category;
    At<void (*)(void*, void*, void*, const char**, int32_t, void*)>(kc::game::LayoutArchiveLoad)(
        loader, Field<void*>(obj, kc::game::LayoutLoaderField), At<void*>(kc::game::LayoutArchiveTag), &c, 1, *At<void**>(kc::game::LayoutArchiveGot));
    return true;
}

bool kc_layout_ready(void) {
    void* registry = kc::Registry();
    void* archives = registry ? Field<void*>(registry, kc::game::LayoutLoaderSlot) : nullptr;
    return archives && At<bool (*)(void*)>(kc::game::LayoutArchiveDone)(archives);
}

bool kc_ctrl_guide(bool on) {
    void* registry = kc::Registry();
    void* screen = registry ? At<void* (*)(void*, uint32_t)>(kc::game::CtrlGuideScreen)(registry, kc::CtrlGuide) : nullptr;
    if (!screen) return false;
    Field<uint8_t>(screen, 0x1d1) = on;
    return true;
}

bool kc_action_guide(int32_t type) {
    void* registry = kc::Registry();
    void* screen = registry ? At<void* (*)(void*, uint32_t)>(kc::game::ScreenWindow)(registry, kc::ActionGuide) : nullptr;
    if (!screen) return false;
    At<void (*)(void*, int32_t)>(kc::game::ActionGuideSetType)(screen, type);
    return true;
}

bool kc_do_command_close(bool force) {
    void* registry = kc::Registry();
    void* screen = registry ? At<void* (*)(void*, uint32_t)>(kc::game::DoCommandScreen)(registry, kc::DoCommand) : nullptr;
    if (!screen) return false;
    Field<uint8_t>(screen, 0x1ef) = force;
    return true;
}
