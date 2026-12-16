#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// An emitted effect or sound. Byte 0 is its type (0xff = none); the int16 at offset 2 is its index (-1 = none).
typedef struct {
    uint8_t b[16];
} kc_fx_handle;
// a handle that names nothing
#define KC_FX_NONE {{0xff, 0, 0xff, 0xff}}

// Runs before each emit by key, on the emitting thread. *key may be replaced; NULL drops the emit, and the
// caller's handle then reads as none. link is the emitter's XLink user. Effects and sounds share this emit:
// the effect callbacks get the emits whose link byte 0x19 has 0x8 set, the sound callbacks the rest.
// The game sets byte 0x19 from the emit kind (the kind is an int at +0x64 of the link's emitter data; 0 means
// a range test instead): kind 4 gives 8 (effect); kinds 2 and 3 give 2 and 4 (sound); kinds 5 to 7 give a node
// count from the link's chain, capped at 8 (effect only at 8); other kinds give 0 (sound).
typedef void (*kc_emit_fn)(const char **key, void *link, void *user);

// Effect calls run on the game thread.
// Start an effect by name on an actor; false if the actor has no effect holder or name is NULL
KC_API bool kc_effect_emit(void *actor, const char *name, kc_fx_handle *handle);
// the same, then place the instance at pos (game units)
KC_API bool kc_effect_emit_at(void *actor, const float pos[3], const char *name, kc_fx_handle *handle);
// position and scale of an emitted instance; false if the handle is none
KC_API bool kc_effect_move(kc_fx_handle *handle, const float pos[3], const float scale[3]);
// row-major 3x4 transform (12 floats) and scale
KC_API bool kc_effect_matrix(kc_fx_handle *handle, const float mtx[12], const float scale[3]);
// fade an instance over frames: 0 kills it at once (and fades it by key with 0). Otherwise the game passes -1
// (its effect node's value), then frames, unchanged, to the link fade virtual. Link and container nodes forward
// the value to their children; an asset executor node ignores it: it moves its children back to the pool and
// stores -1.0 in its own float at +0x30. So the count is not a timer in this path.
KC_API void kc_effect_fade(kc_fx_handle *handle, int32_t frames);
// stop an instance at once
KC_API void kc_effect_kill(kc_fx_handle *handle);
// true while the handle's effect or sound is still playing; false once it ended or its slot went to another
KC_API bool kc_fx_alive(const kc_fx_handle *handle);
// set an s32 property by name on an actor's effects; false if the actor has no effect holder
KC_API bool kc_effect_prop(void *actor, const char *name, int32_t value);
// before each effect emit, the emits with link byte 0x19 & 0x8 set (see kc_emit_fn)
KC_API int kc_on_effect(kc_plugin *p, kc_emit_fn fn, void *user);

#ifdef __cplusplus
}
#endif
