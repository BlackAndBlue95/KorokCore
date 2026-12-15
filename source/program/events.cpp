#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t MaxCallbacks = 32;

    constinit Callbacks<kc_fn, MaxCallbacks> newGame, loaded;
    constinit Callbacks<kc_slot_fn, MaxCallbacks> save;

    uint64_t (*NewGameNext)(void*);
    uint64_t NewGame(void* world) {
        const uint64_t r = NewGameNext(world);
        newGame.Run();
        return r;
    }

    uint64_t (*LoadedNext)(void*);
    uint64_t Loaded(void* world) {
        const uint64_t r = LoadedNext(world);
        loaded.Run();
        return r;
    }

    uint64_t (*SaveNext)(void*, int);
    uint64_t Save(void* mgr, int slot) {
        save.Run(slot);
        return SaveNext(mgr, slot);
    }

    template <typename F> void* Fn(F f) { return reinterpret_cast<void*>(f); }
    template <typename F> void** Next(F* f) { return reinterpret_cast<void**>(f); }
}
}

using kc::Fn;
using kc::Next;
namespace game = kc::game;

int kc_on_new_game(kc_plugin* p, kc_fn fn, void* user) {
    return kc::On(p, kc::newGame, 0, fn, user, game::InitWorldSaveData, Fn(kc::NewGame), Next(&kc::NewGameNext));
}

int kc_on_loaded(kc_plugin* p, kc_fn fn, void* user) {
    return kc::On(p, kc::loaded, 0, fn, user, game::WorldOnLoad, Fn(kc::Loaded), Next(&kc::LoadedNext));
}

int kc_on_save(kc_plugin* p, kc_slot_fn fn, void* user) {
    return kc::On(p, kc::save, 0, fn, user, game::PackSaveSlot, Fn(kc::Save), Next(&kc::SaveNext));
}
