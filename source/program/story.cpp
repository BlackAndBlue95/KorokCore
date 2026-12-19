#include <atomic>
#include <cstring>

#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    constexpr size_t PendingEvents = 8;
    constexpr size_t NameBytes = 0x80;
    constexpr size_t MapNameBytes = 0x40;

    // the event request buffer the game builds on its stack (SeqOneShotRequestEvent)
    constexpr size_t RequestBytes = 0x1b20;
    constexpr uintptr_t RequestCursor = 0x10;   // the request's argument count
    constexpr uintptr_t RequestLink = 0x1950, RequestSpareLink = 0x1968, RequestName = 0x1a90;

    // the event sequence the manager holds: its events array, count and current index
    constexpr uintptr_t Sequence = 0x58, SeqEvents = 0xeb8, SeqCount = 0xeb0, SeqIndex = 0xf18;
    constexpr uintptr_t EventName = 0x8, EventFlags = 0x3b8;

    constexpr uintptr_t QuestEntryName = 0x8, QuestEntryStep = 0x10, QuestEntrySteps = 0x18;

    constexpr uintptr_t CameraFlags = 0x1b0;
    constexpr uint16_t EventCameraBit = 0x80;
    constexpr int32_t CameraIds = 32;

    // a screen's open (1) or close (-1) request, which its step takes, and its state; 2 is open
    constexpr uintptr_t ScreenRequest = 0x16d, ScreenState = 0x16e;
    constexpr uint8_t ScreenIsOpen = 2;
    // the screen manager's screens by name index: a count, then the array, null where a screen is not loaded
    constexpr uintptr_t ScreenCount = 8, ScreenItems = 0x10;

    // the shrine-name query node: the output buffer and its size, then the IsSmallDungeon and SmallDungeonName
    // bind slots, which the query writes through
    constexpr size_t ShrineNodeBytes = 0x80;
    constexpr uintptr_t ShrineOut = 0x20, ShrineCap = 0x28, ShrineIsSmallDungeon = 0x38, ShrineName = 0x40;

    // a screen open request, as kc_screen_open makes it
    constexpr uintptr_t ScreenOpenSlot = 0x28;
    constexpr int32_t FadeOpenMode = 3;

    // the title logo's show and hide take a flag (bit 0 of window+0x1a8) and a float they do not read
    struct TitleParams {
        uint8_t flag;
        float unused;
    };

    constexpr uint32_t TitleScreen = 0x6ca05990;   // the title logo screen's name hash
    constexpr uint32_t FadeScreen = Hash("EventFade_00");

    constexpr const char* WarpInEvent = "DmF_SY_WarpIn";
    constexpr const char* GameOverEvent = "DmF_SY_GameOver";
    constexpr const char* QuitEvent = "DefaultParentEvent";   // one 30-frame wait, no action
    constexpr const char* EventResultFlag = "Sequence_EventResult";
    constexpr const char* TitleResult = "Title";

    // a small lock for the pending queue and the map target, which game and plugin threads both touch
    constinit std::atomic_flag busy;
    struct Lock {
        Lock() {
            while (busy.test_and_set(std::memory_order_acquire)) {
            }
        }
        ~Lock() { busy.clear(std::memory_order_release); }
    };

    constinit Callbacks<kc_event_fn> starts;
    constinit Callbacks<kc_event_end_fn> ends;
    constinit Callbacks<kc_quest_fn> quests;
    constinit Callbacks<kc_loading_fn> loadingStart, loadingEnd;
    constinit Callbacks<kc_actor_fn> deathGate;
    constinit Callbacks<kc_banc_fn> bancs;

    struct Name {
        char text[NameBytes];
    };
    constinit Name pending[PendingEvents];
    constinit size_t pendingCount;
    constinit bool frameArmed;

    // the banc name kc_load_map passes; the event reads it after the call returns, so it stays here
    constinit char mapBanc[MapNameBytes];

    void Push(const char* name) {
        if (!name) return;
        Lock lock;
        if (pendingCount == PendingEvents) {
            memmove(pending, pending + 1, (PendingEvents - 1) * sizeof(Name));
            pendingCount--;
        }
        strncpy(pending[pendingCount].text, name, NameBytes - 1);
        pending[pendingCount].text[NameBytes - 1] = 0;
        pendingCount++;
    }

    // the sequence's current event, NULL when the index is out of range
    void* EventOf(void* seq) {
        if (!seq) return nullptr;
        void** events = Field<void**>(seq, SeqEvents);
        const uint32_t count = Field<uint32_t>(seq, SeqCount);
        const uint32_t index = static_cast<uint32_t>(Field<int32_t>(seq, SeqIndex));
        return events && index < count ? events[index] : nullptr;
    }

    void* CurrentEvent(void* mgr) { return mgr ? EventOf(Field<void*>(mgr, Sequence)) : nullptr; }

    uint64_t (*EnqueueNext)(void*, void*);
    uint64_t Enqueue(void* mgr, void* request) {
        const uint64_t r = EnqueueNext(mgr, request);
        if (r & 1) Push(Field<const char*>(request, RequestName));
        return r;
    }

    // an event starts when the sequence's current event is the first pending request with its name
    void FrameStarts(void*) {
        void* ev = CurrentEvent(Global(game::EventMgr));
        const char* playing = ev ? Field<const char*>(ev, EventName) : nullptr;
        if (!playing) return;
        char name[NameBytes];
        bool found = false;
        {
            Lock lock;
            for (size_t i = 0; i < pendingCount && !found; i++) {
                if (strcmp(pending[i].text, playing) != 0) continue;
                memcpy(name, pending[i].text, NameBytes);
                memmove(pending + i, pending + i + 1, (pendingCount - i - 1) * sizeof(Name));
                pendingCount--;
                found = true;
            }
        }
        if (found) starts.Run(name);
    }

    bool ArmFrame() {
        if (frameArmed) return true;
        if (kc_on_frame(const_cast<kc_plugin*>(&core), 0, FrameStarts, nullptr) != KC_OK) return false;
        frameArmed = true;
        return true;
    }

    // the event step's finished branch: x19 is the event sequence, and its current event is still set here
    void Finished(kc_regs* r, void*) {
        void* ev = EventOf(reinterpret_cast<void*>(r->x[19]));
        if (ev) ends.Run(Field<const char*>(ev, EventName), ev, Field<uint64_t>(ev, EventFlags));
    }

    // the game's own test for a fade screen being up: open, and no close request waiting
    bool ScreenUp(void* screen) {
        return screen && Field<uint8_t>(screen, ScreenState) == ScreenIsOpen && Field<int8_t>(screen, ScreenRequest) >= 0;
    }

    // the loading screen, by its class in the manager's array: only reads, so any thread may ask
    void* LoadingScreen() {
        static constinit std::atomic<uint32_t> last;
        void* mgr = Global(game::ScreenMgr);
        void** items = mgr ? Field<void**>(mgr, ScreenItems) : nullptr;
        if (!items) return nullptr;
        const uint32_t count = Field<uint32_t>(mgr, ScreenCount);
        void* const vtable = At<void*>(game::LoadingScreenVtable);
        const auto loading = [&](uint32_t i) { return items[i] && *static_cast<void**>(items[i]) == vtable; };
        const uint32_t i = last.load(std::memory_order_relaxed);
        if (i < count && loading(i)) return items[i];
        for (uint32_t j = 0; j < count; j++) {
            if (!loading(j)) continue;
            last.store(j, std::memory_order_relaxed);
            return items[j];
        }
        return nullptr;
    }

    // the step takes each request and moves the state, so the loading screen's edges show after it
    constinit bool loading;
    uint64_t (*StepScreenNext)(void*);
    uint64_t StepScreen(void* screen) {
        const uint64_t r = StepScreenNext(screen);
        if (*static_cast<void**>(screen) != At<void*>(game::LoadingScreenVtable)) return r;
        const bool up = ScreenUp(screen);
        if (up != loading) {
            loading = up;
            if (up) loadingStart.Run();
            else loadingEnd.Run();
        }
        return r;
    }

    int OnLoading(const kc_plugin* p, Callbacks<kc_loading_fn>& list, kc_loading_fn fn, void* user) {
        static constinit int armed = -1;
        if (!p || !fn) return KC_EARGS;
        if (Closed()) return KC_ECLOSED;
        if (armed < 0) armed = AddFunc(&core, game::ScreenStep, CoreOrder, Fn(StepScreen), Next(&StepScreenNext));
        return armed == KC_OK ? list.Add(0, fn, user) : armed;
    }

    uint64_t (*QuestWriteNext)(void*, uint32_t, uint32_t, uint32_t, uint32_t);
    uint64_t QuestWrite(void* entry, uint32_t complete, uint32_t step, uint32_t ignore, uint32_t one) {
        if (complete & 1) quests.Run(Field<uint32_t>(entry, QuestEntryName), Field<uint32_t>(entry, QuestEntryStep), step);
        return QuestWriteNext(entry, complete, step, ignore, one);
    }

    uint64_t (*DeathGateNext)(void*);
    uint64_t DeathGate(void* actor) {
        if (actor) deathGate.Run(actor);
        return DeathGateNext(actor);
    }

    uint64_t (*BancNext)(void*, const char**);
    uint64_t Banc(void* banc, const char** name) {
        if (name && *name) bancs.Run(*name);
        return BancNext(banc, name);
    }

    // one event argument: a char* value (text) or a vec3 (vec), named by key
    struct Arg {
        const char* key;
        const char* text;
        const float* vec;
    };

    // the game's request: name, then the arguments in order, then queued on the event manager, or handed to an
    // actor's event member when member is set. linked sets the requester link to actor first (kc_event_start does;
    // the warp request does not)
    bool Queue(const char* name, void* actor, bool linked, const Arg* args, uint32_t count, void* member = nullptr) {
        void* mgr = Global(game::EventMgr);
        if (!name || !mgr) return false;
        alignas(16) uint8_t request[RequestBytes];
        At<void (*)(void*)>(game::EventRequestInit)(request);
        CopyTo(*reinterpret_cast<Str*>(request + RequestName), name);
        if (linked) At<uint64_t (*)(void*, void*, uint32_t)>(game::EventLinkSet)(request + RequestLink, actor, 0);
        for (uint32_t i = 0; i < count; i++) {
            const char* key = args[i].key;
            if (args[i].vec) {
                if (game::build == game::Build::V143)
                    At<void (*)(void*, const char**, const float*)>(game::EventArgVec3Set)(request, &key, args[i].vec);
                else
                    At<void (*)(void*, uint32_t, const char**, const float*)>(game::EventArgVec3Set)(request, i, &key, args[i].vec);
                Field<uint32_t>(request, RequestCursor) = i + 1;
            } else {
                const char* value = args[i].text;
                At<void (*)(void*, const char**, const char**)>(game::EventArgSet)(request, &key, &value);
            }
        }
        const bool ok = (member ? At<uint64_t (*)(void*, void*)>(game::EventMemberRequest)(member, request)
                                : At<uint64_t (*)(void*, void*)>(game::EventQueue)(mgr, request)) & 1;
        At<void (*)(void*)>(game::ActorLinkRelease)(request + RequestSpareLink);
        At<void (*)(void*)>(game::ActorLinkRelease)(request + RequestLink);
        return ok;
    }
}
}

using kc::At;
using kc::Field;
using kc::Fn;
using kc::Next;
namespace game = kc::game;

bool kc_event_start(const char* name, void* actor) { return kc::Queue(name, actor, true, nullptr, 0); }

bool kc_event_start_member(const char* name, void* actor) {
    void* member = actor ? At<void* (*)(void*)>(game::TalkedOwnerComp)(actor) : nullptr;
    return member && kc::Queue(name, actor, true, nullptr, 0, member);
}

bool kc_event_playing(void) {
    void* mgr = kc::Global(game::EventMgr);
    return mgr && (At<uint64_t (*)(void*, uint32_t)>(game::EventPlaying)(mgr, 1) & 1);
}

bool kc_event_skip(void) {
    void* mgr = kc::Global(game::EventMgr);
    if (!mgr || !(At<uint64_t (*)(void*, uint32_t)>(game::EventPlaying)(mgr, 1) & 1)) return false;
    void* ev = kc::CurrentEvent(mgr);
    if (!ev) return false;
    At<void (*)(void*, uint32_t)>(game::EventSkipMark)(ev, 1);
    return true;
}

// the game's fade node: set the fade, open the screen in mode 3, then start its animation from frame 0
bool kc_event_fade(int32_t value, uint32_t type) {
    void* screens = kc::Global(game::ScreenMgr);
    void* fade = screens ? At<void* (*)(void*, uint32_t)>(game::ScreenFind)(screens, kc::FadeScreen) : nullptr;
    if (!fade) return false;
    At<void (*)(void*, int32_t, uint32_t, uint32_t)>(game::FadeSet)(fade, value, type, 0);
    kc::Virtual<void (*)(void*, int32_t)>(fade, kc::ScreenOpenSlot)(fade, kc::FadeOpenMode);
    At<void (*)(void*, float)>(game::FadeFrame)(fade, 0.0f);
    return true;
}

bool kc_event_camera(bool on) {
    void* camera = kc::Global(game::CameraMgr);
    if (!camera) return false;
    uint16_t& flags = Field<uint16_t>(camera, kc::CameraFlags);
    flags = on ? (flags | kc::EventCameraBit) : (flags & ~kc::EventCameraBit);
    return true;
}

void* kc_camera_by_id(int32_t id) {
    void* owner = kc::Global(game::CameraLinkOwner);
    if (!owner || id < 0 || id >= kc::CameraIds) return nullptr;
    void* link = At<void* (*)(void*, int32_t)>(game::CameraLinkTable)(owner, id);
    void* actor = nullptr;
    kc_with_link(link, [](void* a, void* out) { *static_cast<void**>(out) = a; }, &actor);
    return actor;
}

int kc_on_event_start(kc_plugin* p, kc_event_fn fn, void* user) {
    int r = kc::On(p, kc::starts, 0, fn, user, game::EventQueue, Fn(kc::Enqueue), Next(&kc::EnqueueNext));
    if (r == KC_OK) r = kc::ArmFrame() ? KC_OK : KC_EFULL;
    return r;
}

int kc_on_event_end(kc_plugin* p, kc_event_end_fn fn, void* user) {
    int r = kc::On(p, kc::ends, 0, fn, user);
    if (r == KC_OK && kc::ends.count == 1 && (r = kc::AddInline(&kc::core, game::EventEndBranch, kc::CoreOrder, kc::Finished, nullptr)) != KC_OK)
        kc::ends.count = 0;
    return r;
}

int kc_on_quest_step(kc_plugin* p, kc_quest_fn fn, void* user) {
    return kc::On(p, kc::quests, 0, fn, user, game::QuestStepWrite, Fn(kc::QuestWrite), Next(&kc::QuestWriteNext));
}

bool kc_quest_step(const char* quest, uint32_t* step) {
    void* mgr = kc::Global(game::ChallengeMgr);
    if (!mgr || !quest || !step) return false;
    void* entry = nullptr;
    if (!(At<uint32_t (*)(void*, void**, uint32_t)>(game::QuestFind)(mgr, &entry, kc::Hash(quest)) & 1) || !entry) return false;
    *step = Field<uint32_t>(entry, kc::QuestEntryStep);
    return true;
}

bool kc_quest_set_step(const char* quest, const char* step) {
    void* mgr = kc::Global(game::ChallengeMgr);
    if (!mgr || !quest || !step) return false;
    // the game takes any step hash, so only a step the quest has is passed on
    void* entry = nullptr;
    if (!(At<uint32_t (*)(void*, void**, uint32_t)>(game::QuestFind)(mgr, &entry, kc::Hash(quest)) & 1) || !entry) return false;
    if (!At<void* (*)(void*, uint32_t)>(game::QuestStepFind)(static_cast<char*>(entry) + kc::QuestEntrySteps, kc::Hash(step))) return false;
    return At<uint64_t (*)(void*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(game::QuestSetStep)(mgr, kc::Hash(quest), kc::Hash(step), 0, 1, 0) & 1;
}

bool kc_pause(const char* name, bool on) {
    if (!name) return false;
    const uint32_t hash = kc::Hash(name);
    if (on) At<uint64_t (*)(uint32_t)>(game::PauseAdd)(hash);
    else At<uint64_t (*)(uint32_t)>(game::PauseRelease)(hash);
    return true;
}

bool kc_is_loading(void) { return kc::ScreenUp(kc::LoadingScreen()); }

int kc_on_loading_start(kc_plugin* p, kc_loading_fn fn, void* user) { return kc::OnLoading(p, kc::loadingStart, fn, user); }

int kc_on_loading_end(kc_plugin* p, kc_loading_fn fn, void* user) { return kc::OnLoading(p, kc::loadingEnd, fn, user); }

bool kc_title_open(bool on) {
    void* screens = kc::Global(game::ScreenMgr);
    void* window = screens ? At<void* (*)(void*, uint32_t)>(game::TitleWindow)(screens, kc::TitleScreen) : nullptr;
    if (!window) return false;
    // what the game's open and close nodes pass when their AI file leaves the inputs at default
    const kc::TitleParams params = {1, 0};
    At<void (*)(void*, const kc::TitleParams*)>(on ? game::TitleShow : game::TitleHide)(window, &params);
    return true;
}

bool kc_game_over(void) { return kc_event_start(kc::GameOverEvent, kc_player_actor()); }

bool kc_quit_to_title(void) {
    void* mgr = kc::Global(game::EventMgr);
    if (!mgr || kc::CurrentEvent(mgr) || !kc_event_start(kc::QuitEvent, nullptr)) return false;
    return kc_flag_set_string(kc_flag_hash(kc::EventResultFlag), -1, kc::TitleResult);
}

int kc_on_death_gate(kc_plugin* p, kc_actor_fn fn, void* user) {
    return kc::On(p, kc::deathGate, 0, fn, user, game::DeathGate, Fn(kc::DeathGate), Next(&kc::DeathGateNext));
}

bool kc_scene_name(char* out, uint32_t cap) {
    if (!out || !cap) return false;
    kc::Str s = {out, static_cast<int32_t>(cap)};
    out[0] = 0;
    return At<uint64_t (*)(kc::Str*)>(game::SceneName)(&s) & 1;
}

bool kc_shrine_name(char* out, int32_t cap) {
    if (!out || cap <= 0) return false;
    out[0] = 0;
    alignas(8) uint8_t node[kc::ShrineNodeBytes] = {};
    uint8_t isSmallDungeon = 0;
    char* name = nullptr;
    Field<char*>(node, kc::ShrineOut) = out;
    Field<int32_t>(node, kc::ShrineCap) = cap;
    Field<uint8_t*>(node, kc::ShrineIsSmallDungeon) = &isSmallDungeon;
    Field<char**>(node, kc::ShrineName) = &name;
    At<void (*)(void*)>(game::ShrineNameQuery)(node);
    return out[0] != 0;
}

bool kc_load_map(const char* banc, const float pos[3], const float rot[3]) {
    if (!banc || !pos || !rot) return false;
    {
        kc::Lock lock;
        strncpy(kc::mapBanc, banc, kc::MapNameBytes - 1);
        kc::mapBanc[kc::MapNameBytes - 1] = 0;
    }
    // the game's own warp passes the empty name as its StartPosName
    const kc::Arg args[] = {
        {"StartPos", nullptr, pos},
        {"StartRot", nullptr, rot},
        {"StartPosName", *At<const char**>(game::EmptyName), nullptr},
        {"NextBanc", kc::mapBanc, nullptr},
    };
    return kc::Queue(kc::WarpInEvent, nullptr, false, args, sizeof args / sizeof *args);
}

int kc_on_banc_load(kc_plugin* p, kc_banc_fn fn, void* user) {
    return kc::On(p, kc::bancs, 0, fn, user, game::BancSwitch, Fn(kc::Banc), Next(&kc::BancNext));
}
