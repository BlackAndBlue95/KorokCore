#include <atomic>

#include "core.hpp"

namespace kc {
namespace {
    constinit Callbacks<kc_fn> newGame, loaded;
    constinit Callbacks<kc_slot_fn> save;

    constinit Callbacks<kc_actor_fn> created;
    constinit Callbacks<kc_actor_reason_fn> deleting, death;
    constinit Callbacks<kc_damage_fn> damage;
    constinit Callbacks<kc_scene_fn> scene;
    constinit Callbacks<kc_screen_fn> screenOpen, screenClose;
    constinit Callbacks<kc_screen_update_fn> screenUpdate;
    constinit Callbacks<kc_item_fn> pouchAdd;

    uint64_t (*CreatedNext)(void*, void*, void*);
    uint64_t Created(void* actor, void* heap, void* arg) {
        const uint64_t r = CreatedNext(actor, heap, arg);
        if (r & 1) created.Run(actor);
        return r;
    }

    // the game sets this flag once, when it queues the actor
    constexpr uint32_t DeleteRequested = 0x20000;
    uint32_t ActorFlags(void* actor) { return __atomic_load_n(&Field<uint32_t>(actor, 0x28), __ATOMIC_RELAXED); }

    uint64_t (*DeletingNext)(void*, uint32_t);
    uint64_t Deleting(void* actor, uint32_t reason) {
        const bool before = ActorFlags(actor) & DeleteRequested;
        const uint64_t r = DeletingNext(actor, reason);
        if (!before && (ActorFlags(actor) & DeleteRequested)) {
            ForgetActor(actor);
            deleting.Run(actor, reason);
        }
        return r;
    }

    int32_t Life(void* life) {
        void* v = Field<void*>(life, 0x1830);
        return v ? Field<int32_t>(v, 8) : 0;
    }

    // the component keeps its actor at +0x18 once it has run, else takes it from the update's context
    uint64_t (*LifeNext)(void*, void**);
    uint64_t LifeUpdate(void* life, void** ctx) {
        const int32_t before = Life(life);
        const uint64_t r = LifeNext(life, ctx);
        const int32_t after = Life(life);
        void* actor = Field<void*>(life, 0x18);
        if (!actor && ctx) actor = *ctx;
        if (after < before && actor) damage.Run(actor, before, after, static_cast<void*>(static_cast<char*>(life) + 0x1170));
        return r;
    }

    uint64_t (*DeathNext)(void*, uint32_t, void*, uint32_t);
    uint64_t Death(void* comp, uint32_t reason, void* a, uint32_t b) {
        const uint64_t r = DeathNext(comp, reason, a, b);
        if (void* actor = comp ? Field<void*>(comp, 0x18) : nullptr) death.Run(actor, reason);
        return r;
    }

    // the world manager's done-loading step runs more than once per load
    constinit std::atomic<bool> loading = true;

    uint64_t (*LoadStartNext)(void*, void*);
    uint64_t LoadStart(void* node, void* arg) {
        loading = true;
        ForgetActor(nullptr);
        scene.Run(int(KC_SCENE_LOAD_START));
        return LoadStartNext(node, arg);
    }

    uint64_t (*LoadDoneNext)(void*, void*);
    uint64_t LoadDone(void* node, void* arg) {
        const uint64_t r = LoadDoneNext(node, arg);
        if (loading.exchange(false)) scene.Run(int(KC_SCENE_LOADED));
        return r;
    }

    uint64_t (*OpenedNext)(void*, void*);
    uint64_t Opened(void* node, void* arg) {
        const uint64_t r = OpenedNext(node, arg);
        scene.Run(int(KC_SCENE_OPENED));
        return r;
    }

    // an inline hook at the entry: the add takes stack arguments a replacement would have to pass on
    void PouchAdd(kc_regs* r, void*) {
        const char* const* name = reinterpret_cast<const char* const*>(r->x[1]);
        if (name && *name) pouchAdd.Run(*name, static_cast<int32_t>(r->x[4]));
    }

    int8_t ScreenState(void* screen) { return Field<int8_t>(screen, 0x16d); }

    uint64_t (*OpenScreenNext)(void*, int);
    uint64_t OpenScreen(void* screen, int mode) {
        const int8_t before = ScreenState(screen);
        const uint64_t r = OpenScreenNext(screen, mode);
        if (ScreenState(screen) != before) screenOpen.Run(screen, mode);
        return r;
    }

    uint64_t (*CloseScreenNext)(void*, int);
    uint64_t CloseScreen(void* screen, int mode) {
        const int8_t before = ScreenState(screen);
        const uint64_t r = CloseScreenNext(screen, mode);
        if (ScreenState(screen) != before) screenClose.Run(screen, mode);
        return r;
    }

    // the base screen update, which calls the screen's own (vt+0x2b0) and then its animations
    uint64_t (*UpdateScreenNext)(void*);
    uint64_t UpdateScreen(void* screen) {
        const uint64_t r = UpdateScreenNext(screen);
        screenUpdate.Run(screen);
        return r;
    }

    // 1.4.3 runs ScreenUpdate inline here when the screen's vt+0x2a8 is ScreenUpdate itself
    constexpr size_t ScreenUpdateSlot = 0x2a8 / 8;
    uint64_t (*UpdateScreenCallNext)(void*);
    uint64_t UpdateScreenCall(void* screen) {
        const bool inlined = (*static_cast<void* const* const*>(screen))[ScreenUpdateSlot] == At<void*>(game::ScreenUpdate);
        const uint64_t r = UpdateScreenCallNext(screen);
        if (inlined) screenUpdate.Run(screen);
        return r;
    }

    int ArmScreenUpdate() {
        static constinit int armed = -1;
        if (armed >= 0) return armed;
        armed = AddFunc(&core, game::ScreenUpdate, CoreOrder, reinterpret_cast<void*>(UpdateScreen), reinterpret_cast<void**>(&UpdateScreenNext));
        if (armed == KC_OK && game::build == game::Build::V143)
            armed = AddFunc(&core, game::ScreenUpdateCall, CoreOrder, reinterpret_cast<void*>(UpdateScreenCall), reinterpret_cast<void**>(&UpdateScreenCallNext));
        return armed;
    }

    uint64_t (*NewGameNext)(void*);
    uint64_t NewGame(void* world) {
        const uint64_t r = NewGameNext(world);
        RestoreSaved(true);
        newGame.Run();
        return r;
    }

    uint64_t (*LoadedNext)(void*);
    uint64_t Loaded(void* world) {
        const uint64_t r = LoadedNext(world);
        RestoreSaved(false);
        loaded.Run();
        return r;
    }

    uint64_t (*SaveNext)(void*, int);
    uint64_t Save(void* mgr, int slot) {
        save.Run(slot);
        return SaveNext(mgr, slot);
    }
}

// new games and loads, once for both events and the save sections
int HookLifecycle() {
    static constinit int hooked = -1;
    if (hooked < 0) {
        hooked = AddFunc(&core, game::InitWorldSaveData, CoreOrder, Fn(NewGame), Next(&NewGameNext));
        if (hooked == KC_OK) hooked = AddFunc(&core, game::WorldOnLoad, CoreOrder, Fn(Loaded), Next(&LoadedNext));
    }
    return hooked;
}

// always on: they also tell KorokCore when the player actor goes away
void StartEvents() {
    AddFunc(&core, game::ActorRequestDelete, CoreOrder, Fn(Deleting), Next(&DeletingNext));
    AddFunc(&core, game::SceneLoadStart, CoreOrder, Fn(LoadStart), Next(&LoadStartNext));
    AddFunc(&core, game::SceneLoaded, CoreOrder, Fn(LoadDone), Next(&LoadDoneNext));
    AddFunc(&core, game::SceneOpened, CoreOrder, Fn(Opened), Next(&OpenedNext));
}

int OnScene(kc_scene_fn fn, void* user) { return On(&core, scene, 0, fn, user); }
}
using kc::Fn;
using kc::Next;
namespace game = kc::game;

int kc_on_new_game(kc_plugin* p, kc_fn fn, void* user) {
    if (!p || !fn) return KC_EARGS;
    const int r = kc::HookLifecycle();
    return r == KC_OK ? kc::On(p, kc::newGame, 0, fn, user) : r;
}

int kc_on_loaded(kc_plugin* p, kc_fn fn, void* user) {
    if (!p || !fn) return KC_EARGS;
    const int r = kc::HookLifecycle();
    return r == KC_OK ? kc::On(p, kc::loaded, 0, fn, user) : r;
}

int kc_on_save(kc_plugin* p, kc_slot_fn fn, void* user) {
    return kc::On(p, kc::save, 0, fn, user, game::PackSaveSlot, Fn(kc::Save), Next(&kc::SaveNext));
}

int kc_on_actor_created(kc_plugin* p, kc_actor_fn fn, void* user) {
    return kc::On(p, kc::created, 0, fn, user, game::ActorInit, Fn(kc::Created), Next(&kc::CreatedNext));
}

int kc_on_actor_deleting(kc_plugin* p, kc_actor_reason_fn fn, void* user) { return kc::On(p, kc::deleting, 0, fn, user); }

int kc_on_damage(kc_plugin* p, kc_damage_fn fn, void* user) {
    return kc::On(p, kc::damage, 0, fn, user, game::LifeUpdate, Fn(kc::LifeUpdate), Next(&kc::LifeNext));
}

int kc_on_death(kc_plugin* p, kc_actor_reason_fn fn, void* user) {
    return kc::On(p, kc::death, 0, fn, user, game::DeathRequest, Fn(kc::Death), Next(&kc::DeathNext));
}

int kc_on_scene(kc_plugin* p, kc_scene_fn fn, void* user) { return kc::On(p, kc::scene, 0, fn, user); }

int kc_on_screen_open(kc_plugin* p, kc_screen_fn fn, void* user) {
    return kc::On(p, kc::screenOpen, 0, fn, user, game::ScreenOpen, Fn(kc::OpenScreen), Next(&kc::OpenScreenNext));
}

int kc_on_screen_close(kc_plugin* p, kc_screen_fn fn, void* user) {
    return kc::On(p, kc::screenClose, 0, fn, user, game::ScreenClose, Fn(kc::CloseScreen), Next(&kc::CloseScreenNext));
}

int kc_on_pouch_add(kc_plugin* p, kc_item_fn fn, void* user) {
    int r = kc::On(p, kc::pouchAdd, 0, fn, user);
    if (r == KC_OK && kc::pouchAdd.count == 1 && (r = kc::AddInline(&kc::core, game::PouchAdd, kc::CoreOrder, kc::PouchAdd, nullptr)) != KC_OK)
        kc::pouchAdd.count = 0;
    return r;
}

int kc_on_screen_update(kc_plugin* p, kc_screen_update_fn fn, void* user) {
    if (!p || !fn) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const int r = kc::ArmScreenUpdate();
    return r == KC_OK ? kc::screenUpdate.Add(0, fn, user) : r;
}
