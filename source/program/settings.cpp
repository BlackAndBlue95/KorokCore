#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "core.hpp"
#include "logo_bntx.h"

namespace kc {
namespace {
    constexpr size_t MaxOptions = 100;
    constexpr size_t KeySize = 32, LabelSize = 48, HelpSize = 160, OptionSize = 24, TitleSize = 32;
    constexpr uint32_t MaxSteps = 100;
    // a float holds every whole number up to this
    constexpr int32_t MaxWhole = 1 << 24;

    // our rows' option ids come after the game's (0 to 13); its message labels print an id with two digits
    constexpr uint32_t FirstId = 20, ButtonId = 99;
    // the rows the views share: a row for each page, a page's toggles, then its other settings. The list puts each
    // page's load toggle, in the toggles' rows, under the page's own row. More than fit go in parts, which a choice row
    // above the others switches between
    constexpr size_t MaxSlots = ButtonId - FirstId;
    constexpr uint32_t ListRows = 16, PartToggles = 30, PartChoices = 30;
    static_assert(ListRows + PartToggles + PartChoices + 1 <= MaxSlots);
    static_assert(MaxOptions <= MaxSteps + 1);

    constexpr char OptionsFile[] = "LayoutMsg/SystemOption_00";
    constexpr char TitlePane[] = "T_Title_00";
    constexpr char NoActionText[] = "Press A";
    constexpr char LoadLabel[] = "Load when the game starts";
    constexpr char OpenText[] = "Open settings", NotRunningText[] = "Not running", FailedText[] = "Did not start";
    constexpr char EmptyText[] = "No settings";
    constexpr char ListParts[] = "Plugins", PageParts[] = "Settings";
    constexpr char ListPartsHelp[] = "More plugins than one screen holds. Left and right show the others.";
    constexpr char PagePartsHelp[] = "More settings than one screen holds. Left and right show the others.";

    // the KorokCore button, under the amiibo button, is a copy of it
    constexpr char AmiiboPart[] = "Pa_AmiiboBtn_00";
    constexpr char AmiiboPicture[] = "P_amiibo_00";
    // both looks' text, which share this ID
    constexpr char ButtonPane[] = "T_Text_00";
    constexpr char ButtonText[] = "KorokCore";
    // a page's row on the list is a toggle row whose box reaches down beside the load toggle: the panes it changes,
    // and the game's first toggle row, which keeps the look the layout gives them
    constexpr char ToggleTemplate[] = "Pa_ToggleBtn_00";
    constexpr char WidthPane[] = "N_BtnWidth_00", SpacePane[] = "N_BtnSpace_00";
    constexpr char BarPane[] = "W_Base_02", LabelPane[] = "T_Option_00";
    // a toggle's fill behind each half, and each half's text
    constexpr char FillPane[] = "W_CheckL_00", OtherFillPane[] = "W_CheckR_00";
    constexpr char OnPane[] = "T_BtnON_00", OffPane[] = "T_BtnOFF_00";
    constexpr char ButtonHelp[] = "Settings for the mods built on KorokCore.";
    constexpr char ListTitle[] = "KorokCore";
    // the logo the button shows in place of the amiibo picture, served from the module
    constexpr char LogoFile[] = "UI/Tex/KorokCore/Logo.bntx";

    // the caption box fits about this many characters a line; the game's own captions break before 50
    constexpr size_t CaptionColumns = 46, CaptionSize = 256;

    constexpr uint32_t BackButton = KC_PAD_B, ResetButton = KC_PAD_Y;
    // rows off the view move this far down, out of the cursor's reach
    constexpr float Away = 10000.0f;
    // updates between refreshes of action text
    constexpr uint32_t RefreshUpdates = 15;
    // frames without an Options update before the buttons go back to the game and changes are written
    constexpr uint32_t QuietFrames = 2;

    // the game's option table, at the UI manager's +0x5a0
    constexpr game::Ver UiOptions = {0x5a0, 0x5e8};
    constexpr size_t MaxEntries = 96;

    enum RowKind : uint32_t { RowToggle, RowChoice, RowAmiibo, RowSeparator };

    struct Option {
        uint32_t id;
        RowKind kind;
        uint32_t extra;           // copied into the row
        uint32_t reserved0;
        uint32_t count;           // a choice row's options; its steps read this, so a row can be given another setting
        uint32_t reserved1;
        const uint32_t* names;    // per option, an index into the game's value names; a step writes that name's hash
        uint32_t flag;            // GameData hash of the value; ours have 0, which no flag has, so the game's reads and writes miss
        uint32_t shown;           // GameData bool that shows the row; 0 always shows it
    };
    static_assert(sizeof(Option) == 0x28);

    struct Table {
        uint32_t count;
        Option* entries;
    };

    // the screen's rows top to bottom: kind, and index among the rows of that kind
    struct ListItem {
        RowKind kind;
        uint32_t index;
    };

    template <typename T> struct Array {
        uint32_t count;
        T* items;
    };

    // UISystemOptionScreen
    constexpr uintptr_t ScreenLayout = 0x28;
    constexpr uintptr_t ScreenAmiibo = 0x1a8, ScreenToggles = 0x1b0, ScreenChoices = 0x1c0, ScreenSeparators = 0x1d0;
    constexpr uintptr_t ScreenList = 0x1e0;
    constexpr uintptr_t ScreenDecided = 0x210;    // the id of the row A last decided; -1 after a focus change
    constexpr uintptr_t ScreenFocused = 0x218;    // the focused row's button
    constexpr uintptr_t ScreenInput = 0x38;       // vtable: the screen's UI input, NULL while it takes none
    constexpr uintptr_t ScreenAddPart = 0x1d8;    // vtable (screen, heap, template part, part): a cloned part's buttons
    constexpr uintptr_t InputBits = 0x8;
    constexpr uint32_t InputLeft = 0x440000, InputRight = 0x880000;

    // a row holds its part at +0x20; a part (a separator is one) holds its nn::ui2d pane at +0x18
    constexpr uintptr_t RowPart = 0x20, PartPane = 0x18;
    constexpr size_t PartSize = 0x98;
    // the Init calls copy the entry's id and flag into the row, then read the label and value text by the id
    constexpr uintptr_t ToggleId = 0x2c, ToggleFlag = 0x30, ChoiceId = 0x48, ChoiceIndex = 0x4c;
    constexpr uintptr_t ChoiceLeft = 0x38;
    constexpr uintptr_t ButtonOn = 0x89;          // a toggle button's state
    constexpr uintptr_t ButtonPress = 0x38;       // vtable
    constexpr uintptr_t PaneParent = 0x18, PaneX = 0x30, PaneY = 0x34, PaneWidth = 0x50, PaneHeight = 0x54;
    constexpr uintptr_t PaneFlags = 0x58;
    // a text pane's ID: the game sets text on every pane whose ID is "@" and the name asked for, or "@" and its own name
    constexpr uintptr_t TextId = 0xe0;
    constexpr char OwnNameId[] = "@";
    // a text box's room in characters, its end included, and the virtual that makes more; it never uses its device
    constexpr uintptr_t TextRoom = 0x110, TextAllocate = 0x130;
    constexpr uintptr_t PaneMaterial = 0x58;      // vtable (pane, index) -> its material
    constexpr uintptr_t MaterialTexMaps = 0x18, TexMapTexture = 0x8;
    constexpr size_t HandleSize = 0x28;
    constexpr game::Ver UiTextureOwner = {0xb08, 0xb50};    // the UI manager's: what its texture loads pass in their args

    // resource load args as the game's UI fills them for its textures
    struct LoadArgs {
        const void* vtable;
        uint8_t head[8];
        const char* label;
        uint8_t options[24];
        void* owner;
        uint8_t rest[40];
        const char* name;         // "" for the name asked for
        uint64_t tail;
    };
    static_assert(offsetof(LoadArgs, owner) == 0x30 && offsetof(LoadArgs, name) == 0x60 && sizeof(LoadArgs) == 0x70);
    constexpr uint8_t PaneVisible = 0x1, PaneMoved = 0x10;

    enum Kind : uint8_t { Toggle, Choice, Slider, Action };

    // what a register call asks for
    struct Spec {
        Kind kind;
        bool whole;               // an int setting: whole numbers, stored without a fraction
        uint32_t count;           // positions: a choice's options, a slider's steps plus one, 1 for a toggle or an action
        float min, max, step, def;
        kc_fn fn;
        kc_settings_text_fn text;
        void* user;
    };

    // the strings are kept in the store; "" is no help, and the caption is the label
    struct Setting : Spec {
        kc_plugin* owner;
        const char* key;
        const char* label;
        const char* help;
        const char* options;      // a choice's option names, one after another
        uint16_t page;
        bool pending;             // registered before the SD card could be read
        kc_settings_format_fn format;
        void* formatUser;
        kc_settings_shown_fn shown;
        void* shownUser;
        std::atomic<float> value;
        std::atomic<bool> dirty;
    };

    // an NRO's page, whose load toggle is on the list, or the page of a plugin from outside the plugins folder
    struct PluginPage {
        const kc_plugin* owner;   // NULL for an NRO's
        const char* file;
        char title[TitleSize];
        const char* help;         // the load toggle's caption
        int toggle;               // the load toggle's setting, or -1
        PluginState state;        // how the NRO's start went
        bool conditional;         // one of its settings has a shown callback
    };

    struct Watcher {
        const kc_plugin* owner;
        kc_settings_change_fn fn;
        void* user;
    };

    // what one of our rows shows: a setting of a page, a page on the list, or the choice of part
    struct Slot {
        int setting;
        int page;
        bool parts;
    };

    // what the build made of one Options screen; the game has one at the title and one in play
    constexpr size_t MaxScreens = 2, MaxRows = 112;
    // a view is a page's index, or one of these
    constexpr int GameView = -2, ListView = -1, NoView = -3;
    enum LogoState : uint8_t { LogoNone, LogoLoading, LogoShown, LogoMissing };
    struct Row {
        ListItem item;
        void* object;
        void* pane;
        float rest;               // the pane's y before the layout
        bool shown;               // whether the game showed it
        bool on;                  // in the view
        int slot;                 // -1 for the game's rows and the button
    };
    struct Screen {
        void* screen;
        uint32_t count;           // rows; the slots' are the last
        Row rows[MaxRows];
        void* button;             // the KorokCore button's row
        int view;
        uint32_t part;            // the part of the view shown
        int open;                 // the view the next update turns to
        int top;                  // the view's first slot, or -1
        bool stray;               // the cursor went to a row off the view
        bool relayout;            // a change on the page may show or hide rows
        uint32_t seen;            // the changes from code its rows have read
        uint32_t held;            // buttons held at the last update
        uint32_t updates;
        float bar, label;         // the first toggle row's bar height and label y
        float drop;               // from a row's middle to the middle of it and the row under it
        LogoState logo;
        alignas(8) uint8_t handle[HandleSize];    // the logo's resource
    };

    constinit List<Setting*> settings;
    constinit bool pendingAny;
    constinit std::atomic<bool> unsaved;
    constinit std::atomic<uint32_t> changes;  // values set from code

    constinit List<PluginPage*> pages;
    constinit List<Watcher> watchers;

    // a plugin's config, read once for a run of its settings
    struct Config {
        const kc_plugin* owner;
        uint32_t seen;
        char* text;
        bool failed;

        void Drop() {
            GameFree(text);
            *this = {};
        }
    };
    // registration has its own, as pending settings load on the game's threads meanwhile
    constinit Config registering;
    constinit std::atomic_flag loading;

    constinit bool armed;
    constinit int armResult;
    constinit bool logoServed;

    constinit Slot slots[MaxSlots];
    constinit uint32_t toggleSlots, choiceSlots, pageSlots;
    constinit bool sized, hasParts;
    // the view last bound and its parts
    constinit int boundView = NoView;
    constinit uint32_t partCount;

    constinit Option entries[MaxEntries];
    constinit Table table;
    constinit uint32_t gameEntries;
    constexpr uint32_t NoNames[MaxSteps + 1] = {};

    constinit Screen screens[MaxScreens];
    constinit size_t nextScreen;
    constinit std::atomic<uint32_t> claimed, quiet;

    // text handed to the game's lookup, used before the next few lookups
    constexpr size_t MessageSlots = 8;
    constinit uint16_t messages[MessageSlots][CaptionSize];
    constinit std::atomic<uint32_t> nextMessage;

    size_t SettingCount() { return settings.Size(); }
    Setting& SettingAt(size_t i) { return *settings.Items()[i]; }
    size_t PageCount() { return pages.Size(); }
    PluginPage& PageAt(size_t g) { return *pages.Items()[g]; }

    // a copy in the store; null once it is full
    const char* KeepText(const char* text) {
        const size_t n = strlen(text) + 1;
        if (n == 1) return "";
        char* at = static_cast<char*>(Keep(n, 1));
        if (at) memcpy(at, text, n);
        return at;
    }

    const char* KeepOptions(const char* const* names, uint32_t count) {
        size_t n = 0;
        for (uint32_t k = 0; k < count; k++) n += strlen(names[k]) + 1;
        char* at = static_cast<char*>(Keep(n, 1));
        for (uint32_t k = 0, used = 0; at && k < count; k++) {
            const size_t len = strlen(names[k]) + 1;
            memcpy(at + used, names[k], len);
            used += uint32_t(len);
        }
        return at;
    }

    const char* OptionName(const Setting& s, uint32_t position) {
        const char* t = s.options;
        for (uint32_t k = 0; k < position; k++) t += strlen(t) + 1;
        return t;
    }

    int Find(const kc_plugin* p, const char* key) {
        const uint32_t n = settings.Size();
        Setting* const* all = settings.Items();
        for (uint32_t i = 0; i < n; i++)
            if (all[i]->owner == p && !strcmp(all[i]->key, key)) return int(i);
        return -1;
    }

    int FindPage(const kc_plugin* p) {
        for (size_t g = 0; g < PageCount(); g++) {
            const PluginPage& page = PageAt(g);
            if (p->file ? page.file && !strcmp(page.file, p->file) : page.owner == p) return int(g);
        }
        return -1;
    }

    int NewPage(const kc_plugin* owner, const char* file, const char* title) {
        PluginPage* page = Make<PluginPage>();
        if (!page) return -1;
        page->owner = owner;
        page->file = file;
        page->help = "";
        page->toggle = -1;
        snprintf(page->title, sizeof(page->title), "%s", title);
        return pages.Add(page) == KC_OK ? int(PageCount() - 1) : -1;
    }

    // a page's settings, its load toggle aside
    size_t CountOn(int page) {
        size_t n = 0;
        for (size_t i = 0; i < SettingCount(); i++) n += SettingAt(i).page == page && int(i) != PageAt(page).toggle;
        return n;
    }

    float Sanitize(const Setting& s, float v) {
        if (std::isnan(v)) return s.def;
        switch (s.kind) {
            case Toggle: return v >= 0.5f ? 1.0f : 0.0f;
            case Choice: {
                const float top = float(s.count - 1);
                return v < 0 ? 0.0f : v > top ? top : std::round(v);
            }
            case Slider:
                if (s.whole) v = std::round(v);
                return v < s.min ? s.min : v > s.max ? s.max : v;
            case Action: return 0.0f;
        }
        return s.def;
    }

    // a choice row's position as the setting's value
    float ValueAt(const Setting& s, uint32_t position) {
        if (s.kind == Slider) return position + 1 >= s.count ? s.max : s.min + float(position) * s.step;
        return s.kind == Choice ? float(position) : 0.0f;
    }

    uint32_t Position(size_t i) {
        const Setting& s = SettingAt(i);
        const float v = SettingAt(i).value.load(std::memory_order_relaxed);
        if (s.kind == Slider) {
            const float p = std::round((v - s.min) / s.step);
            return p <= 0 ? 0 : p >= float(s.count - 1) ? s.count - 1 : uint32_t(p);
        }
        return s.kind == Choice ? uint32_t(v) : 0;
    }

    // the stored value; a missing one keeps the default and is written, so the file lists every setting
    void Load(size_t i, Config& c) {
        const Setting& s = SettingAt(i);
        if (s.kind == Action) return;
        if (!FilesReady()) {
            SettingAt(i).pending = true;
            pendingAny = true;
            return;
        }
        SettingAt(i).pending = false;
        if (c.owner != s.owner || c.seen != ConfigWrites()) {
            c.Drop();
            c.owner = s.owner;
            c.seen = ConfigWrites();
            c.text = ReadConfig(s.owner, &c.failed);
            if (c.failed) kc_log("korokcore: %s's config.txt could not be read; its settings start at their defaults", s.owner->name);
        }
        float v;
        if (c.text && ConfigFloat(c.text, s.key, &v)) {
            SettingAt(i).value.store(Sanitize(s, v), std::memory_order_relaxed);
        } else if (!c.failed) {
            // a default is written only where the file has no value, never over one it couldn't read
            SettingAt(i).dirty.store(true);
            unsaved.store(true);
        }
    }

    void LoadPending() {
        if (!pendingAny || !FilesReady() || loading.test_and_set(std::memory_order_acquire)) return;
        pendingAny = false;
        Config c = {};
        for (size_t i = 0; i < SettingCount(); i++)
            if (SettingAt(i).pending) Load(i, c);
        c.Drop();
        loading.clear(std::memory_order_release);
    }

    void Stored(size_t i, char (&text)[OptionSize]) {
        const Setting& s = SettingAt(i);
        const float v = SettingAt(i).value.load(std::memory_order_relaxed);
        if (s.kind == Slider && !s.whole) snprintf(text, sizeof(text), "%g", v);
        else snprintf(text, sizeof(text), "%d", int(v));
    }

    void Write(kc_plugin* owner, const char* const* keys, const char* const* texts, size_t n) {
        if (!SetConfig(owner, keys, texts, n)) kc_log("korokcore: %s's settings were not saved", owner->name);
    }

    // every changed setting written, one write a plugin
    void Flush() {
        if (!unsaved.exchange(false)) return;
        for (size_t i = 0; i < SettingCount(); i++) {
            if (!SettingAt(i).dirty.load()) continue;
            kc_plugin* owner = SettingAt(i).owner;
            const char* keys[MaxConfigKeys];
            const char* texts[MaxConfigKeys];
            char buffers[MaxConfigKeys][OptionSize];
            size_t n = 0;
            for (size_t j = i; j < SettingCount(); j++) {
                if (SettingAt(j).owner != owner || !SettingAt(j).dirty.exchange(false)) continue;
                Stored(j, buffers[n]);
                keys[n] = SettingAt(j).key;
                texts[n] = buffers[n];
                if (++n < MaxConfigKeys) continue;
                Write(owner, keys, texts, n);
                n = 0;
            }
            if (n) Write(owner, keys, texts, n);
        }
    }

    // false when the value was already v
    bool Store(size_t i, float v) {
        v = Sanitize(SettingAt(i), v);
        if (SettingAt(i).value.exchange(v, std::memory_order_relaxed) == v) return false;
        SettingAt(i).dirty.store(true);
        unsaved.store(true);
        return true;
    }

    // a change made on the page: the plugin hears of it, and rows that depend on it may come or go
    void Set(size_t i, float v) {
        if (!Store(i, v)) return;
        const Setting& s = SettingAt(i);
        if (PageAt(s.page).conditional)
            for (Screen& screen : screens) screen.relayout = true;
        const uint32_t n = watchers.Size();
        const Watcher* w = watchers.Items();
        for (uint32_t k = 0; k < n; k++)
            if (w[k].owner == s.owner) w[k].fn(s.key, w[k].user);
    }

    // B and Y stay claimed only while an Options screen updates; changes are written once none does
    void OnFrame(void*) {
        LoadPending();
        if (quiet.fetch_add(1, std::memory_order_relaxed) < QuietFrames) return;
        if (claimed.exchange(0, std::memory_order_relaxed)) ClaimCoreButtons(0);
        Flush();
    }

    // a row for each page on the list, and toggles and other settings for the page with the most of each, a part's worth
    // at most; the list needs a toggle for each page. Past that, a choice row of parts goes first
    void Size() {
        sized = true;
        const uint32_t pageCount = uint32_t(PageCount());
        uint32_t t = 0, c = 0;
        for (uint32_t g = 0; g < pageCount; g++) {
            uint32_t pageToggles = 0, pageChoices = 0;
            for (size_t i = 0; i < SettingCount(); i++) {
                if (SettingAt(i).page != g || int(i) == PageAt(g).toggle) continue;
                if (SettingAt(i).kind == Toggle) pageToggles++;
                else pageChoices++;
            }
            t = std::max(t, pageToggles);
            c = std::max(c, pageChoices);
        }
        hasParts = pageCount > ListRows || t > PartToggles || c > PartChoices;
        pageSlots = std::min(pageCount, ListRows);
        toggleSlots = std::max(std::min(t, PartToggles), pageSlots);
        choiceSlots = std::min(c, PartChoices) + hasParts;
        for (Slot& slot : slots) slot = {-1, -1, false};
    }

    uint32_t SlotCount() { return pageSlots + toggleSlots + choiceSlots; }

    RowKind SlotKind(uint32_t k) { return k < pageSlots + toggleSlots ? RowToggle : RowChoice; }

    uint32_t ToggleSlot(uint32_t t) { return pageSlots + t; }

    // the choice of part, when there are parts, is the first choice row
    uint32_t PartSlot() { return pageSlots + toggleSlots; }

    uint32_t ChoiceSlot(uint32_t c) { return pageSlots + toggleSlots + hasParts + c; }

    // the game's entries, the button's, then one for each slot; ours always show and have no flag
    void Install() {
        void* ui = Global(game::UiMgr);
        Table* game = ui ? Field<Table*>(ui, UiOptions) : nullptr;
        if (!game || game == &table || !game->entries) return;
        if (!sized) Size();
        const uint32_t slotCount = SlotCount();
        if (game->count + 1 + slotCount > MaxEntries) return;
        memcpy(entries, game->entries, game->count * sizeof(Option));
        gameEntries = game->count;
        uint32_t n = gameEntries;
        entries[n++] = {ButtonId, RowToggle, 0, 0, 1, 0, NoNames, 0, 0};
        for (uint32_t k = 0; k < slotCount; k++) entries[n++] = {FirstId + k, SlotKind(k), 0, 0, 1, 0, NoNames, 0, 0};
        table = {n, entries};
        Field<Table*>(ui, UiOptions) = &table;
    }

    // the build makes a toggle row for each toggle entry and takes its part by name when one is there, else copies the
    // first. A copy of the amiibo button with the KorokCore button's name makes that row the size and look of it
    void AddButton(void* s, void* heap) {
        const auto count = At<int32_t (*)(const Table*)>(game::OptionsShownCount);
        const auto at = At<const Option* (*)(const Table*, int32_t)>(game::OptionsShownAt);
        uint32_t toggles = 0;
        for (int32_t i = 0, n = count(&table); i < n; i++) {
            const Option* o = at(&table, i);
            if (!o || o->id == ButtonId) break;
            toggles += o->kind == RowToggle;
        }
        // the first toggle row is the template itself
        if (!toggles) return;
        void* layout = Field<void*>(s, ScreenLayout);
        const auto find = At<void* (*)(void*, const char*)>(game::PartFind);
        void* tmpl = layout ? find(layout, AmiiboPart) : nullptr;
        char name[24];
        snprintf(name, sizeof(name), "Pa_ToggleBtn_%02u", toggles);
        if (!tmpl || find(layout, name)) return;
        void* part = At<void* (*)(size_t, void*, int32_t)>(game::HeapNew)(PartSize, heap, 8);
        if (!part) return;
        At<void (*)(void*, void*, const char*, void*)>(game::PartClone)(part, tmpl, name, nullptr);
        Virtual<void (*)(void*, void*, void*, void*)>(s, ScreenAddPart)(s, heap, tmpl, part);
        void* parent = Field<void*>(Field<void*>(tmpl, PartPane), PaneParent);
        At<void (*)(void*, void*)>(game::PaneAppend)(parent, Field<void*>(part, PartPane));
    }

    Screen* FindScreen(void* s) {
        for (Screen& v : screens)
            if (v.screen && v.screen == s) return &v;
        return nullptr;
    }

    Screen* FreeScreen() {
        for (Screen& v : screens)
            if (!v.screen) return &v;
        return &screens[nextScreen++ % MaxScreens];
    }

    void Forget(Screen& v) {
        if (v.logo != LogoNone) At<void (*)(void*)>(game::ResourceUnload)(v.handle);
        v = {};
    }

    void* RowAt(void* s, ListItem item) {
        if (item.kind == RowAmiibo) return Field<void*>(s, ScreenAmiibo);
        const uintptr_t field = item.kind == RowToggle ? ScreenToggles : item.kind == RowChoice ? ScreenChoices : ScreenSeparators;
        const Array<void*>& rows = Field<Array<void*>>(s, field);
        return rows.items && item.index < rows.count ? rows.items[item.index] : nullptr;
    }

    void* PaneOf(void* row, RowKind kind) {
        void* part = kind == RowSeparator ? row : row ? Field<void*>(row, RowPart) : nullptr;
        return part ? Field<void*>(part, PartPane) : nullptr;
    }

    void* ButtonOf(void* row, RowKind kind) {
        if (!row) return nullptr;
        switch (kind) {
            case RowToggle: return At<void* (*)(void*)>(game::ToggleButton)(row);
            case RowChoice: return At<void* (*)(void*)>(game::ChoiceButton)(row);
            case RowAmiibo: return At<void* (*)(void*)>(game::AmiiboButton)(row);
            case RowSeparator: break;
        }
        return nullptr;
    }

    // the row behind button, or -1
    int RowOf(const Screen& v, void* button) {
        if (!button) return -1;
        for (uint32_t i = 0; i < v.count; i++)
            if (v.rows[i].item.kind != RowSeparator && ButtonOf(v.rows[i].object, v.rows[i].item.kind) == button) return int(i);
        return -1;
    }

    Screen* ScreenOf(void* row) {
        for (Screen& v : screens)
            for (uint32_t i = 0; v.screen && i < v.count; i++)
                if (v.rows[i].object == row) return &v;
        return nullptr;
    }

    // the slot behind one of our option ids
    Slot* SlotOf(uint32_t id) { return id >= FirstId && id - FirstId < SlotCount() ? &slots[id - FirstId] : nullptr; }

    // the pages' rows are the first slots
    bool PageSlot(uint32_t id) { return SlotOf(id) && id - FirstId < pageSlots; }

    bool LoadToggle(const Slot& slot) { return slot.setting >= 0 && slot.page >= 0 && slot.setting == PageAt(slot.page).toggle; }

    Row& SlotRow(Screen& v, uint32_t slot) { return v.rows[v.count - SlotCount() + slot]; }

    void* Picture(void* row) {
        void* part = row ? Field<void*>(row, RowPart) : nullptr;
        return part ? kc_pane_find(part, AmiiboPicture) : nullptr;
    }

    void* TexMaps(void* pane) {
        void* material = pane ? Virtual<void* (*)(void*, uint32_t)>(pane, PaneMaterial)(pane, 0) : nullptr;
        return material ? Field<void*>(material, MaterialTexMaps) : nullptr;
    }

    // asked for on the screen's first update and put on the button once ready, as the game does with its icons
    void Logo(Screen& v) {
        if (v.logo == LogoShown || v.logo == LogoMissing) return;
        void* h = v.handle;
        if (v.logo == LogoNone) {
            if (!logoServed) {
                v.logo = LogoMissing;
                return;
            }
            const LoadArgs args = {
                .vtable = At<const void*>(game::LoadArgsVtable),
                .head = {1, 1, 1},
                .label = ButtonText,
                .options = {0, 1, 1, 1, 0, 1, 1, 1, 1},
                .owner = Field<void*>(Global(game::UiMgr), UiTextureOwner),
                .name = static_cast<const char*>(Global(game::EmptyString)),
            };
            const char* name = LogoFile;
            At<bool (*)(void*, const char**, const void*, uint32_t*)>(game::ResourceLoad)(h, &name, &args, nullptr);
            v.logo = LogoLoading;
            return;
        }
        if (At<bool (*)(void*)>(game::ResourceFailed)(h)) {
            At<void (*)(void*)>(game::ResourceUnload)(h);
            v.logo = LogoMissing;
            kc_log("korokcore: the logo did not load");
            return;
        }
        if (!At<bool (*)(void*)>(game::ResourceLoaded)(h) || !At<bool (*)(void*, void*)>(game::ResourceReady)(h, nullptr)) return;
        void* resource = At<void* (*)(void*)>(game::ResourceOf)(h);
        if (!resource) return;
        resource = game::build == game::Build::V143 ? Typed(resource, game::TextureKey) : At<void* (*)(void*)>(game::AsTexture)(resource);
        if (!resource) {
            v.logo = LogoMissing;
            kc_log("korokcore: the logo is not a texture");
            return;
        }
        // the button's picture is a copy of the amiibo one and must not share its texture slots
        void* picture = Picture(v.button);
        void* maps = TexMaps(picture);
        if (!maps || maps == TexMaps(Picture(Field<void*>(v.screen, ScreenAmiibo)))) {
            v.logo = LogoMissing;
            kc_log("korokcore: no picture of its own for the logo");
            return;
        }
        Field<void*>(maps, TexMapTexture) = At<void* (*)(void*)>(game::TextureInfoOf)(resource);
        kc_pane_show(picture, true);
        v.logo = LogoShown;
    }

    void Place(void* pane, float y, bool visible) {
        Field<float>(pane, PaneY) = y;
        uint8_t& f = Field<uint8_t>(pane, PaneFlags);
        f = uint8_t((visible ? f | PaneVisible : f & ~PaneVisible) | PaneMoved);
    }

    // what the build left before the layout runs: the button's row moves under the amiibo button, the slots' rows hide
    void Capture(void* s) {
        Array<ListItem>& list = Field<Array<ListItem>>(s, ScreenList);
        const uint32_t slotCount = SlotCount();
        if (!list.items || list.count > MaxRows || list.count < slotCount + 1) return;
        const uint32_t ours = list.count - slotCount, at = ours - 1;
        if (list.items[at].kind != RowToggle) return;
        for (uint32_t k = 0; k < slotCount; k++)
            if (list.items[ours + k].kind != SlotKind(k)) return;
        uint32_t under = 0;
        while (under < at && list.items[under].kind != RowAmiibo) under++;
        under = under < at ? under + 1 : 0;
        Screen* v = FindScreen(s);
        if (!v) v = FreeScreen();
        Forget(*v);
        v->screen = s;
        v->count = list.count;
        v->view = GameView;
        v->open = NoView;
        v->top = -1;
        void* layout = Field<void*>(s, ScreenLayout);
        void* first = At<void* (*)(void*, const char*)>(game::PartFind)(layout, ToggleTemplate);
        void* bar = kc_pane_find(first, BarPane);
        void* label = kc_pane_find(first, LabelPane);
        void* width = kc_pane_find(first, WidthPane);
        void* space = kc_pane_find(layout, SpacePane);
        if (bar && label && width && space) {
            v->bar = Field<float>(bar, PaneHeight);
            v->label = Field<float>(label, PaneY);
            v->drop = (Field<float>(width, PaneHeight) + Field<float>(space, PaneHeight)) / 2;
        }
        for (uint32_t i = 0, from = 0; i < list.count; i++) {
            const uint32_t k = i == under ? at : i >= ours ? i : from++;
            Row& r = v->rows[i];
            r.item = list.items[k];
            r.slot = k >= ours ? int(k - ours) : -1;
            r.object = RowAt(s, r.item);
            if (k == at) v->button = r.object;
            r.pane = PaneOf(r.object, r.item.kind);
            r.rest = r.pane ? Field<float>(r.pane, PaneY) : 0.0f;
            r.shown = r.pane && (Field<uint8_t>(r.pane, PaneFlags) & PaneVisible);
            r.on = r.slot < 0;
        }
        // the toggle texts the pages' rows reuse hold a word, and have no ID of their own; before anything draws them
        // they get room for more, which starts out unset
        for (uint32_t k = 0; k < pageSlots; k++) {
            void* row = SlotRow(*v, k).object;
            void* part = row ? Field<void*>(row, RowPart) : nullptr;
            for (const char* name : {OnPane, OffPane}) {
                void* text = kc_pane_find(part, name);
                if (!text) continue;
                Field<const char*>(text, TextId) = OwnNameId;
                if (Field<uint16_t>(text, TextRoom) < LabelSize)
                    Virtual<void (*)(void*, void*, uint16_t)>(text, TextAllocate)(text, nullptr, uint16_t(LabelSize - 1));
                kc_pane_text(part, name, nullptr, 0);
            }
        }
        uint32_t n = 0;
        for (uint32_t i = 0; i < v->count; i++) {
            const Row& r = v->rows[i];
            if (r.on) list.items[n++] = r.item;
            else if (r.pane) Place(r.pane, r.rest + Away, false);
        }
        list.count = n;
    }

    // UTF-8 into UTF-16, a broken sequence as U+FFFD; the length in units
    uint32_t Widen(const char* text, uint16_t* out, size_t cap) {
        constexpr uint32_t Replacement = 0xfffd;
        const auto* s = reinterpret_cast<const uint8_t*>(text);
        uint32_t n = 0;
        while (*s && n + 1 < cap) {
            uint32_t c = *s++;
            const int extra = c >= 0xf8 ? 0 : c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
            if (extra) {
                c &= 0x3fu >> extra;
                int k = 0;
                for (; k < extra && (*s & 0xc0) == 0x80; k++) c = c << 6 | (*s++ & 0x3f);
                if (k < extra || c > 0x10ffff) c = Replacement;
            } else if (c >= 0x80) {
                c = Replacement;
            }
            if (c < 0x10000) {
                out[n++] = uint16_t(c);
                continue;
            }
            if (n + 2 >= cap) break;
            c -= 0x10000;
            out[n++] = uint16_t(0xd800 | c >> 10);
            out[n++] = uint16_t(0xdc00 | (c & 0x3ff));
        }
        out[n] = 0;
        return n;
    }

    // text into lines of at most CaptionColumns characters, broken at spaces; breaks already in text stay
    void Wrap(const char* text, char* out, size_t size) {
        auto first = [](char c) { return (uint8_t(c) & 0xc0) != 0x80; };
        size_t n = 0, line = 0, space = SIZE_MAX;
        for (; *text && n + 1 < size; text++) {
            const char c = *text;
            out[n] = c;
            if (c == '\n') {
                line = 0;
                space = SIZE_MAX;
            } else if (c == ' ') {
                space = n;
            }
            // a character counts at its first byte
            if (c != '\n' && first(c) && ++line > CaptionColumns && space != SIZE_MAX) {
                out[space] = '\n';
                line = 0;
                for (size_t k = space + 1; k <= n; k++) line += first(out[k]);
                space = SIZE_MAX;
            }
            n++;
        }
        out[n] = 0;
    }

    void Title(void* s, const char* text) {
        uint16_t wide[LabelSize];
        const int32_t n = text ? int32_t(Widen(text, wide, LabelSize)) : kc_text(OptionsFile, TitlePane, wide, LabelSize);
        if (n >= 0) kc_pane_text(Field<void*>(s, ScreenLayout), TitlePane, wide, uint32_t(n));
    }

    // claimed while a view of ours takes input, and after that until the button is let go, so the game sees no half press
    void Claim(const Screen& v, bool input, uint32_t held) {
        const uint32_t ours = BackButton | ResetButton;
        const uint32_t mask = ((input && v.view != GameView) ? ours : 0) | (claimed.load(std::memory_order_relaxed) & held & ours);
        quiet.store(0, std::memory_order_relaxed);
        if (claimed.exchange(mask, std::memory_order_relaxed) != mask) ClaimCoreButtons(mask);
    }

    uint32_t IdOf(void* row, RowKind kind) {
        if (!row) return 0;
        return kind == RowToggle ? Field<uint32_t>(row, ToggleId) : kind == RowChoice ? Field<uint32_t>(row, ChoiceId) : 0;
    }

    // the part slot first when the view has more than one part
    uint32_t WithParts(uint32_t parts, uint32_t (&order)[MaxSlots], uint32_t n) {
        partCount = parts;
        if (parts < 2) return n;
        for (uint32_t k = n; k > 0; k--) order[k] = order[k - 1];
        slots[PartSlot()] = {-1, -1, true};
        order[0] = PartSlot();
        return n + 1;
    }

    // the slots one part of a view uses, top to bottom; a setting whose shown callback says no takes none. A page's
    // part ends where its toggles or other settings fill their rows
    uint32_t Bind(int view, uint32_t& part, uint32_t (&order)[MaxSlots]) {
        for (Slot& s : slots) s = {-1, -1, false};
        boundView = view;
        partCount = 1;
        uint32_t n = 0;
        if (view == ListView) {
            const uint32_t pageCount = uint32_t(PageCount());
            const uint32_t parts = std::max(1u, (pageCount + ListRows - 1) / ListRows);
            part = std::min(part, parts - 1);
            for (uint32_t k = 0, g = part * ListRows; k < pageSlots && g < pageCount; k++, g++) {
                slots[k].page = int(g);
                order[n++] = k;
                if (PageAt(g).toggle < 0) continue;
                slots[ToggleSlot(k)] = {PageAt(g).toggle, int(g), false};
                order[n++] = ToggleSlot(k);
            }
            return WithParts(parts, order, n);
        }
        if (view < 0) return 0;
        const uint32_t choices = choiceSlots - hasParts;
        uint32_t t = 0, c = 0, at = 0;
        const PluginPage& page = PageAt(view);
        for (size_t i = 0; i < SettingCount(); i++) {
            const Setting& s = SettingAt(i);
            if (s.page != view || int(i) == page.toggle || (s.shown && !s.shown(s.shownUser))) continue;
            const bool toggle = s.kind == Toggle;
            if ((toggle && t == toggleSlots) || (!toggle && c == choices)) {
                // the part row is a choice, which holds MaxOptions
                if (at + 1 == MaxOptions) break;
                at++;
                t = c = 0;
            }
            const uint32_t slot = toggle ? ToggleSlot(t++) : ChoiceSlot(c++);
            if (at != part) continue;
            slots[slot] = {int(i), view, false};
            order[n++] = slot;
        }
        // past the last part, as after rows were hidden: the last part
        if (part > at) {
            part = at;
            return Bind(view, part, order);
        }
        return WithParts(at + 1, order, n);
    }

    // the view's rows read what they now show, every other row moves off, and the game lays the view out
    void Show(Screen& v, int view) {
        uint32_t order[MaxSlots];
        const uint32_t n = Bind(view, v.part, order);
        for (uint32_t k = 0; k < n; k++) {
            const uint32_t slot = order[k];
            const Slot& bound = slots[slot];
            Option& o = entries[gameEntries + 1 + slot];
            o.count = bound.setting >= 0 ? SettingAt(bound.setting).count : bound.parts ? partCount : 1;
            void* row = SlotRow(v, slot).object;
            if (!row) continue;
            if (SlotKind(slot) == RowToggle) At<void (*)(void*, const Option*)>(game::ToggleInit)(row, &o);
            else At<void (*)(void*, const Option*)>(game::ChoiceInit)(row, &o);
        }
        Array<ListItem>& list = Field<Array<ListItem>>(v.screen, ScreenList);
        uint32_t m = 0;
        for (uint32_t i = 0; i < v.count; i++) {
            Row& r = v.rows[i];
            r.on = view == GameView && r.slot < 0;
            if (r.on) list.items[m++] = r.item;
        }
        for (uint32_t k = 0; k < n; k++) {
            Row& r = SlotRow(v, order[k]);
            r.on = true;
            list.items[m++] = r.item;
        }
        for (uint32_t i = 0; i < v.count; i++) {
            const Row& r = v.rows[i];
            if (r.pane) Place(r.pane, r.rest + (r.on ? 0.0f : Away), r.on && r.shown);
        }
        list.count = m;
        At<void (*)(void*)>(game::OptionsLayout)(v.screen);
        v.view = view;
        v.top = n ? int(order[0]) : -1;
        v.stray = false;
        v.relayout = false;
        v.seen = changes.load(std::memory_order_relaxed);
        Title(v.screen, view == GameView ? nullptr : view == ListView ? ListTitle : PageAt(view).title);
    }

    // what the game's own call does, with the row found by its button, as the list no longer follows the table
    void (*FocusNext)(void*, void*);
    void Focus(void* s, void* button) {
        Screen* v = FindScreen(s);
        if (!v) return FocusNext(s, button);
        const int i = RowOf(*v, button);
        if (i >= 0 && !v->rows[i].on) {
            v->stray = true;
            return;
        }
        Field<int32_t>(s, ScreenDecided) = -1;
        const uint32_t id = i >= 0 ? IdOf(v->rows[i].object, v->rows[i].item.kind) : 0;
        At<void (*)(void*, uint32_t)>(game::OptionsCaption)(s, id);
        Field<void*>(s, ScreenFocused) = button;
    }

    void Select(Screen& v, void* button) {
        if (!button) return;
        Field<void*>(v.screen, ScreenFocused) = button;
        At<bool (*)(void*, void*)>(game::FocusButton)(v.screen, button);
        Focus(v.screen, button);
    }

    // the cursor to the row of setting, or of page on the list, else to the view's first row
    void Pick(Screen& v, int setting, int page) {
        int pick = v.top;
        for (uint32_t k = 0; k < SlotCount(); k++) {
            const Slot& s = slots[k];
            if ((setting >= 0 && s.setting == setting) || (page >= 0 && s.setting < 0 && s.page == page)) pick = int(k);
        }
        if (pick < 0) return;
        const Row& r = SlotRow(v, uint32_t(pick));
        Select(v, ButtonOf(r.object, r.item.kind));
    }

    // back on the list, the cursor goes to the page it came from
    void Open(Screen& v, int view) {
        const int from = v.view;
        v.part = view == ListView && from >= 0 ? uint32_t(from) / ListRows : 0;
        Show(v, view);
        Pick(v, -1, view == ListView ? from : -1);
    }

    // a page goes back to the list and writes what changed on it; the list goes back to the game's options
    void Back(Screen& v) {
        if (v.view >= 0) {
            Flush();
            return Open(v, ListView);
        }
        Show(v, GameView);
        Select(v, ButtonOf(v.button, RowToggle));
    }

    // the view again, the cursor kept: rows may have come or gone, or values been set from code
    void Refresh(Screen& v) {
        const int i = RowOf(v, Field<void*>(v.screen, ScreenFocused));
        const int slot = i >= 0 ? v.rows[i].slot : -1;
        const Slot was = slot >= 0 ? slots[slot] : Slot{-1, -1};
        Show(v, v.view);
        Pick(v, was.setting, was.setting < 0 ? was.page : -1);
    }

    // Y: the page's settings back to their defaults; the load toggle, which is on the list, stays
    void Reset(Screen& v) {
        const PluginPage& page = PageAt(v.view);
        for (size_t i = 0; i < SettingCount(); i++)
            if (SettingAt(i).page == v.view && int(i) != page.toggle && SettingAt(i).kind != Action) Set(i, SettingAt(i).def);
        Refresh(v);
    }

    // left and right on our toggles (the game reads its own flag for those), and the action rows' text
    void Rows(Screen& v, uint32_t bits) {
        void* focused = Field<void*>(v.screen, ScreenFocused);
        const int i = (bits & (InputLeft | InputRight)) ? RowOf(v, focused) : -1;
        const int setting = i >= 0 && v.rows[i].slot >= 0 ? slots[v.rows[i].slot].setting : -1;
        if (setting >= 0 && SettingAt(setting).kind == Toggle) {
            const bool on = Field<uint8_t>(focused, ButtonOn);
            if (((bits & InputRight) && on) || ((bits & InputLeft) && !on)) Virtual<void (*)(void*)>(focused, ButtonPress)(focused);
        }
        if (++v.updates % RefreshUpdates) return;
        for (uint32_t k = 0; k < SlotCount(); k++) {
            const int a = slots[k].setting;
            if (a >= 0 && SettingAt(a).kind == Action)
                if (void* row = SlotRow(v, k).object) At<void (*)(void*)>(game::ChoiceText)(row);
        }
    }

    void (*BuildNext)(void*, void*);
    void Build(void* s, void* heap) {
        Install();
        void* ui = Global(game::UiMgr);
        const bool ours = ui && Field<Table*>(ui, UiOptions) == &table;
        if (ours) AddButton(s, heap);
        BuildNext(s, heap);
        if (ours) Capture(s);
    }

    // on open: back to the game's options
    void (*SetupNext)(void*);
    void Setup(void* s) {
        LoadPending();
        Screen* v = FindScreen(s);
        if (v && v->view != GameView) Show(*v, GameView);
        SetupNext(s);
        if (v) {
            v->stray = false;
            v->open = NoView;
        }
    }

    void (*UpdateNext)(void*);
    void Update(void* s) {
        Screen* v = FindScreen(s);
        if (!v) return UpdateNext(s);
        // the cursor goes back before the game's update scrolls to it
        if (v->stray) {
            v->stray = false;
            if (void* button = Field<void*>(s, ScreenFocused)) At<bool (*)(void*, void*)>(game::FocusButton)(s, button);
        }
        void* input = Virtual<void* (*)(void*)>(s, ScreenInput)(s);
        // presses from one update to the next: the pad can read more than once between two
        kc_pad pad = {};
        if (!kc_read_pad(&pad)) pad = {};
        const uint32_t pressed = pad.held & ~v->held;
        v->held = pad.held;
        if (v->open != NoView) {
            const int view = v->open;
            v->open = NoView;
            Open(*v, view);
        } else if (input && v->view != GameView) {
            if (pressed & BackButton) {
                Back(*v);
            } else if ((pressed & ResetButton) && v->view >= 0) {
                Reset(*v);
            } else {
                if (v->relayout || v->seen != changes.load(std::memory_order_relaxed)) Refresh(*v);
                Rows(*v, Field<uint32_t>(input, InputBits));
            }
        }
        Claim(*v, input, pad.held);
        Logo(*v);
        UpdateNext(s);
    }

    void (*DestroyNext)(void*);
    void Destroy(void* s) {
        Flush();
        if (Screen* v = FindScreen(s)) Forget(*v);
        DestroyNext(s);
    }

    void SetText(void* part, const char* pane, const char* text) {
        uint16_t wide[LabelSize];
        const uint32_t n = Widen(text, wide, LabelSize);
        kc_pane_text(part, pane, wide, n);
    }

    // a running page with settings to show
    bool Openable(int g) { return g >= 0 && PageAt(g).state == PluginState::Running && CountOn(g); }

    const char* BoxText(int g) {
        switch (PageAt(g).state) {
            case PluginState::Running: return CountOn(g) ? OpenText : EmptyText;
            case PluginState::Off: return NotRunningText;
            case PluginState::Failed: return FailedText;
        }
        return "";
    }

    // the KorokCore button: our logo where the amiibo button has its picture, and the look that button has while amiibo
    // is on
    void CoreButton(void* row) {
        Field<uint32_t>(row, ToggleId) = ButtonId;
        Field<uint32_t>(row, ToggleFlag) = 0;
        SetText(Field<void*>(row, RowPart), ButtonPane, ButtonText);
        bool logo = false;
        for (const Screen& v : screens)
            if (v.screen && v.button == row) logo = v.logo == LogoShown;
        kc_pane_show(Picture(row), logo);
        if (void* button = At<void* (*)(void*)>(game::ToggleButton)(row)) At<void (*)(void*, bool)>(game::ToggleShow)(button, false);
    }

    // a page's row on the list: its title in a bar that reaches down beside the load toggle, and one box where a
    // toggle has two halves. The box takes the left half's fill, shown while the page can open, and each look's text
    // goes in the middle
    void PageRow(void* row, void* button, const Slot& slot) {
        const Screen* v = ScreenOf(row);
        if (!v || slot.page < 0) return;
        void* part = Field<void*>(row, RowPart);
        const float drop = PageAt(slot.page).toggle >= 0 ? v->drop : 0.0f;
        if (void* bar = kc_pane_find(part, BarPane)) {
            Field<float>(bar, PaneHeight) = v->bar + 2 * drop;
            Place(bar, -drop, true);
        }
        if (void* label = kc_pane_find(part, LabelPane)) Place(label, v->label - drop, true);
        void* fill = kc_pane_find(part, FillPane);
        void* other = kc_pane_find(part, OtherFillPane);
        if (!fill || !other) return;
        // the left fill's origin is its left edge, the right's its right edge
        const float width = Field<float>(other, PaneX) - Field<float>(fill, PaneX);
        Field<float>(fill, PaneWidth) = width;
        kc_pane_show(other, false);
        const bool open = Openable(slot.page);
        const char* const names[] = {OnPane, OffPane};
        const char* const texts[] = {open ? OpenText : "", open ? "" : BoxText(slot.page)};
        for (size_t k = 0; k < 2; k++) {
            void* text = kc_pane_find(part, names[k]);
            if (!text) continue;
            Field<float>(text, PaneWidth) = width;
            kc_pane_move(text, 0.0f, Field<float>(text, PaneY));
            SetText(part, names[k], texts[k]);
        }
        if (button) At<void (*)(void*, bool)>(game::ToggleShow)(button, open);
    }

    void (*ToggleInitNext)(void*, const Option*);
    void ToggleInit(void* row, const Option* o) {
        if (o->id == ButtonId) return CoreButton(row);
        ToggleInitNext(row, o);
        const Slot* slot = SlotOf(o->id);
        if (!slot) return;
        void* button = At<void* (*)(void*)>(game::ToggleButton)(row);
        if (PageSlot(o->id)) return PageRow(row, button, *slot);
        // on the list the page's row above draws the bar
        kc_pane_show(kc_pane_find(Field<void*>(row, RowPart), BarPane), !LoadToggle(*slot));
        if (slot->setting >= 0 && button)
            At<void (*)(void*, bool)>(game::ToggleShow)(button, SettingAt(slot->setting).value.load(std::memory_order_relaxed) >= 0.5f);
    }

    void (*ToggleDecideNext)(void*, void*);
    void ToggleDecide(void* row, void* button) {
        const uint32_t id = Field<uint32_t>(row, ToggleId);
        const Slot* slot = SlotOf(id);
        if (!slot && id != ButtonId) return ToggleDecideNext(row, button);
        if (!button || At<void* (*)(void*)>(game::ToggleButton)(row) != button) return;
        if (slot && slot->setting >= 0) return Set(size_t(slot->setting), Field<uint8_t>(button, ButtonOn) ? 1.0f : 0.0f);
        // the KorokCore button or a page's row: the press flipped its look; a view opens on the next update, outside
        // the game's decide
        const bool open = !slot || Openable(slot->page);
        At<void (*)(void*, bool)>(game::ToggleShow)(button, slot && open);
        if (!open) return;
        if (Screen* v = ScreenOf(row)) v->open = slot ? slot->page : ListView;
    }

    // the game keeps the index the row holds when its flag read misses; on its last option it shows the left arrow even
    // when there is only one
    void (*ChoiceInitNext)(void*, const Option*);
    void ChoiceInit(void* row, const Option* o) {
        const Slot* slot = SlotOf(o->id);
        const Screen* v = slot && slot->parts ? ScreenOf(row) : nullptr;
        if (slot) Field<uint32_t>(row, ChoiceIndex) = slot->setting >= 0 ? Position(size_t(slot->setting)) : v ? v->part : 0;
        ChoiceInitNext(row, o);
        if (slot && o->count <= 1) At<void (*)(void*, bool)>(game::ChoiceArrow)(Field<void*>(row, ChoiceLeft), true);
    }

    // a choice row's index, after the game moved it; another part shows on the next update
    void Moved(void* row) {
        const Slot* slot = SlotOf(Field<uint32_t>(row, ChoiceId));
        if (slot && slot->parts) {
            if (Screen* v = ScreenOf(row)) {
                v->part = Field<uint32_t>(row, ChoiceIndex);
                v->relayout = true;
            }
            return;
        }
        const int i = slot ? slot->setting : -1;
        if (i >= 0 && SettingAt(i).kind != Action) Set(size_t(i), ValueAt(SettingAt(i), Field<uint32_t>(row, ChoiceIndex)));
    }

    void (*ChoiceStepNext)(void*, bool);
    void ChoiceStep(void* row, bool back) {
        ChoiceStepNext(row, back);
        Moved(row);
    }

    // A on an action runs it
    void (*ChoiceDecideNext)(void*, void*);
    void ChoiceDecide(void* row, void* button) {
        ChoiceDecideNext(row, button);
        const Slot* slot = SlotOf(Field<uint32_t>(row, ChoiceId));
        const int i = slot ? slot->setting : -1;
        if (i < 0) return;
        if (SettingAt(i).kind != Action) return Moved(row);
        if (!button || At<void* (*)(void*)>(game::ChoiceButton)(row) != button) return;
        SettingAt(i).fn(SettingAt(i).user);
        At<void (*)(void*)>(game::ChoiceText)(row);
    }

    const char* PositionText(const Slot& slot, uint32_t position, char* buffer, size_t size) {
        if (slot.parts) {
            const uint32_t pageCount = uint32_t(PageCount());
            if (boundView != ListView) snprintf(buffer, size, "%u of %u", position + 1, partCount);
            else snprintf(buffer, size, "%u to %u of %u", position * ListRows + 1, std::min((position + 1) * ListRows, pageCount), pageCount);
            return buffer;
        }
        if (slot.setting < 0) return "";
        const Setting& s = SettingAt(slot.setting);
        if (position >= s.count) return "";
        switch (s.kind) {
            case Choice: return OptionName(s, position);
            case Slider: {
                const float v = ValueAt(s, position);
                if (s.format) {
                    buffer[0] = 0;
                    s.format(v, buffer, uint32_t(size), s.formatUser);
                    buffer[size - 1] = 0;
                } else if (s.whole) {
                    snprintf(buffer, size, "%d", int(v));
                } else {
                    snprintf(buffer, size, "%g", v);
                }
                return buffer;
            }
            case Action: {
                const char* t = s.text ? s.text(s.user) : nullptr;
                return t && *t ? t : NoActionText;
            }
            case Toggle: break;
        }
        return "";
    }

    // a page's row shows its title; the load toggle beside it has none
    const char* LabelOf(const Slot& slot) {
        if (slot.parts) return boundView == ListView ? ListParts : PageParts;
        if (slot.setting < 0) return slot.page >= 0 ? PageAt(slot.page).title : "";
        return LoadToggle(slot) ? "" : SettingAt(slot.setting).label;
    }

    // a setting's help or its label; the load toggle's says how the NRO's start went, a page's row what it opens
    const char* CaptionOf(const Slot& slot, char* buffer, size_t size) {
        char line[CaptionSize];
        const char* text = "";
        if (slot.parts) {
            text = boundView == ListView ? ListPartsHelp : PagePartsHelp;
        } else if (slot.setting >= 0) {
            const Setting& s = SettingAt(slot.setting);
            text = LoadToggle(slot) ? PageAt(s.page).help : *s.help ? s.help : s.label;
        } else if (slot.page >= 0) {
            const PluginPage& page = PageAt(slot.page);
            const char* name = page.file ? page.file : page.title;
            if (page.state == PluginState::Failed)
                snprintf(line, sizeof(line), "%s did not start, so it has no settings to show.", name);
            else if (page.state == PluginState::Off)
                snprintf(line, sizeof(line), "%s is not running, so it has no settings to show.", name);
            else if (!CountOn(slot.page))
                snprintf(line, sizeof(line), "%s has no settings.", name);
            else if (!page.file)
                snprintf(line, sizeof(line), "Settings for %s, which runs from outside the plugins folder.", name);
            else
                snprintf(line, sizeof(line), "Settings for %s.", name);
            text = line;
        }
        Wrap(text, buffer, size);
        return buffer;
    }

    // our messages: "10NN" a row's label, "00NN" its caption, "10NN_MM" the text of its position MM
    const char* Message(const char* label, char* buffer, size_t size) {
        auto digit = [](char c) { return c >= '0' && c <= '9'; };
        for (size_t k = 0; k < 4; k++)
            if (!digit(label[k])) return nullptr;
        const uint32_t id = uint32_t((label[2] - '0') * 10 + label[3] - '0');
        const bool caption = label[0] == '0' && label[1] == '0', row = label[0] == '1' && label[1] == '0';
        if (id == ButtonId && !label[4]) return caption ? ButtonHelp : row ? ButtonText : nullptr;
        const Slot* slot = SlotOf(id);
        if (!slot) return nullptr;
        if (!label[4]) return caption ? CaptionOf(*slot, buffer, size) : row ? LabelOf(*slot) : nullptr;
        if (!row || label[4] != '_' || !digit(label[5])) return nullptr;
        uint32_t position = 0;
        for (const char* c = label + 5; *c; c++) {
            if (!digit(*c) || position > MaxSteps) return nullptr;
            position = position * 10 + uint32_t(*c - '0');
        }
        return PositionText(*slot, position, buffer, size);
    }

    uint32_t (*LookupNext)(void*, Text*, const char**, const char**);
    uint32_t Lookup(void* mgr, Text* result, const char** file, const char** label) {
        if (PageCount() && result && file && label && *file && *label && !strcmp(*file, OptionsFile)) {
            char buffer[CaptionSize];
            if (const char* text = Message(*label, buffer, sizeof(buffer))) {
                uint16_t* out = messages[nextMessage.fetch_add(1, std::memory_order_relaxed) % MessageSlots];
                result->length = Widen(text, out, CaptionSize);
                result->data = out;
                result->aux = ~uint64_t(0);
                return 0;
            }
        }
        return LookupNext(mgr, result, file, label);
    }

    // the first setting arms the Options screen's hooks; KC's frame work rides on that plugin's frame callback
    int Arm(kc_plugin* p) {
        if (armed) return armResult;
        armed = true;
        const struct {
            uintptr_t offset;
            void* fn;
            void** next;
        } hooks[] = {
            {game::TextLookup, Fn(Lookup), Next(&LookupNext)},
            {game::ToggleInit, Fn(ToggleInit), Next(&ToggleInitNext)},
            {game::ToggleDecide, Fn(ToggleDecide), Next(&ToggleDecideNext)},
            {game::ChoiceInit, Fn(ChoiceInit), Next(&ChoiceInitNext)},
            {game::ChoiceStep, Fn(ChoiceStep), Next(&ChoiceStepNext)},
            {game::ChoiceDecide, Fn(ChoiceDecide), Next(&ChoiceDecideNext)},
            {game::OptionsFocus, Fn(Focus), Next(&FocusNext)},
            {game::OptionsUpdate, Fn(Update), Next(&UpdateNext)},
            {game::OptionsSetup, Fn(Setup), Next(&SetupNext)},
            {game::OptionsDestroy, Fn(Destroy), Next(&DestroyNext)},
            // last: our rows exist only once every hook above is in
            {game::OptionsBuild, Fn(Build), Next(&BuildNext)},
        };
        int r = kc_on_frame(p, 0, OnFrame, nullptr);
        for (const auto& h : hooks)
            if (r == KC_OK) r = AddFunc(&core, h.offset, CoreOrder, h.fn, h.next);
        if (r != KC_OK) kc_log("korokcore: no settings page (%d)", r);
        else {
            const int e = kc_serve_bytes(const_cast<kc_plugin*>(&core), LogoFile, logo_bntx, uint32_t(logo_bntx_end - logo_bntx));
            logoServed = e == KC_OK;
            if (!logoServed) kc_log("korokcore: no logo (%d)", e);
        }
        armResult = r;
        return r;
    }

    // page is the plugin's own unless given
    int Register(kc_plugin* p, int page, const char* key, const char* label, const Spec& spec, const char* const* options) {
        if (!p || !key || !label || !*key || strlen(key) >= KeySize || strlen(label) >= LabelSize) return KC_EARGS;
        if (Closed()) return KC_ECLOSED;
        if (Find(p, key) >= 0) return KC_ECONFLICT;
        const int r = Arm(p);
        if (r != KC_OK) return r;
        if (page < 0) page = FindPage(p);
        if (page < 0) page = NewPage(p->file ? nullptr : p, p->file, p->name);
        Setting* s = page >= 0 ? Make<Setting>() : nullptr;
        if (!s) return KC_EFULL;
        static_cast<Spec&>(*s) = spec;
        s->owner = p;
        s->page = uint16_t(page);
        s->help = "";
        s->key = KeepText(key);
        s->label = KeepText(label);
        s->options = options ? KeepOptions(options, spec.count) : "";
        if (!s->key || !s->label || !s->options) return KC_EFULL;
        s->value.store(spec.def, std::memory_order_relaxed);
        if (settings.Add(s) != KC_OK) return KC_EFULL;
        Load(SettingCount() - 1, registering);
        return KC_OK;
    }

    int Registered(const kc_plugin* p, const char* key) {
        if (!p || !key) return KC_EARGS;
        if (Closed()) return KC_ECLOSED;
        return Find(p, key);
    }

    float Get(const kc_plugin* p, const char* key) {
        const int i = p && key ? Find(p, key) : -1;
        return i < 0 ? 0.0f : SettingAt(i).value.load(std::memory_order_relaxed);
    }
}

bool AddPluginPage(const char* file, const char* title) {
    const int g = NewPage(nullptr, file, title);
    if (g < 0) return false;
    Spec s = {};
    s.kind = Toggle;
    s.count = 1;
    s.max = 1;
    s.def = 1;
    // a page whose toggle could not be made stays, without it
    if (Register(const_cast<kc_plugin*>(&core), g, file, LoadLabel, s, nullptr) != KC_OK) return false;
    PageAt(g).toggle = int(SettingCount() - 1);
    return true;
}

void PluginReport(const char* file, PluginState state, const char* text) {
    for (size_t g = 0; g < PageCount(); g++) {
        PluginPage& page = PageAt(g);
        if (!page.file || strcmp(page.file, file)) continue;
        page.state = state;
        if (const char* kept = KeepText(text)) page.help = kept;
        return;
    }
}

// the config read for the last plugin to register stays only until registration closes
void CloseSettings() { registering.Drop(); }
}

int kc_settings_toggle(kc_plugin* p, const char* key, const char* label, bool def) {
    kc::Spec s = {};
    s.kind = kc::Toggle;
    s.count = 1;
    s.max = 1;
    s.def = def ? 1 : 0;
    return kc::Register(p, -1, key, label, s, nullptr);
}

int kc_settings_choice(kc_plugin* p, const char* key, const char* label, const char* const* options, uint32_t count, uint32_t def) {
    if (!options || count < 1 || count > kc::MaxOptions || def >= count) return KC_EARGS;
    for (uint32_t i = 0; i < count; i++)
        if (!options[i] || strlen(options[i]) >= kc::OptionSize) return KC_EARGS;
    kc::Spec s = {};
    s.kind = kc::Choice;
    s.count = count;
    s.def = float(def);
    return kc::Register(p, -1, key, label, s, options);
}

int kc_settings_slider(kc_plugin* p, const char* key, const char* label, float min, float max, float step, float def) {
    if (!(min < max) || !(step > 0) || !(def >= min && def <= max)) return KC_EARGS;
    const float steps = std::ceil((max - min) / step - 1e-4f);
    if (!(steps <= float(kc::MaxSteps))) return KC_EARGS;
    kc::Spec s = {};
    s.kind = kc::Slider;
    s.count = uint32_t(steps) + 1;
    s.min = min;
    s.max = max;
    s.step = step;
    s.def = def;
    return kc::Register(p, -1, key, label, s, nullptr);
}

int kc_settings_int(kc_plugin* p, const char* key, const char* label, int32_t min, int32_t max, int32_t step, int32_t def) {
    if (min >= max || step <= 0 || def < min || def > max || min < -kc::MaxWhole || max > kc::MaxWhole) return KC_EARGS;
    const int64_t steps = (int64_t(max) - min + step - 1) / step;
    if (steps > kc::MaxSteps) return KC_EARGS;
    kc::Spec s = {};
    s.kind = kc::Slider;
    s.whole = true;
    s.count = uint32_t(steps) + 1;
    s.min = float(min);
    s.max = float(max);
    s.step = float(step);
    s.def = float(def);
    return kc::Register(p, -1, key, label, s, nullptr);
}

int kc_settings_action(kc_plugin* p, const char* key, const char* label, kc_fn fn, kc_settings_text_fn text, void* user) {
    if (!fn) return KC_EARGS;
    kc::Spec s = {};
    s.kind = kc::Action;
    s.count = 1;
    s.fn = fn;
    s.text = text;
    s.user = user;
    return kc::Register(p, -1, key, label, s, nullptr);
}

int kc_settings_help(kc_plugin* p, const char* key, const char* text) {
    if (!text || strlen(text) >= kc::HelpSize) return KC_EARGS;
    const int i = kc::Registered(p, key);
    if (i < 0) return i == KC_ECLOSED ? i : KC_EARGS;
    const char* kept = kc::KeepText(text);
    if (!kept) return KC_EFULL;
    kc::SettingAt(i).help = kept;
    return KC_OK;
}

int kc_settings_format(kc_plugin* p, const char* key, kc_settings_format_fn fn, void* user) {
    const int i = fn ? kc::Registered(p, key) : KC_EARGS;
    if (i < 0) return i == KC_ECLOSED ? i : KC_EARGS;
    if (kc::SettingAt(i).kind != kc::Slider) return KC_EARGS;
    kc::SettingAt(i).format = fn;
    kc::SettingAt(i).formatUser = user;
    return KC_OK;
}

int kc_settings_shown(kc_plugin* p, const char* key, kc_settings_shown_fn fn, void* user) {
    const int i = fn ? kc::Registered(p, key) : KC_EARGS;
    if (i < 0) return i == KC_ECLOSED ? i : KC_EARGS;
    kc::SettingAt(i).shown = fn;
    kc::SettingAt(i).shownUser = user;
    kc::PageAt(kc::SettingAt(i).page).conditional = true;
    return KC_OK;
}

int kc_settings_on_change(kc_plugin* p, kc_settings_change_fn fn, void* user) {
    if (!p || !fn) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const uint32_t n = kc::watchers.Size();
    const kc::Watcher* w = kc::watchers.Items();
    for (uint32_t k = 0; k < n; k++)
        if (w[k].owner == p) return KC_ECONFLICT;
    return kc::watchers.Add({p, fn, user});
}

int kc_settings_title(kc_plugin* p, const char* title) {
    if (!p || !title || !*title || strlen(title) >= kc::TitleSize) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    int g = kc::FindPage(p);
    if (g < 0) g = kc::NewPage(p->file ? nullptr : p, p->file, p->name);
    if (g < 0) return KC_EFULL;
    snprintf(kc::PageAt(g).title, sizeof(kc::PageAt(g).title), "%s", title);
    return KC_OK;
}

int kc_settings_set(kc_plugin* p, const char* key, float value) {
    const int i = p && key ? kc::Find(p, key) : -1;
    if (i < 0 || kc::SettingAt(i).kind == kc::Action) return KC_EARGS;
    if (kc::Store(size_t(i), value)) kc::changes.fetch_add(1, std::memory_order_relaxed);
    return KC_OK;
}

bool kc_settings_get_bool(kc_plugin* p, const char* key) { return kc::Get(p, key) >= 0.5f; }

int32_t kc_settings_get_int(kc_plugin* p, const char* key) { return int32_t(kc::Get(p, key)); }

float kc_settings_get_float(kc_plugin* p, const char* key) { return kc::Get(p, key); }
