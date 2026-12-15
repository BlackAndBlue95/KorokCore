#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    // nn::ui2d::Pane
    constexpr uintptr_t Translate = 0x30, Flags = 0x58;
    constexpr uint8_t Visible = 0x1;

    template <typename F> F Virtual(void* object, uintptr_t slot) { return reinterpret_cast<F>((*static_cast<void***>(object))[slot / 8]); }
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
}

// the pane's property setter, id 0x10 being alpha
void kc_pane_alpha(void* pane, uint8_t alpha) {
    if (pane) kc::Virtual<void (*)(void*, uint32_t, uint8_t)>(pane, 0x38)(pane, 0x10, alpha);
}
