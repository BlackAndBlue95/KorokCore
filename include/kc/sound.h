#pragma once

#include "../kc.h"
#include "fx.h"

#ifdef __cplusplus
extern "C" {
#endif

// A started BGM. Its first word is the game's BGM object; zero when none.
typedef struct {
    uint64_t d[3];
} kc_bgm;

// Sounds run on the game thread, like effects.
// play a sound by key on an actor's sound holder; false if the actor has none
KC_API bool kc_sound_play(void *actor, const char *key, kc_fx_handle *handle);
// Hold a sound by key on an actor's sound holder: call it each frame the sound should play. A call starts it unless
// handle still plays it, so a sound that ended on its own starts again on the next call; it stops after the first
// frame without a call. handle starts as KC_FX_NONE. False if the actor has no sound holder.
KC_API bool kc_sound_hold(void *actor, const char *key, kc_fx_handle *handle);
// play a sound by key on a sound link (an XLink user with its sound flag, such as the game's global sound user)
KC_API bool kc_sound_play_link(void *link, const char *key, kc_fx_handle *handle);
// play a UI sound by key through a screen's own sound method
KC_API void kc_sound_play_ui(void *screen, const char *key);
// stop a sound at once, or fade it out over frames (-1 keeps the game's default)
KC_API void kc_sound_stop(kc_fx_handle *handle);
KC_API void kc_sound_fade(kc_fx_handle *handle, int32_t frames);

// BGM by name; false if the game has no BGM module or no such BGM
KC_API bool kc_bgm_start(const char *name, kc_bgm *out);
KC_API void kc_bgm_stop(kc_bgm *bgm);
// stop the BGM with that name, with or without a fade
KC_API void kc_bgm_stop_name(const char *name, bool fade);
// stop the scene's BGM (the game's scene BGM off)
KC_API void kc_bgm_scene_off(void);
// set an s32 property of a BGM by name, e.g. a BGM's local volume; false if the BGM is not in the table
KC_API bool kc_bgm_set_s32(const char *bgm, const char *property, int32_t value);

// play a voice: the event metadata name (evtm, with or without the ".evtm" suffix) and the cue inside it. The
// metadata must be in the game's event list; it is loaded and started first, as the voice node does. Returns false
// if the name is unknown, the file is not ready (call again), or the game has no voice manager. Game thread.
KC_API bool kc_voice_play(const char *evtm, const char *cue);

// master volume (level 0..128) for bus 0..2; false for values out of range or no audio object
KC_API bool kc_volume(float level, int32_t bus);

// before each sound emit, the emits with link byte 0x19 & 0x8 clear (see kc_emit_fn)
KC_API int kc_on_sound(kc_plugin *p, kc_emit_fn fn, void *user);

#ifdef __cplusplus
}
#endif
