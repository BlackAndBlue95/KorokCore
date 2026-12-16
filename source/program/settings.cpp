#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t MaxSettings = 32, MaxOptions = 8, KeySize = 32, LabelSize = 48, OptionSize = 24;
    constexpr size_t Rows = 5, TextSize = 1024, LineSize = 80;
    constexpr float Tilt = 0.6f;
    constexpr uint32_t PageButtons = KC_PAD_A | KC_PAD_B;
    constexpr uint32_t PageToggle = KC_PAD_RSTICK;
    constexpr char PageHeading[] = "Mod settings (R stick: back to the list)";

    enum Kind : uint8_t { Toggle, Choice, Slider, Action };

    struct Setting {
        kc_plugin* owner;
        char key[KeySize];
        char label[LabelSize];
        Kind kind;
        uint32_t count;
        char option[MaxOptions][OptionSize];
        float min, max, step, def;
        kc_fn fn;
        kc_settings_text_fn text;
        void* user;
    };

    constinit Setting settings[MaxSettings];
    constinit std::atomic<float> values[MaxSettings];
    constinit size_t settingCount;
    constinit bool loaded;
    constinit kc_plugin* page;
    constinit bool openHooked, closeHooked, updateHooked, frameHooked;
    constinit void* screen;
    constinit bool active;
    constinit size_t cursor;
    constinit int lastX, lastY;

    int Find(const kc_plugin* p, const char* key) {
        for (size_t i = 0; i < settingCount; i++)
            if (settings[i].owner == p && !strcmp(settings[i].key, key)) return int(i);
        return -1;
    }

    float Sanitize(const Setting& s, float v) {
        switch (s.kind) {
            case Toggle: return v >= 0.5f ? 1.0f : 0.0f;
            case Choice: {
                const float top = float(s.count - 1);
                return v < 0 ? 0.0f : v > top ? top : std::round(v);
            }
            case Slider: return v < s.min ? s.min : v > s.max ? s.max : v;
            case Action: return 0.0f;
        }
        return s.def;
    }

    void Save(size_t i) {
        const Setting& s = settings[i];
        if (s.kind == Action) return;
        const float v = values[i].load(std::memory_order_relaxed);
        char text[OptionSize];
        if (s.kind == Slider) snprintf(text, sizeof(text), "%g", v);
        else snprintf(text, sizeof(text), "%d", int(v));
        kc_config_set(s.owner, s.key, text);
    }

    // a missing key takes the default and writes it, so the file holds every setting after the first load
    void LoadValues() {
        if (loaded) return;
        loaded = true;
        for (size_t i = 0; i < settingCount; i++) {
            if (settings[i].kind == Action) continue;
            float v;
            if (kc_config_float(settings[i].owner, settings[i].key, &v)) {
                values[i].store(Sanitize(settings[i], v), std::memory_order_relaxed);
            } else {
                values[i].store(settings[i].def, std::memory_order_relaxed);
                Save(i);
            }
        }
    }

    void OnFrame(void*) { LoadValues(); }

    void Claim(bool on) {
        kc_claim_buttons(page, on ? PageButtons : 0);
        kc_claim_sticks(page, on ? KC_STICK_LEFT : 0);
    }

    // the game's own caption for the focused row
    void Restore() {
        At<void (*)(void*, void*)>(game::OptionsFocus)(screen, Field<void*>(screen, game::OptionsFocusItem));
    }

    void ShowPage() {
        active = true;
        cursor = 0;
        lastX = lastY = 0;
        Claim(true);
    }

    void HidePage() {
        if (!active) return;
        active = false;
        Claim(false);
        Restore();
        kc_pane_show(kc_pane_find(kc_screen_layout(screen), game::OptionsList), true);
    }

    // a stick held past Tilt in one direction is one step (+1 or -1), on the frame it crosses
    int Edge(float v, int& last) {
        const int d = v > Tilt ? 1 : v < -Tilt ? -1 : 0;
        const int e = d != last ? d : 0;
        last = d;
        return e;
    }

    void Change(size_t i, int dir) {
        const Setting& s = settings[i];
        const float v = values[i].load(std::memory_order_relaxed);
        float next = v;
        switch (s.kind) {
            case Toggle: next = v >= 0.5f ? 0.0f : 1.0f; break;
            case Choice: next = float((int(v) + dir + int(s.count)) % int(s.count)); break;
            case Slider: next = Sanitize(s, s.min + (std::round((v - s.min) / s.step) + dir) * s.step); break;
            case Action: return;
        }
        values[i].store(next, std::memory_order_relaxed);
        Save(i);
    }

    void Input() {
        kc_pad pad;
        if (!kc_read_pad(&pad)) return;
        if (pad.pressed & PageToggle) {
            if (active) HidePage();
            else ShowPage();
            return;
        }
        if (!active) return;
        if (pad.pressed & KC_PAD_B) {
            HidePage();
            return;
        }
        // kc_pad sticks: +y is up, +x is right (input.h)
        const int y = Edge(pad.left[1], lastY), x = Edge(pad.left[0], lastX);
        if (y > 0) cursor = cursor ? cursor - 1 : settingCount - 1;
        if (y < 0) cursor = cursor + 1 < settingCount ? cursor + 1 : 0;
        const Setting& s = settings[cursor];
        if (s.kind == Action) {
            if (pad.pressed & KC_PAD_A) s.fn(s.user);
        } else if (x) {
            Change(cursor, x);
        } else if ((pad.pressed & KC_PAD_A) && s.kind != Slider) {
            Change(cursor, 1);
        }
    }

    void ValueText(size_t i, char* out, size_t size) {
        const Setting& s = settings[i];
        const float v = values[i].load(std::memory_order_relaxed);
        switch (s.kind) {
            case Toggle: snprintf(out, size, "%s", v >= 0.5f ? "On" : "Off"); break;
            case Choice: snprintf(out, size, "%s", s.option[int(v)]); break;
            case Slider: snprintf(out, size, "%g", v); break;
            case Action: {
                const char* t = s.text ? s.text(s.user) : nullptr;
                snprintf(out, size, "%s", t && *t ? t : "Press A");
                break;
            }
        }
    }

    // ASCII text into the game's UTF-16 pane text
    void SetPane(void* layout, const char* pane, const char* text, size_t length) {
        uint16_t wide[TextSize];
        for (size_t i = 0; i < length; i++) wide[i] = uint8_t(text[i]);
        kc_pane_text(layout, pane, wide, uint32_t(length));
    }

    void Draw(void* s) {
        void* layout = kc_screen_layout(s);
        kc_pane_show(kc_pane_find(layout, game::OptionsList), false);
        char text[TextSize];
        size_t n = sizeof(PageHeading) - 1;
        memcpy(text, PageHeading, n);
        const size_t first = cursor / Rows * Rows;
        for (size_t i = first; i < settingCount && i < first + Rows && n + LineSize < sizeof(text); i++) {
            char value[OptionSize];
            ValueText(i, value, sizeof(value));
            n += size_t(snprintf(text + n, sizeof(text) - n, "\n%s%s: %s", i == cursor ? "> " : "  ", settings[i].label, value));
        }
        SetPane(layout, game::OptionsCaption, text, n);
    }

    void OnOpen(void* s, int, void*) {
        if (!settingCount || s != kc_screen_find(game::OptionsScreen)) return;
        screen = s;
        LoadValues();
    }

    void OnClose(void* s, int, void*) {
        if (s == screen) HidePage();
    }

    void OnUpdate(void* s, void*) {
        if (s != screen || !screen) return;
        Input();
        if (active) Draw(s);
    }

    // the first setting arms the hooks; that plugin owns the page's input claims
    int Register(kc_plugin* p, const char* key, const char* label, Setting& s) {
        if (!p || !key || !label || !*key || strlen(key) >= KeySize || strlen(label) >= LabelSize) return KC_EARGS;
        if (Closed()) return KC_ECLOSED;
        if (Find(p, key) >= 0) return KC_ECONFLICT;
        if (settingCount == MaxSettings) return KC_EFULL;
        if (!openHooked) {
            const int r = kc_on_screen_open(p, OnOpen, nullptr);
            if (r != KC_OK) return r;
            openHooked = true;
            page = p;
        }
        if (!closeHooked) {
            const int r = kc_on_screen_close(p, OnClose, nullptr);
            if (r != KC_OK) return r;
            closeHooked = true;
        }
        if (!updateHooked) {
            const int r = kc_on_screen_update(p, OnUpdate, nullptr);
            if (r != KC_OK) return r;
            updateHooked = true;
        }
        if (!frameHooked) {
            const int r = kc_on_frame(p, 0, OnFrame, nullptr);
            if (r != KC_OK) return r;
            frameHooked = true;
        }
        const size_t i = settingCount++;
        settings[i] = s;
        settings[i].owner = p;
        snprintf(settings[i].key, sizeof(settings[i].key), "%s", key);
        snprintf(settings[i].label, sizeof(settings[i].label), "%s", label);
        values[i].store(s.def, std::memory_order_relaxed);
        return KC_OK;
    }

    float Get(const kc_plugin* p, const char* key) {
        const int i = key ? Find(p, key) : -1;
        return i < 0 ? 0.0f : values[i].load(std::memory_order_relaxed);
    }
}
}

int kc_settings_toggle(kc_plugin* p, const char* key, const char* label, bool def) {
    kc::Setting s = {};
    s.kind = kc::Toggle;
    s.min = 0;
    s.max = 1;
    s.def = def ? 1 : 0;
    return kc::Register(p, key, label, s);
}

int kc_settings_choice(kc_plugin* p, const char* key, const char* label, const char* const* options, uint32_t count, uint32_t def) {
    if (!options || count < 1 || count > kc::MaxOptions || def >= count) return KC_EARGS;
    kc::Setting s = {};
    s.kind = kc::Choice;
    s.count = count;
    s.def = float(def);
    for (uint32_t i = 0; i < count; i++) {
        if (!options[i] || strlen(options[i]) >= kc::OptionSize) return KC_EARGS;
        snprintf(s.option[i], kc::OptionSize, "%s", options[i]);
    }
    return kc::Register(p, key, label, s);
}

int kc_settings_slider(kc_plugin* p, const char* key, const char* label, float min, float max, float step, float def) {
    if (!(min < max) || !(step > 0) || !(def >= min && def <= max)) return KC_EARGS;
    kc::Setting s = {};
    s.kind = kc::Slider;
    s.min = min;
    s.max = max;
    s.step = step;
    s.def = def;
    return kc::Register(p, key, label, s);
}

int kc_settings_action(kc_plugin* p, const char* key, const char* label, kc_fn fn, kc_settings_text_fn text, void* user) {
    if (!fn) return KC_EARGS;
    kc::Setting s = {};
    s.kind = kc::Action;
    s.fn = fn;
    s.text = text;
    s.user = user;
    return kc::Register(p, key, label, s);
}

bool kc_settings_get_bool(kc_plugin* p, const char* key) { return kc::Get(p, key) >= 0.5f; }

int32_t kc_settings_get_int(kc_plugin* p, const char* key) { return int32_t(kc::Get(p, key)); }

float kc_settings_get_float(kc_plugin* p, const char* key) { return kc::Get(p, key); }
