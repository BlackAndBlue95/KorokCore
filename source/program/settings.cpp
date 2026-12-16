#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t MaxSettings = 32, MaxOptions = 8, KeySize = 32, LabelSize = 48, HelpSize = 160, OptionSize = 24;
    constexpr uint32_t MaxSteps = 100;
    constexpr size_t MaxPages = MaxPlugins + 1;

    // our rows' option ids come after the game's (0 to 13); its message labels print an id with two digits
    constexpr uint32_t FirstId = 20;
    static_assert(FirstId + MaxSettings <= 100);
    constexpr char OptionsFile[] = "LayoutMsg/SystemOption_00";
    constexpr char TitlePane[] = "T_Title_00";
    constexpr char NoActionText[] = "Press A";

    constexpr uint32_t PageButtons = KC_PAD_L | KC_PAD_R;
    // the game's Y resets its own options, so our pages take it
    constexpr uint32_t ResetButton = KC_PAD_Y;
    // rows off the page move this far down, out of the cursor's reach
    constexpr float Away = 10000.0f;
    // updates between refreshes of action text
    constexpr uint32_t RefreshUpdates = 15;
    // frames without an Options update before the page buttons go back to the game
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
    constexpr uintptr_t ScreenAmiibo = 0x1a8, ScreenToggles = 0x1b0, ScreenChoices = 0x1c0, ScreenSeparators = 0x1d0;
    constexpr uintptr_t ScreenList = 0x1e0;
    constexpr uintptr_t ScreenDecided = 0x210;    // the id of the row A last decided; -1 after a focus change
    constexpr uintptr_t ScreenFocused = 0x218;    // the focused row's button
    constexpr uintptr_t ScreenInput = 0x38;       // vtable: the screen's UI input, NULL while it takes none
    constexpr uintptr_t InputBits = 0x8;
    constexpr uint32_t InputLeft = 0x440000, InputRight = 0x880000;

    // a row holds its part at +0x20; a part (a separator is one) holds its nn::ui2d pane at +0x18
    constexpr uintptr_t RowPart = 0x20, PartPane = 0x18;
    constexpr uintptr_t ToggleId = 0x2c, ChoiceId = 0x48, ChoiceIndex = 0x4c;
    constexpr uintptr_t ButtonOn = 0x89;          // a toggle button's state
    constexpr uintptr_t ButtonPress = 0x38;       // vtable
    constexpr uintptr_t PaneY = 0x34, PaneFlags = 0x58;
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

    struct Page {
        kc_plugin* owner;
        uint32_t first, count;    // a run of order[]
    };

    // what the build made of one Options screen; the game has one at the title and one in play
    constexpr size_t MaxScreens = 2, MaxRows = 96;
    struct Screen {
        void* screen;
        uint32_t count;           // rows in the full list; ours are the last settingCount
        uint32_t gameCount;
        ListItem list[MaxRows];
        void* panes[MaxRows];
        float rest[MaxRows];      // each pane's y before the layout
        bool shown[MaxRows];      // and whether the game showed it
        size_t page;
        bool stray;               // the cursor went to a row off the page
        uint32_t updates;
    };

    constinit Setting settings[MaxSettings];
    constinit std::atomic<float> values[MaxSettings];
    constinit size_t settingCount;
    constinit std::atomic<bool> loaded;
    constinit bool armed;
    constinit int armResult;

    // settings in table order, page by page; pages[0] is the game's
    constinit uint32_t order[MaxSettings];
    constinit uint32_t rowPage[MaxSettings];
    constinit Page pages[MaxPages];
    constinit size_t pageCount = 1;

    constinit Option entries[MaxEntries];
    constinit Table table;
    constinit uint32_t gameEntries;
    constexpr uint32_t NoNames[MaxSteps + 1] = {};

    constinit Screen screens[MaxScreens];
    constinit size_t nextScreen;
    constinit std::atomic<uint32_t> claimed, quiet;

    // text handed to the game's lookup, used before the next few lookups
    constexpr size_t MessageSlots = 8;
    constinit uint16_t messages[MessageSlots][HelpSize];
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

    // the page buttons stay claimed only while an Options screen updates
    void OnFrame(void*) {
        LoadValues();
        if (claimed.load(std::memory_order_relaxed) && quiet.fetch_add(1, std::memory_order_relaxed) >= QuietFrames) {
            claimed.store(0, std::memory_order_relaxed);
            ClaimCoreButtons(0);
        }
    }

    // one page per plugin, in the order their first settings came
    void Paginate() {
        uint32_t n = 0;
        for (size_t i = 0; i < settingCount && pageCount < MaxPages; i++) {
            kc_plugin* p = settings[i].owner;
            bool seen = false;
            for (size_t k = 1; k < pageCount; k++) seen |= pages[k].owner == p;
            if (seen) continue;
            Page& page = pages[pageCount];
            page = {p, n, 0};
            for (size_t j = i; j < settingCount; j++) {
                if (settings[j].owner != p) continue;
                rowPage[n] = uint32_t(pageCount);
                order[n++] = uint32_t(j);
                page.count++;
            }
            pageCount++;
        }
    }

    // the game's entries, then ours page by page; ours always show and have no flag
    void Install() {
        void* ui = Global(game::UiMgr);
        Table* game = ui ? Field<Table*>(ui, UiOptions) : nullptr;
        if (!game || game == &table || !game->entries || game->count + settingCount > MaxEntries) return;
        Paginate();
        memcpy(entries, game->entries, game->count * sizeof(Option));
        gameEntries = game->count;
        uint32_t n = gameEntries;
        for (size_t k = 0; k < settingCount; k++) {
            const Setting& s = settings[order[k]];
            Option& o = entries[n++];
            o = {};
            o.id = FirstId + order[k];
            o.kind = s.kind == Toggle ? RowToggle : RowChoice;
            o.count = s.count;
            o.names = NoNames;
        }
        table = {n, entries};
        Field<Table*>(ui, UiOptions) = &table;
    }

    Screen* FindScreen(void* s) {
        for (Screen& v : screens)
            if (v.screen && v.screen == s) return &v;
        return nullptr;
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

    bool OnPage(const Screen& v, uint32_t i, size_t page) {
        return i < v.gameCount ? page == 0 : rowPage[i - v.gameCount] == page;
    }

    // the full list's row behind button, or -1
    int RowOf(const Screen& v, void* button) {
        if (!button) return -1;
        for (uint32_t i = 0; i < v.count; i++)
            if (v.list[i].kind != RowSeparator && ButtonOf(RowAt(v.screen, v.list[i]), v.list[i].kind) == button) return int(i);
        return -1;
    }

    // the setting of the full list's row i, or -1 for the game's rows
    int SettingOf(const Screen& v, int i) { return i >= int(v.gameCount) ? int(order[i - v.gameCount]) : -1; }

    void Place(void* pane, float y, bool visible) {
        Field<float>(pane, PaneY) = y;
        uint8_t& f = Field<uint8_t>(pane, PaneFlags);
        f = uint8_t((visible ? f | PaneVisible : f & ~PaneVisible) | PaneMoved);
    }

    // what the build left before the layout runs: the list and each pane's y; our rows start off the page
    void Capture(void* s) {
        Array<ListItem>& list = Field<Array<ListItem>>(s, ScreenList);
        if (!list.items || list.count > MaxRows || list.count < settingCount) return;
        const uint32_t gameCount = list.count - uint32_t(settingCount);
        for (size_t k = 0; k < settingCount; k++) {
            const RowKind want = settings[order[k]].kind == Toggle ? RowToggle : RowChoice;
            if (list.items[gameCount + k].kind != want) return;
        }
        Screen* v = FindScreen(s);
        if (!v) v = &screens[nextScreen++ % MaxScreens];
        *v = {};
        v->screen = s;
        v->count = list.count;
        v->gameCount = gameCount;
        for (uint32_t i = 0; i < list.count; i++) {
            v->list[i] = list.items[i];
            void* pane = PaneOf(RowAt(s, list.items[i]), list.items[i].kind);
            v->panes[i] = pane;
            v->rest[i] = pane ? Field<float>(pane, PaneY) : 0.0f;
            v->shown[i] = pane && (Field<uint8_t>(pane, PaneFlags) & PaneVisible);
            if (pane && i >= gameCount) Place(pane, v->rest[i] + Away, false);
        }
        list.count = gameCount;
    }

    // every row back to its y before the layout, then the page's rows listed and laid out by the game
    void Arrange(Screen& v, size_t page) {
        Array<ListItem>& list = Field<Array<ListItem>>(v.screen, ScreenList);
        uint32_t n = 0;
        for (uint32_t i = 0; i < v.count; i++) {
            const bool on = OnPage(v, i, page);
            if (v.panes[i]) Place(v.panes[i], v.rest[i] + (on ? 0.0f : Away), on && v.shown[i]);
            if (on) list.items[n++] = v.list[i];
        }
        list.count = n;
        At<void (*)(void*)>(game::OptionsLayout)(v.screen);
        v.page = page;
        v.stray = false;
    }

    // ASCII into UTF-16; the length in units
    uint32_t Widen(const char* text, uint16_t* out, size_t cap) {
        uint32_t n = 0;
        for (; text[n] && n + 1 < cap; n++) out[n] = uint8_t(text[n]);
        out[n] = 0;
        return n;
    }

    void Title(void* s, size_t page) {
        uint16_t text[LabelSize];
        const int32_t n = page ? int32_t(Widen(pages[page].owner->name, text, LabelSize)) : kc_text(OptionsFile, TitlePane, text, LabelSize);
        if (n >= 0) kc_pane_text(kc_screen_layout(s), TitlePane, text, uint32_t(n));
    }

    void Claim(const Screen& v, bool input) {
        const uint32_t mask = input && pageCount > 1 ? PageButtons | (v.page ? ResetButton : 0) : 0;
        quiet.store(0, std::memory_order_relaxed);
        if (claimed.exchange(mask, std::memory_order_relaxed) != mask) ClaimCoreButtons(mask);
    }

    // the caption and focus the game's own call gives its rows
    void FocusOurs(void* s, void* button, size_t setting) {
        Field<int32_t>(s, ScreenDecided) = -1;
        At<void (*)(void*, uint32_t)>(game::OptionsCaption)(s, FirstId + uint32_t(setting));
        Field<void*>(s, ScreenFocused) = button;
    }

    void (*FocusNext)(void*, void*);
    void Focus(void* s, void* button) {
        Screen* v = FindScreen(s);
        const int i = v ? RowOf(*v, button) : -1;
        if (i < 0 || (v->page == 0 && OnPage(*v, uint32_t(i), 0))) return FocusNext(s, button);
        if (!OnPage(*v, uint32_t(i), v->page)) {
            v->stray = true;
            return;
        }
        FocusOurs(s, button, size_t(SettingOf(*v, i)));
    }

    void Turn(Screen& v, int dir) {
        const size_t page = (v.page + (dir > 0 ? 1 : pageCount - 1)) % pageCount;
        Arrange(v, page);
        Title(v.screen, page);
        for (uint32_t i = 0; i < v.count; i++) {
            if (!OnPage(v, i, page) || v.list[i].kind == RowSeparator) continue;
            void* button = ButtonOf(RowAt(v.screen, v.list[i]), v.list[i].kind);
            if (!button) continue;
            Field<void*>(v.screen, ScreenFocused) = button;
            At<bool (*)(void*, void*)>(game::FocusButton)(v.screen, button);
            Focus(v.screen, button);
            break;
        }
    }

    // the page's settings back to their defaults, and their rows set up again
    void Reset(const Screen& v) {
        for (uint32_t k = 0; k < settingCount; k++) {
            const uint32_t i = order[k];
            if (rowPage[k] != v.page || settings[i].kind == Action) continue;
            Store(i, settings[i].def);
            void* row = RowAt(v.screen, v.list[v.gameCount + k]);
            if (!row) continue;
            const Option* o = &entries[gameEntries + k];
            if (settings[i].kind == Toggle) At<void (*)(void*, const Option*)>(game::ToggleInit)(row, o);
            else At<void (*)(void*, const Option*)>(game::ChoiceInit)(row, o);
        }
    }

    // on our pages: Y, and left and right on a toggle (the game reads its own flag for those)
    void Rows(Screen& v, uint32_t pressed, uint32_t bits) {
        if (pressed & ResetButton) Reset(v);
        void* focused = Field<void*>(v.screen, ScreenFocused);
        const int row = (bits & (InputLeft | InputRight)) ? RowOf(v, focused) : -1;
        const int i = row >= 0 ? SettingOf(v, row) : -1;
        if (i >= 0 && settings[i].kind == Toggle) {
            const bool on = Field<uint8_t>(focused, ButtonOn);
            if (((bits & InputRight) && on) || ((bits & InputLeft) && !on)) Virtual<void (*)(void*)>(focused, ButtonPress)(focused);
        }
        if (++v.updates % RefreshUpdates) return;
        for (uint32_t k = 0; k < settingCount; k++)
            if (rowPage[k] == v.page && settings[order[k]].kind == Action)
                if (void* r = RowAt(v.screen, v.list[v.gameCount + k])) At<void (*)(void*)>(game::ChoiceText)(r);
    }

    void (*BuildNext)(void*, void*);
    void Build(void* s, void* heap) {
        Install();
        BuildNext(s, heap);
        void* ui = Global(game::UiMgr);
        if (ui && Field<Table*>(ui, UiOptions) == &table) Capture(s);
    }

    // on open: back to the game's page
    void (*SetupNext)(void*);
    void Setup(void* s) {
        LoadValues();
        Screen* v = FindScreen(s);
        if (v && v->page) {
            Arrange(*v, 0);
            Title(s, 0);
        }
        SetupNext(s);
        if (v) v->stray = false;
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
        Claim(*v, input);
        kc_pad pad;
        const uint32_t pressed = input && kc_read_pad(&pad) ? pad.pressed : 0;
        if (pageCount > 1 && (pressed & PageButtons)) {
            Turn(*v, (pressed & KC_PAD_R) ? 1 : -1);
            Claim(*v, input);
        } else if (input && v->page) {
            Rows(*v, pressed, Field<uint32_t>(input, InputBits));
        }
        UpdateNext(s);
    }

    void (*ToggleInitNext)(void*, const Option*);
    void ToggleInit(void* row, const Option* o) {
        ToggleInitNext(row, o);
        const int i = Ours(o->id);
        if (i < 0) return;
        void* button = At<void* (*)(void*)>(game::ToggleButton)(row);
        if (button) At<void (*)(void*, bool)>(game::ToggleShow)(button, values[i].load(std::memory_order_relaxed) >= 0.5f);
    }

    void (*ToggleDecideNext)(void*, void*);
    void ToggleDecide(void* row, void* button) {
        const int i = Ours(Field<uint32_t>(row, ToggleId));
        if (i < 0) return ToggleDecideNext(row, button);
        if (button && At<void* (*)(void*)>(game::ToggleButton)(row) == button) Store(size_t(i), Field<uint8_t>(button, ButtonOn) ? 1.0f : 0.0f);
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

    // our messages: "10NN" a row's label, "00NN" its caption, "10NN_MM" the text of its position MM
    const char* Message(const char* label, char* buffer, size_t size) {
        auto digit = [](char c) { return c >= '0' && c <= '9'; };
        for (size_t k = 0; k < 4; k++)
            if (!digit(label[k])) return nullptr;
        const int i = Ours(uint32_t((label[2] - '0') * 10 + label[3] - '0'));
        if (i < 0) return nullptr;
        const Setting& s = settings[i];
        const bool caption = label[0] == '0' && label[1] == '0', row = label[0] == '1' && label[1] == '0';
        if (!label[4]) return caption ? (s.help[0] ? s.help : s.label) : row ? s.label : nullptr;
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
            char buffer[OptionSize];
            if (const char* text = Message(*label, buffer, sizeof(buffer))) {
                uint16_t* out = messages[nextMessage.fetch_add(1, std::memory_order_relaxed) % MessageSlots];
                result->length = Widen(text, out, HelpSize);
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
            // last: our rows exist only once every hook above is in
            {game::OptionsBuild, Fn(Build), Next(&BuildNext)},
        };
        int r = kc_on_frame(p, 0, OnFrame, nullptr);
        for (const auto& h : hooks)
            if (r == KC_OK) r = AddFunc(&core, h.offset, CoreOrder, h.fn, h.next);
        if (r != KC_OK) kc_log("korokcore: no settings pages (%d)", r);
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
