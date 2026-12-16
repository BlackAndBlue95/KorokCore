#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Animation calls run on the game thread that updates the actor, in the frame you got the actor.
// an animation event of an AS slot: hold events report their start, trigger events each trigger
typedef void (*kc_anim_event_fn)(void *actor, uint32_t event, bool trigger, void *user);

// the AS object of the actor, NULL if it has none
KC_API void *kc_as_object(void *actor);
// the AS graph (named values), NULL if the actor has no AS
KC_API void *kc_as_graph(void *actor);

// the command playing on slot, NULL when there is none
KC_API const char *kc_as_command(void *actor, int32_t slot);
// the slot's current frame and clip length; false if the slot does not exist
KC_API bool kc_as_frame(void *actor, int32_t slot, float *out);
KC_API bool kc_as_length(void *actor, int32_t slot, float *out);
// set the frame of one slot, or of every slot when all_slots
KC_API bool kc_as_frame_set(void *actor, int32_t slot, float frame, bool all_slots);
// set the slot's playback rate
KC_API bool kc_as_rate_set(void *actor, int32_t slot, float rate);
// plays command (a string that stays valid) on the actor's AS; partial 0 is the default part
KC_API bool kc_as_play(void *actor, const char *command, uint32_t partial, float rate);

// AS graph values by name: get reads the value (a string is the graph's own pointer), set writes it;
// false if the graph has no value of that name and type
KC_API bool kc_graph_get_int(void *graph, const char *name, int32_t *out);
KC_API bool kc_graph_get_string(void *graph, const char *name, const char **out);
KC_API bool kc_graph_get_float(void *graph, const char *name, float *out);
KC_API bool kc_graph_get_bool(void *graph, const char *name, bool *out);
KC_API bool kc_graph_get_vec3(void *graph, const char *name, float out[3]);
KC_API bool kc_graph_set_int(void *graph, const char *name, int32_t value);
KC_API bool kc_graph_set_string(void *graph, const char *name, const char *value);
KC_API bool kc_graph_set_float(void *graph, const char *name, float value);
KC_API bool kc_graph_set_bool(void *graph, const char *name, bool value);
KC_API bool kc_graph_set_vec3(void *graph, const char *name, const float value[3]);

// the 3x4 row-major world matrix of a bone of the actor's model; false if the actor or the bone is missing
KC_API bool kc_bone_matrix(void *actor, const char *bone, float out[12]);

// each animation event: a hold type that turns on in a slot (once per rising edge), or a trigger record when a slot's
// gate rises. Runs on the actor's step thread. State is kept for 64 actors with 16 slots each; actors and slots past
// that are not reported.
KC_API int kc_on_anim_event(kc_plugin *p, kc_anim_event_fn fn, void *user);

// turns the actor's head towards target (game units) with its look IK; NULL target stops it
KC_API bool kc_look_at(void *actor, const float target[3]);
// moves the target of a look kc_look_at started, as the look node's own update does; nothing without an active look
KC_API bool kc_look_update(void *actor, const float target[3]);
// drives one of the actor's look IK controllers straight at target, past the look requests: key names it ("Head",
// "Waist" on the player); it is turned on when off. The actor's own look update can move it again, so call this after
// that update each frame. False when the actor has no controller under key.
KC_API bool kc_look_ik(void *actor, const char *key, const float target[3]);

#ifdef __cplusplus
}
#endif
