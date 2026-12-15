#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*kc_actor_fn)(void *actor, void *user);

typedef void (*kc_actor_reason_fn)(void *actor, uint32_t reason, void *user);
typedef void (*kc_damage_fn)(void *actor, int32_t before, int32_t after, void *attacker_link, void *user);

// Actor events run on the thread doing the work, which is often a worker.
// an actor has finished initialising
KC_API int kc_on_actor_created(kc_plugin *p, kc_actor_fn fn, void *user);
// an actor has been queued for deletion; it stays valid until the game deletes it
KC_API int kc_on_actor_deleting(kc_plugin *p, kc_actor_reason_fn fn, void *user);
// an actor's life went down in its Life update; attacker_link is the game's link to the last attacker (kc_with_link)
KC_API int kc_on_damage(kc_plugin *p, kc_damage_fn fn, void *user);
// each death request for an actor; reason is the request's hash
KC_API int kc_on_death(kc_plugin *p, kc_actor_reason_fn fn, void *user);

// runs fn with the actor behind one of the game's actor links, under the game's lock; false if the link is empty
KC_API bool kc_with_link(void *link, kc_actor_fn fn, void *user);

KC_API bool kc_has_tag(void *actor, const char *tag);
// runs fn with the actor the rider (the player) sits on, under the game's lock
KC_API void kc_with_ridden(void *rider, kc_actor_fn fn, void *user);
// AS graph values by name; false if the graph has no such value
KC_API bool kc_graph_set_bool(void *graph, const char *name, bool value);
KC_API bool kc_graph_set_float(void *graph, const char *name, float value);

// component slots (kc_component)
enum {
    KC_COMPONENT_DEATH = 34,
    KC_COMPONENT_LIFE = 72,
    KC_COMPONENT_PLAYER = 94,
    KC_COMPONENT_RIDER = 107,
    KC_COMPONENT_SENSOR_HIT = 110,
};

// Actors are only safe to use on the thread and in the frame where you got them, unless you hold them some other way.
// the player actor, from the latest player step; NULL during loads
KC_API void *kc_player_actor(void);
KC_API bool kc_actor_pos(void *actor, float out[3]);
// row-major 3x3
KC_API bool kc_actor_rot(void *actor, float out[9]);
// the actor's component in slot index (0..144), NULL if it has none
KC_API void *kc_component(void *actor, uint32_t index);

KC_API bool kc_life_get(void *actor, int32_t *out);
// as the game's OneShotSetLife and OneShotSetLifeAndMaxLife nodes send it; the actor's Life update applies it
KC_API bool kc_life_set(void *actor, int32_t life, int32_t extra_life, int32_t break_life);
KC_API bool kc_life_set_max(void *actor, int32_t life, int32_t max_life, int32_t extra_life, int32_t break_life);
// queue the actor for deletion; reason is the game's delete reason (0 for a plain delete)
KC_API bool kc_delete(void *actor, uint32_t reason);
// request the actor's death, as OneShotDeathRequestDeath does; false if it cannot die
KC_API bool kc_kill(void *actor, uint32_t reason);

// zero it before its first spawn; the game fills it in
typedef struct {
    uint8_t data[0x120] __attribute__((aligned(16)));
} kc_handle;

// create an actor through the game's actor creator; rot may be NULL, tag names who made it (may be NULL)
KC_API bool kc_spawn(const char *name, const float pos[3], const float rot[9], const char *tag, kc_handle *handle);
// the actor once the game has made it, else NULL
KC_API void *kc_spawned(kc_handle *handle);
// let go of the actor (the game deletes it)
KC_API void kc_release(kc_handle *handle);

#ifdef __cplusplus
}
#endif
