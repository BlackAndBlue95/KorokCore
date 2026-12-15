#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*kc_slot_fn)(int slot, void *user);

// a new game's world state is set up (the Opening sequence)
KC_API int kc_on_new_game(kc_plugin *p, kc_fn fn, void *user);
// a save has loaded (title, retry or pause menu) and the world has taken its state
KC_API int kc_on_loaded(kc_plugin *p, kc_fn fn, void *user);
// on the GameData thread, before the game packs its flags for a save; flags set here miss this save
KC_API int kc_on_save(kc_plugin *p, kc_slot_fn fn, void *user);

// Save sections: a plugin's own bytes, kept in korokcore.sav beside every progress.sav the game writes (and
// TemporaryKorokCore.sav beside TemporaryGame.sav), committed with it, and handed back when that file loads.
#define KC_SAVE_MAX 0x20000   // the whole file
// on the game's save thread, while the game writes its file: fill buf with at most size bytes and return how many
typedef uint32_t (*kc_save_write_fn)(void *buf, uint32_t size, void *user);
// on the game thread when a load or a new game finishes, before kc_on_loaded and kc_on_new_game; data is NULL and
// size 0 after a new game or for a save made without the section. data is gone once read returns.
typedef void (*kc_save_read_fn)(const void *data, uint32_t size, void *user);
// one section per plugin, keyed by its name
KC_API int kc_save_section(kc_plugin *p, kc_save_write_fn write, kc_save_read_fn read, void *user);

#ifdef __cplusplus
}
#endif
