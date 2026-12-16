#include <cstring>

#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    constexpr size_t MaxCallbacks = 32;
    // the lookup's result: the message's UTF-16 text, its length in units, then its index in the file
    constexpr size_t TextResultBytes = 0x20;
    constexpr uintptr_t TextResultValue = 0x0, TextResultLength = 0x8;
    constexpr uintptr_t TipsManager = 0x5b0, SimpleInfoManager = 0x5c8;
    constexpr size_t DialogStringBytes = 0x80;
    // the previous pick: on the dialog screen once it has loaded, else on the dialog manager
    constexpr uintptr_t ScreenPreviousChoice = 0x6a0, ManagerPreviousChoice = 0xc;

    // the balloon records: the game's list drain takes them off the balloon screen, and a record is reused only
    // once it is off the list
    constexpr size_t BalloonSlots = 16, BalloonBytes = 0x60;
    constexpr uintptr_t BalloonOwner = 0x10;   // the list a record is queued on
    constexpr uintptr_t ScreenQueue = 0xb0;
    constexpr uint32_t BalloonScreen = Hash("BalloonMessage_00");

    // a sead string as the game passes it: buffer pointer and the buffer's capacity in bytes
    struct Str {
        char* ptr;
        int32_t capacity;
    };

    constinit Callbacks<kc_window_fn, MaxCallbacks> windows;
    alignas(8) constinit uint8_t balloons[BalloonSlots][BalloonBytes];

    void* (*GetWindowNext)(void*, int32_t);
    void* GetWindow(void* owner, int32_t index) {
        windows.Run(owner, index);
        return GetWindowNext(owner, index);
    }

    // the game's text lookup into result; false when the label is missing
    bool Lookup(const char* file, const char* label, uint8_t (&result)[TextResultBytes]) {
        void* mgr = Global(game::TextMgr);
        const char* f = file;
        const char* l = label;
        return mgr && At<uint32_t (*)(void*, void*, const char**, const char**)>(game::TextLookup)(mgr, result, &f, &l) == 0;
    }
}
}

using kc::At;
using kc::Field;
using kc::Fn;
using kc::Next;
namespace game = kc::game;

int32_t kc_text(const char* file, const char* label, uint16_t* out, uint32_t cap) {
    if (!file || !label || !out || !cap) return -1;
    alignas(8) uint8_t result[kc::TextResultBytes] = {};
    const uint16_t* text = kc::Lookup(file, label, result) ? Field<const uint16_t*>(result, kc::TextResultValue) : nullptr;
    if (!text) {
        out[0] = 0;
        return -1;
    }
    const uint32_t length = Field<uint32_t>(result, kc::TextResultLength);
    uint32_t n = 0;
    for (; n + 1 < cap && n < length && text[n]; n++) out[n] = text[n];
    out[n] = 0;
    return static_cast<int32_t>(n);
}

int32_t kc_language(void) { return At<int32_t (*)(void)>(game::TextLanguage)(); }

bool kc_dialog_open(const char* file, const char* label, void* actor, const kc_dialog_choices* choices, const char* speaker) {
    void* dialog = kc::Global(game::DialogMgr);
    if (!dialog || !file || !label) return false;
    char fileBuf[kc::DialogStringBytes], labelBuf[kc::DialogStringBytes];
    kc::Str fileStr = {fileBuf, sizeof fileBuf}, labelStr = {labelBuf, sizeof labelBuf};
    const char* fileText = file;
    const char* labelText = label;
    At<uint32_t (*)(void*, const char**, int)>(game::StringCopy)(&fileStr, &fileText, -1);
    At<uint32_t (*)(void*, const char**, int)>(game::StringCopy)(&labelStr, &labelText, -1);
    const char* speakerText = speaker ? speaker : "";
    const int32_t end = At<int32_t (*)(uint32_t, int32_t)>(game::DialogEndOption)(0, 0);
    At<void (*)(void*, void*, void*, void*, int32_t, const kc_dialog_choices*, uint32_t, const char**, uint8_t, uint64_t)>(
        game::DialogOpen)(dialog, &fileStr, &labelStr, actor, end, choices, 0, &speakerText, 0, 0);
    return true;
}

int32_t kc_dialog_choice(void) {
    void* dialog = kc::Global(game::DialogMgr);
    return dialog ? At<int32_t (*)(void*)>(game::DialogChoice)(dialog) : -1;
}

int32_t kc_dialog_previous_choice(void) {
    void* dialog = kc::Global(game::DialogMgr);
    return dialog ? At<int32_t (*)(void*)>(game::DialogPreviousChoice)(dialog) : -1;
}

void kc_dialog_previous_choice_clear(void) {
    void* dialog = kc::Global(game::DialogMgr);
    if (!dialog) return;
    void* screens = kc::Global(game::ScreenMgr);
    void* screen = screens ? At<void* (*)(void*)>(game::DialogScreen)(screens) : nullptr;
    if (screen) Field<int32_t>(screen, kc::ScreenPreviousChoice) = -1;
    else Field<int32_t>(dialog, kc::ManagerPreviousChoice) = -1;
}

bool kc_dialog_closed(void) { return At<uint64_t (*)(void)>(game::DialogClosed)() & 1; }

void kc_dialog_close(void) {
    if (void* dialog = kc::Global(game::DialogMgr)) At<void (*)(void*)>(game::DialogClose)(dialog);
}

bool kc_tips(uint32_t type) {
    void* ui = kc::Global(game::UiMgr);
    void* tips = ui ? Field<void*>(ui, kc::TipsManager) : nullptr;
    return tips && (At<uint64_t (*)(void*, uint32_t)>(game::TipsOpen)(tips, type) & 1);
}

bool kc_simple_info(uint32_t type) {
    void* ui = kc::Global(game::UiMgr);
    void* info = ui ? Field<void*>(ui, kc::SimpleInfoManager) : nullptr;
    if (!info) return false;
    const char* empty = "";
    At<void (*)(void*, uint32_t, const char**, const char**)>(game::SimpleInfoOpen)(info, type, &empty, &empty);
    return true;
}

int kc_on_get_window(kc_plugin* p, kc_window_fn fn, void* user) {
    return kc::On(p, kc::windows, 0, fn, user, game::GetWindow, Fn(kc::GetWindow), Next(&kc::GetWindowNext));
}

bool kc_balloon(void* actor, const char* file, const char* label, float displayFrame, bool challenge, bool ignoreKeepDepth) {
    void* screens = kc::Global(game::ScreenMgr);
    if (!screens || !actor || !file || !label) return false;
    alignas(8) uint8_t text[kc::TextResultBytes] = {};
    if (!kc::Lookup(file, label, text)) return false;
    void* screen = At<void* (*)(void*, uint32_t)>(game::ScreenFind)(screens, kc::BalloonScreen);
    if (!screen) return false;
    uint8_t* balloon = nullptr;
    for (auto& b : kc::balloons) {
        if (!Field<void*>(b, kc::BalloonOwner)) {
            balloon = b;
            break;
        }
    }
    if (!balloon) return false;
    memset(balloon, 0, kc::BalloonBytes);
    At<void (*)(void*)>(game::BalloonInit)(balloon);
    At<void (*)(void*, void*, const void*, uint32_t, uint32_t, uint32_t, float)>(game::BalloonSet)(
        balloon, actor, text, challenge ? 1 : 0, ignoreKeepDepth ? 1 : 0, 0, displayFrame);
    At<void (*)(void*, void*)>(game::ListPush)(static_cast<char*>(screen) + kc::ScreenQueue, balloon);
    return true;
}
