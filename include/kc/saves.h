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

// Saving and loading now, through the game's own save manager. Game thread.
// the latest save slot index, -1 when there is none
KC_API int32_t kc_save_slot(void);
// save to slot
KC_API void kc_save_to(int32_t slot);
// Load slot (0..5) through the game's Retry flow, the one game over's Continue runs: the world reloads from that save
// and kc_on_loaded runs. The slot becomes the latest one, and as in a retry, Life below 12 is raised to 12. false while
// an event plays or when the game refuses the flow's event.
KC_API bool kc_load_slot(int32_t slot);
// an autosave of the game's kind
KC_API void kc_autosave(uint32_t kind);
// reset the GameData tables of reset type n (0..31): sets the type's pending reset bit, as the game's
// SeqExecuteResetGameData does; false when n is out of range or there is no GameData
KC_API bool kc_gamedata_reset(uint32_t n);

#ifdef __cplusplus
}
#endif
