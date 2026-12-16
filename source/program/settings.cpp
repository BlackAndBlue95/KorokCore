#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "core.hpp"
#include "logo_bntx.h"

namespace kc {
namespace {
    constexpr size_t MaxSettings = 32, MaxOptions = 8, KeySize = 32, LabelSize = 48, HelpSize = 160, OptionSize = 24;
    constexpr uint32_t MaxSteps = 100;

    // our rows' option ids come after the game's (0 to 13); its message labels print an id with two digits
    constexpr uint32_t FirstId = 20, SeparatorId = 98, ButtonId = 99;
    static_assert(FirstId + MaxSettings <= SeparatorId);
    constexpr char OptionsFile[] = "LayoutMsg/SystemOption_00";
    constexpr char TitlePane[] = "T_Title_00";
    constexpr char NoActionText[] = "Press A";

    // the KorokCore button: a copy of the amiibo button, under it
    constexpr char AmiiboPart[] = "Pa_AmiiboBtn_00";
    constexpr char AmiiboPicture[] = "P_amiibo_00";
    constexpr char ButtonPanes[][10] = {"T_Text_00", "T_Text_01"};
    constexpr char ButtonText[] = "KorokCore";
    constexpr char ButtonHelp[] = "Settings for the mods built on KorokCore.";
    constexpr char PageTitle[] = "KorokCore";
    // the logo the button shows in place of the amiibo picture, served from the module
    constexpr char LogoFile[] = "UI/Tex/KorokCore/Logo.bntx";

    // the caption box fits about this many characters a line; the game's own captions break before 50
    constexpr size_t CaptionColumns = 46, CaptionSize = 256;

    constexpr uint32_t BackButton = KC_PAD_B, ResetButton = KC_PAD_Y;
    // rows off the page move this far down, out of the cursor's reach
    constexpr float Away = 10000.0f;
    // updates between refreshes of action text
    constexpr uint32_t RefreshUpdates = 15;
    // frames without an Options update before the buttons go back to the game
    constexpr uint32_t QuietFrames = 2;

    // the game's option table, at the UI manager's +0x5a0
    constexpr uintptr_t UiOptions = 0x5a0;
    constexpr size_t MaxEntries = 64;

    enum RowKind : uint32_t { RowToggle, RowChoice, RowAmiibo, RowSeparator };

    struct Option {
        uint32_t id;
        RowKind kind;
        uint32_t extra;           // copied into the row
        uint32_t reserved0;
        uint32_t count;           // a choice row's options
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
    constexpr uintptr_t ToggleId = 0x2c, ToggleFlag = 0x30, ChoiceId = 0x48, ChoiceIndex = 0x4c;
    constexpr uintptr_t ButtonOn = 0x89;          // a toggle button's state
    constexpr uintptr_t ButtonPress = 0x38;       // vtable
    constexpr uintptr_t PaneParent = 0x18, PaneY = 0x34, PaneFlags = 0x58;
    constexpr uintptr_t PaneMaterial = 0x58;      // vtable (pane, index) -> its material
    constexpr uintptr_t MaterialTexMaps = 0x18, TexMapTexture = 0x8;
    constexpr size_t HandleSize = 0x28;
    constexpr uintptr_t UiTextureOwner = 0xb08;    // the UI manager's: what its texture loads pass in their args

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

    struct Setting {
        kc_plugin* owner;
        char key[KeySize];
        char label[LabelSize];
        char help[HelpSize];
        Kind kind;
        uint32_t count;           // positions: a choice's options, a slider's steps plus one, 1 for a toggle or an action
        char option[MaxOptions][OptionSize];
        float min, max, step, def;
        kc_fn fn;
        kc_settings_text_fn text;
        void* user;
    };

    // a row of our page: a setting, or the line between two plugins' settings
    struct Item {
        RowKind kind;
        int setting;              // -1 for a separator
    };
    constexpr size_t MaxItems = MaxSettings + MaxPlugins;

    // what the build made of one Options screen; the game has one at the title and one in play
    constexpr size_t MaxScreens = 2, MaxRows = 96;
    enum Page : uint8_t { GamePage, OurPage };
    enum LogoState : uint8_t { LogoNone, LogoLoading, LogoShown, LogoMissing };
    struct Row {
        ListItem item;
        void* pane;
        float rest;               // the pane's y before the layout
        bool shown;               // whether the game showed it
        Page page;
    };
    struct Screen {
        void* screen;
        uint32_t count;           // rows; our page's are the last itemCount
        Row rows[MaxRows];
        void* button;             // the KorokCore button's row
        Page page;
        bool enter;               // the button was pressed; the page turns on the next update
        bool stray;               // the cursor went to a row off the page
        uint32_t held;            // buttons held at the last update
        uint32_t updates;
        LogoState logo;
        alignas(8) uint8_t handle[HandleSize];    // the logo's resource
    };

    constinit Setting settings[MaxSettings];
    constinit std::atomic<float> values[MaxSettings];
    constinit size_t settingCount;
    constinit std::atomic<bool> loaded;
    constinit bool armed;
    constinit int armResult;
    constinit bool logoServed;

    // our page, plugin by plugin in the order their first settings came
    constinit Item items[MaxItems];
    constinit size_t itemCount;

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

    int Find(const kc_plugin* p, const char* key) {
        for (size_t i = 0; i < settingCount; i++)
            if (settings[i].owner == p && !strcmp(settings[i].key, key)) return int(i);
        return -1;
    }

    // the setting behind one of our option ids
    int Ours(uint32_t id) { return id >= FirstId && id - FirstId < settingCount ? int(id - FirstId) : -1; }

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

    // a choice row's position as the setting's value
    float ValueAt(const Setting& s, uint32_t position) {
        if (s.kind == Slider) return position + 1 >= s.count ? s.max : s.min + float(position) * s.step;
        return s.kind == Choice ? float(position) : 0.0f;
    }

    uint32_t Position(size_t i) {
        const Setting& s = settings[i];
        const float v = values[i].load(std::memory_order_relaxed);
        if (s.kind == Slider) {
            const float p = std::round((v - s.min) / s.step);
            return p <= 0 ? 0 : p >= float(s.count - 1) ? s.count - 1 : uint32_t(p);
        }
        return s.kind == Choice ? uint32_t(v) : 0;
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

    void Store(size_t i, float v) {
        v = Sanitize(settings[i], v);
        if (values[i].exchange(v, std::memory_order_relaxed) != v) Save(i);
    }

    // a missing key takes the default and writes it, so the file holds every setting after the first load
    void LoadValues() {
        if (loaded.exchange(true, std::memory_order_relaxed)) return;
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

    // B and Y stay claimed only while an Options screen updates
    void OnFrame(void*) {
        LoadValues();
        if (claimed.load(std::memory_order_relaxed) && quiet.fetch_add(1, std::memory_order_relaxed) >= QuietFrames) {
            claimed.store(0, std::memory_order_relaxed);
            ClaimCoreButtons(0);
        }
    }

    void Group() {
        kc_plugin* last = nullptr;
        for (size_t i = 0; i < settingCount; i++) {
            kc_plugin* p = settings[i].owner;
            bool seen = false;
            for (size_t k = 0; k < i; k++) seen |= settings[k].owner == p;
            if (seen) continue;
            if (last) items[itemCount++] = {RowSeparator, -1};
            for (size_t j = i; j < settingCount; j++)
                if (settings[j].owner == p) items[itemCount++] = {settings[j].kind == Toggle ? RowToggle : RowChoice, int(j)};
            last = p;
        }
    }

    // the game's entries, the button's, then our page's; ours always show and have no flag
    void Install() {
        void* ui = Global(game::UiMgr);
        Table* game = ui ? Field<Table*>(ui, UiOptions) : nullptr;
        if (!game || game == &table || !game->entries) return;
        if (!itemCount) Group();
        if (game->count + 1 + itemCount > MaxEntries) return;
        memcpy(entries, game->entries, game->count * sizeof(Option));
        gameEntries = game->count;
        uint32_t n = gameEntries;
        entries[n++] = {ButtonId, RowToggle, 0, 0, 1, 0, NoNames, 0, 0};
        for (size_t k = 0; k < itemCount; k++) {
            const Item& it = items[k];
            Option& o = entries[n++];
            o = {};
            o.id = it.setting < 0 ? SeparatorId : FirstId + uint32_t(it.setting);
            o.kind = it.kind;
            o.count = it.setting < 0 ? 0 : settings[it.setting].count;
            o.names = NoNames;
        }
        table = {n, entries};
        Field<Table*>(ui, UiOptions) = &table;
    }

    // the build makes a toggle row for the button's entry and takes its part by name when one is there: a copy of the
    // amiibo button with that name makes the row the size and look of the amiibo button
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
        char name[24];
        snprintf(name, sizeof(name), "Pa_ToggleBtn_%02u", toggles);
        void* tmpl = layout ? find(layout, AmiiboPart) : nullptr;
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
            if (v.rows[i].item.kind != RowSeparator && ButtonOf(RowAt(v.screen, v.rows[i].item), v.rows[i].item.kind) == button) return int(i);
        return -1;
    }

    // the item of row i, or NULL for the game's rows and the button
    const Item* ItemOf(const Screen& v, uint32_t i) {
        const uint32_t first = v.count - uint32_t(itemCount);
        return i >= first ? &items[i - first] : nullptr;
    }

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
        resource = At<void* (*)(void*)>(game::AsTexture)(resource);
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

    // every row back to its y before the layout, then the page's rows listed and laid out by the game
    void Arrange(Screen& v, Page page) {
        Array<ListItem>& list = Field<Array<ListItem>>(v.screen, ScreenList);
        uint32_t n = 0;
        for (uint32_t i = 0; i < v.count; i++) {
            const Row& r = v.rows[i];
            const bool on = r.page == page;
            if (r.pane) Place(r.pane, r.rest + (on ? 0.0f : Away), on && r.shown);
            if (on) list.items[n++] = r.item;
        }
        list.count = n;
        At<void (*)(void*)>(game::OptionsLayout)(v.screen);
        v.page = page;
        v.stray = false;
    }

    // what the build left before the layout runs: the button's row moves under the amiibo button, our page's rows hide
    void Capture(void* s) {
        Array<ListItem>& list = Field<Array<ListItem>>(s, ScreenList);
        if (!list.items || list.count > MaxRows || list.count < itemCount + 1) return;
        const uint32_t ours = list.count - uint32_t(itemCount), at = ours - 1;
        if (list.items[at].kind != RowToggle) return;
        for (size_t k = 0; k < itemCount; k++)
            if (list.items[ours + k].kind != items[k].kind) return;
        uint32_t under = 0;
        while (under < at && list.items[under].kind != RowAmiibo) under++;
        under = under < at ? under + 1 : 0;
        Screen* v = FindScreen(s);
        if (!v) v = FreeScreen();
        Forget(*v);
        v->screen = s;
        v->count = list.count;
        for (uint32_t i = 0, from = 0; i < list.count; i++) {
            const uint32_t k = i == under ? at : i >= ours ? i : from++;
            Row& r = v->rows[i];
            r.item = list.items[k];
            r.page = k >= ours ? OurPage : GamePage;
            void* row = RowAt(s, r.item);
            if (k == at) v->button = row;
            r.pane = PaneOf(row, r.item.kind);
            r.rest = r.pane ? Field<float>(r.pane, PaneY) : 0.0f;
            r.shown = r.pane && (Field<uint8_t>(r.pane, PaneFlags) & PaneVisible);
        }
        uint32_t n = 0;
        for (uint32_t i = 0; i < v->count; i++) {
            const Row& r = v->rows[i];
            if (r.page == GamePage) list.items[n++] = r.item;
            else if (r.pane) Place(r.pane, r.rest + Away, false);
        }
        list.count = n;
    }

    // ASCII into UTF-16; the length in units
    uint32_t Widen(const char* text, uint16_t* out, size_t cap) {
        uint32_t n = 0;
        for (; text[n] && n + 1 < cap; n++) out[n] = uint8_t(text[n]);
        out[n] = 0;
        return n;
    }

    // text into lines of at most CaptionColumns, broken at spaces; breaks already in text stay
    void Wrap(const char* text, char* out, size_t size) {
        size_t n = 0, line = 0, space = SIZE_MAX;
        for (; *text && n + 1 < size; text++) {
            const char c = *text;
            out[n] = c;
            if (c == '\n') line = 0, space = SIZE_MAX;
            else if (c == ' ') space = n;
            if (c != '\n' && ++line > CaptionColumns && space != SIZE_MAX) {
                out[space] = '\n';
                line = n - space;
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

    // claimed while our page takes input, and after that until the button is let go, so the game sees no half press
    void Claim(const Screen& v, bool input, uint32_t held) {
        const uint32_t ours = BackButton | ResetButton;
        const uint32_t mask = ((input && v.page == OurPage) ? ours : 0) | (claimed.load(std::memory_order_relaxed) & held & ours);
        quiet.store(0, std::memory_order_relaxed);
        if (claimed.exchange(mask, std::memory_order_relaxed) != mask) ClaimCoreButtons(mask);
    }

    uint32_t IdOf(void* row, RowKind kind) {
        if (!row) return 0;
        return kind == RowToggle ? Field<uint32_t>(row, ToggleId) : kind == RowChoice ? Field<uint32_t>(row, ChoiceId) : 0;
    }

    // what the game's own call does, with the row found by its button, as the list no longer follows the table
    void (*FocusNext)(void*, void*);
    void Focus(void* s, void* button) {
        Screen* v = FindScreen(s);
        if (!v) return FocusNext(s, button);
        const int i = RowOf(*v, button);
        if (i >= 0 && v->rows[i].page != v->page) {
            v->stray = true;
            return;
        }
        Field<int32_t>(s, ScreenDecided) = -1;
        const uint32_t id = i >= 0 ? IdOf(RowAt(s, v->rows[i].item), v->rows[i].item.kind) : 0;
        At<void (*)(void*, uint32_t)>(game::OptionsCaption)(s, id);
        Field<void*>(s, ScreenFocused) = button;
    }

    void Select(Screen& v, void* button) {
        if (!button) return;
        Field<void*>(v.screen, ScreenFocused) = button;
        At<bool (*)(void*, void*)>(game::FocusButton)(v.screen, button);
        Focus(v.screen, button);
    }

    void Enter(Screen& v) {
        Arrange(v, OurPage);
        Title(v.screen, PageTitle);
        for (uint32_t i = 0; i < v.count; i++)
            if (v.rows[i].page == OurPage && v.rows[i].item.kind != RowSeparator)
                return Select(v, ButtonOf(RowAt(v.screen, v.rows[i].item), v.rows[i].item.kind));
    }

    void Leave(Screen& v) {
        Arrange(v, GamePage);
        Title(v.screen, nullptr);
        Select(v, ButtonOf(v.button, RowToggle));
    }

    // our settings back to their defaults, and their rows set up again
    void Reset(const Screen& v) {
        for (uint32_t i = 0; i < v.count; i++) {
            const Item* it = ItemOf(v, i);
            if (!it || it->setting < 0 || settings[it->setting].kind == Action) continue;
            Store(size_t(it->setting), settings[it->setting].def);
            void* row = RowAt(v.screen, v.rows[i].item);
            if (!row) continue;
            const Option* o = &entries[gameEntries + 1 + (it - items)];
            if (it->kind == RowToggle) At<void (*)(void*, const Option*)>(game::ToggleInit)(row, o);
            else At<void (*)(void*, const Option*)>(game::ChoiceInit)(row, o);
        }
    }

    // left and right on our toggles (the game reads its own flag for those), and the action rows' text
    void Rows(Screen& v, uint32_t bits) {
        void* focused = Field<void*>(v.screen, ScreenFocused);
        const int row = (bits & (InputLeft | InputRight)) ? RowOf(v, focused) : -1;
        const Item* it = row >= 0 ? ItemOf(v, uint32_t(row)) : nullptr;
        if (it && it->setting >= 0 && settings[it->setting].kind == Toggle) {
            const bool on = Field<uint8_t>(focused, ButtonOn);
            if (((bits & InputRight) && on) || ((bits & InputLeft) && !on)) Virtual<void (*)(void*)>(focused, ButtonPress)(focused);
        }
        if (++v.updates % RefreshUpdates) return;
        for (uint32_t i = 0; i < v.count; i++) {
            const Item* a = ItemOf(v, i);
            if (a && a->setting >= 0 && settings[a->setting].kind == Action)
                if (void* r = RowAt(v.screen, v.rows[i].item)) At<void (*)(void*)>(game::ChoiceText)(r);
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

    // on open: back to the game's page
    void (*SetupNext)(void*);
    void Setup(void* s) {
        LoadValues();
        Screen* v = FindScreen(s);
        if (v && v->page != GamePage) {
            Arrange(*v, GamePage);
            Title(s, nullptr);
        }
        SetupNext(s);
        if (v) v->stray = v->enter = false;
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
        if (v->enter) {
            v->enter = false;
            Enter(*v);
        } else if (input && v->page == OurPage) {
            if (pressed & BackButton) Leave(*v);
            else if (pressed & ResetButton) Reset(*v);
            else Rows(*v, Field<uint32_t>(input, InputBits));
        }
        Claim(*v, input, pad.held);
        Logo(*v);
        UpdateNext(s);
    }

    void (*DestroyNext)(void*);
    void Destroy(void* s) {
        if (Screen* v = FindScreen(s)) Forget(*v);
        DestroyNext(s);
    }

    // the button's row: its text, our logo or no picture, and the look the amiibo button has while amiibo is on
    void ButtonInit(void* row) {
        Field<uint32_t>(row, ToggleId) = ButtonId;
        Field<uint32_t>(row, ToggleFlag) = 0;
        void* part = Field<void*>(row, RowPart);
        uint16_t text[LabelSize];
        const uint32_t n = Widen(ButtonText, text, LabelSize);
        for (const char* pane : ButtonPanes) kc_pane_text(part, pane, text, n);
        bool logo = false;
        for (const Screen& v : screens)
            if (v.screen && v.button == row) logo = v.logo == LogoShown;
        kc_pane_show(Picture(row), logo);
        if (void* button = At<void* (*)(void*)>(game::ToggleButton)(row)) At<void (*)(void*, bool)>(game::ToggleShow)(button, false);
    }

    void (*ToggleInitNext)(void*, const Option*);
    void ToggleInit(void* row, const Option* o) {
        if (o->id == ButtonId) return ButtonInit(row);
        ToggleInitNext(row, o);
        const int i = Ours(o->id);
        if (i < 0) return;
        void* button = At<void* (*)(void*)>(game::ToggleButton)(row);
        if (button) At<void (*)(void*, bool)>(game::ToggleShow)(button, values[i].load(std::memory_order_relaxed) >= 0.5f);
    }

    void (*ToggleDecideNext)(void*, void*);
    void ToggleDecide(void* row, void* button) {
        const uint32_t id = Field<uint32_t>(row, ToggleId);
        const int i = Ours(id);
        if (i < 0 && id != ButtonId) return ToggleDecideNext(row, button);
        if (!button || At<void* (*)(void*)>(game::ToggleButton)(row) != button) return;
        if (i >= 0) return Store(size_t(i), Field<uint8_t>(button, ButtonOn) ? 1.0f : 0.0f);
        // the press flipped the button's look; the page turns on the next update, outside the game's decide
        At<void (*)(void*, bool)>(game::ToggleShow)(button, false);
        for (Screen& v : screens)
            if (v.screen && v.button == row) v.enter = true;
    }

    // the game keeps the index the row holds when its flag read misses
    void (*ChoiceInitNext)(void*, const Option*);
    void ChoiceInit(void* row, const Option* o) {
        const int i = Ours(o->id);
        if (i >= 0) Field<uint32_t>(row, ChoiceIndex) = Position(size_t(i));
        ChoiceInitNext(row, o);
    }

    // a choice row's index, after the game moved it
    void Moved(void* row) {
        const int i = Ours(Field<uint32_t>(row, ChoiceId));
        if (i >= 0 && settings[i].kind != Action) Store(size_t(i), ValueAt(settings[i], Field<uint32_t>(row, ChoiceIndex)));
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
        const int i = Ours(Field<uint32_t>(row, ChoiceId));
        if (i < 0 || settings[i].kind != Action) return Moved(row);
        if (!button || At<void* (*)(void*)>(game::ChoiceButton)(row) != button) return;
        settings[i].fn(settings[i].user);
        At<void (*)(void*)>(game::ChoiceText)(row);
    }

    const char* PositionText(const Setting& s, uint32_t position, char* buffer, size_t size) {
        if (position >= s.count) return nullptr;
        switch (s.kind) {
            case Choice: return s.option[position];
            case Slider: snprintf(buffer, size, "%g", ValueAt(s, position)); return buffer;
            case Action: {
                const char* t = s.text ? s.text(s.user) : nullptr;
                return t && *t ? t : NoActionText;
            }
            case Toggle: break;
        }
        return nullptr;
    }

    // a setting's caption: its plugin's name, then its help or its label
    const char* Caption(const Setting& s, char* buffer, size_t size) {
        char text[CaptionSize];
        snprintf(text, sizeof(text), "%s: %s", s.owner->name, s.help[0] ? s.help : s.label);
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
        const int i = Ours(id);
        if (i < 0) return nullptr;
        const Setting& s = settings[i];
        if (!label[4]) return caption ? Caption(s, buffer, size) : row ? s.label : nullptr;
        if (!row || label[4] != '_' || !digit(label[5])) return nullptr;
        uint32_t position = 0;
        for (const char* c = label + 5; *c; c++) {
            if (!digit(*c) || position > MaxSteps) return nullptr;
            position = position * 10 + uint32_t(*c - '0');
        }
        return PositionText(s, position, buffer, size);
    }

    uint32_t (*LookupNext)(void*, Text*, const char**, const char**);
    uint32_t Lookup(void* mgr, Text* result, const char** file, const char** label) {
        if (settingCount && result && file && label && *file && *label && !strcmp(*file, OptionsFile)) {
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

    int Register(kc_plugin* p, const char* key, const char* label, Setting& s) {
        if (!p || !key || !label || !*key || strlen(key) >= KeySize || strlen(label) >= LabelSize) return KC_EARGS;
        if (Closed()) return KC_ECLOSED;
        if (Find(p, key) >= 0) return KC_ECONFLICT;
        if (settingCount == MaxSettings) return KC_EFULL;
        const int r = Arm(p);
        if (r != KC_OK) return r;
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
    s.count = 1;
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
    const float steps = std::ceil((max - min) / step - 1e-4f);
    if (!(steps <= float(kc::MaxSteps))) return KC_EARGS;
    kc::Setting s = {};
    s.kind = kc::Slider;
    s.count = uint32_t(steps) + 1;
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
    s.count = 1;
    s.fn = fn;
    s.text = text;
    s.user = user;
    return kc::Register(p, key, label, s);
}

int kc_settings_help(kc_plugin* p, const char* key, const char* text) {
    if (!p || !key || !text || strlen(text) >= kc::HelpSize) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const int i = kc::Find(p, key);
    if (i < 0) return KC_EARGS;
    snprintf(kc::settings[i].help, kc::HelpSize, "%s", text);
    return KC_OK;
}

bool kc_settings_get_bool(kc_plugin* p, const char* key) { return kc::Get(p, key) >= 0.5f; }

int32_t kc_settings_get_int(kc_plugin* p, const char* key) { return int32_t(kc::Get(p, key)); }

float kc_settings_get_float(kc_plugin* p, const char* key) { return kc::Get(p, key); }
