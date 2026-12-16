#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*kc_actor_fn)(void *actor, void *user);

typedef void (*kc_actor_reason_fn)(void *actor, uint32_t reason, void *user);
typedef void (*kc_damage_fn)(void *actor, int32_t before, int32_t after, void *attacker_link, void *user);

// a message as the game's Transceiver delivers it; payload is the game's block (the receiver owns it)
typedef struct {
    uint32_t sender;
    uint32_t type;
    uint32_t serial;
    uint32_t pad;
    void *payload;
} kc_game_message;
typedef void (*kc_game_message_fn)(void *receiver, const kc_game_message *m, bool reply, void *user);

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
// component slots (kc_component)
enum {
    KC_COMPONENT_DEATH = 34,
    KC_COMPONENT_HORSE = 67,
    KC_COMPONENT_LIFE = 72,
    KC_COMPONENT_PLAYER = 94,
    KC_COMPONENT_RIDABLE = 106,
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
// set the actor's life (and max) with the Life message and its set bit, which the actor's Life update applies; without
// the bit the update adds the life instead. Any other actor than the player has its life counter (and its max, and
// damage when it keeps one) set at once as well, with life clamped to 0..max. False without a Life component, or for a
// non-player whose counters are not made yet.
KC_API bool kc_life_set(void *actor, int32_t life, int32_t extra_life, int32_t break_life);
KC_API bool kc_life_set_max(void *actor, int32_t life, int32_t max_life, int32_t extra_life, int32_t break_life);
// queue the actor for deletion; reason is the game's delete reason (0 for a plain delete)
KC_API bool kc_delete(void *actor, uint32_t reason);
// request the actor's death, as OneShotDeathRequestDeath does; false if it cannot die
KC_API bool kc_kill(void *actor, uint32_t reason);
// put the actor away for reason 0..5, as the game puts away a horse left far behind (reason 2); the actor keeps the
// reason in its flags until the game acts on it. false when it already has that reason or the game refuses
KC_API bool kc_actor_put_away(void *actor, uint32_t reason);
// clear sleep reasons (a mask of the low 11 bits of the actor's flags; the game wakes a sage it calls with 1) and place
// the actor at pos, as the game's own wake does; false when the actor is in no state to wake
KC_API bool kc_actor_wake(void *actor, uint32_t reasons, const float pos[3]);

// zero it before its first spawn
typedef struct {
    uint8_t data[0x120] __attribute__((aligned(16)));
} kc_handle;

// create an actor through the game's actor creator; rot may be NULL, tag names who made it (may be NULL)
KC_API bool kc_spawn(const char *name, const float pos[3], const float rot[9], const char *tag, kc_handle *handle);
// the actor once the game has made it, else NULL
KC_API void *kc_spawned(kc_handle *handle);
// end a done request (kc_spawn_state gives KC_SPAWN_DONE); the actor stays, kc_delete removes it; nothing otherwise
KC_API void kc_release(kc_handle *handle);

// create parameters: string values by key, as the rider component gives the horse it makes its tack
// (EquipmentUser_Accessory2 = GameRomHorseReins_02). Zero the block before the first add. The game keeps the value
// strings by pointer and may read the block after kc_spawn_with returns: keep both until the spawn is done.
#define KC_SPAWN_PARAMS_MAX 4
typedef struct {
    uint8_t data[0x18 + KC_SPAWN_PARAMS_MAX * 0xc8] __attribute__((aligned(16)));
} kc_spawn_params;

// false when the block is full or the key has 128 characters or more
KC_API bool kc_spawn_params_add(kc_spawn_params *params, const char *key, const char *value);
// kc_spawn with create parameters
KC_API bool kc_spawn_with(const char *name, const float pos[3], const float rot[9], const char *tag, kc_spawn_params *params, kc_handle *handle);

// where a spawn request stands
enum {
    KC_SPAWN_NONE,     // no request: never made, or ended
    KC_SPAWN_PENDING,  // the game is making the actor
    KC_SPAWN_READY,    // made, waiting for kc_spawn_take
    KC_SPAWN_DONE,     // made; kc_release ends the request
    KC_SPAWN_FAILED,   // the game gave up
};
KC_API int32_t kc_spawn_state(const kc_handle *handle);
// take a ready actor into the handle, end the request and wake the actor so it starts to update; false in any other
// state
KC_API bool kc_spawn_take(kc_handle *handle);
// runs fn with the handle's actor under the game's lock; false when the handle has none
KC_API bool kc_with_spawned(kc_handle *handle, kc_actor_fn fn, void *user);

// calls fn for every live actor, under the registry lock: fn must not call the registry functions in this section
// or kc_actor_find
KC_API void kc_actor_each(kc_actor_fn fn, void *user);
// the first actor with this pack name and instance name ("" or NULL: any instance); valid until the frame ends
KC_API void *kc_actor_find(const char *name, const char *instance);
// the actor behind a game link, NULL if the link is empty
KC_API void *kc_actor_from_link(void *link);
// pack name (actor+0x18), "" for NULL
KC_API const char *kc_actor_name(void *actor);
// instance name, NULL for NULL
KC_API const char *kc_actor_instance_name(void *actor);
// fn gets every live actor with the tag, under the registry lock; returns how many
KC_API uint32_t kc_actor_find_tag(const char *tag, kc_actor_fn fn, void *user);
// fn gets every live actor whose position (actor+0x2b4) is within radius of pos, under the registry lock; returns
// how many
KC_API uint32_t kc_actor_near(const float pos[3], float radius, kc_actor_fn fn, void *user);
// the ActorInfo name for an actor name's hash (kc_flag_hash of the name), NULL when the table has none
KC_API const char *kc_actor_info_by_hash(uint32_t hash);

// warps the actor to the 3x4 row-major matrix m (translation in m[3], m[7], m[11]); game thread
KC_API bool kc_actor_transform_set(void *actor, const float m[12]);
// moves the actor to m the way a move does: its physics keeps its state instead of being reset as on a warp, so its
// cloth stays settled when called each frame; game thread
KC_API bool kc_actor_move_to(void *actor, const float m[12]);
// the actor's scale, from actor+0x2e4
KC_API bool kc_actor_scale(void *actor, float out[3]);
// sets the actor's scale and tells its components
KC_API bool kc_actor_scale_set(void *actor, const float scale[3]);
// the actor's model is shown (true) or hidden (false), the game's IsVisible bit at actor+0x444
KC_API bool kc_actor_show(void *actor, bool on);
// detaches the actor from what it is attached to; false unless the attachment is on (state 4)
KC_API bool kc_actor_detach(void *actor);
// puts the valid ActorLink (an input: the actor to add) into the holder under key; true when the game accepts it
KC_API bool kc_holder_connect(void *actor, const char *key, void *link);

// the LOD model-only forbid flag (bit 0x10000 of the LOD component at +0x5c)
KC_API bool kc_lod_forbid_model_only(void *actor, bool on);
// the LOD hold bit k (0..28): on sets bit k+3 of the LOD component's +0x90 word (the game's counter), off clears it
// atomically
KC_API bool kc_lod_hold(void *actor, uint32_t k, bool on);

// The pause flags, as the game's pause-mask node (OneShotGenericActorPushPauseMask) builds them from its inputs.
// The game's own push sites also pass 0x1, 0x2, 0x100 and 0x10000, which the node never sets.
enum {
    KC_PAUSE_PRE_CALC = 0x4,
    KC_PAUSE_POST_CALC = 0x8,
    KC_PAUSE_POST_SENSOR = 0x10,
    KC_PAUSE_FRAME_END_CALC = 0x20,
    KC_PAUSE_AI = 0x80,
    KC_PAUSE_PHYSICS = 0x200,
    KC_PAUSE_XLINK = 0x400,
    KC_PAUSE_CLOTH = 0x800,
    KC_PAUSE_CLOTH_CALC = 0x1000,
    KC_PAUSE_HELPER_BONE = 0x8000,
    KC_PAUSE_AS = 0x40000,
};

// pushes (on) or erases (off) a pause mask named by its hash; flags (KC_PAUSE_*) go into the pause record (+0x1c) as
// given. Erase is false when the mask is absent. Named masks: "Capture" 0xfb099909, "ResetGimmick" 0xa3895d9f,
// "RelocateObstacleMgr" 0xe5f7d5a9. Other masks are ids only, e.g. 0x63b5147 (the calc's own mask), 0xb46dfd9d,
// 0x248e9a85. A push and a successful erase set actor+0x440 bit 0x1000, and nothing in the image clears it.
KC_API bool kc_actor_pause_mask(void *actor, const char *mask, uint32_t flags, bool on);

// each message the Transceiver delivers, before the receiver's handler; receiver is the game's receiver object
KC_API int kc_on_message(kc_plugin *p, kc_game_message_fn fn, void *user);

// Sends a payload-less message from the actor's Transceiver to transceiver id to; returns the serial, -1 when to is -1.
// A full queue drops it.
KC_API int32_t kc_message_send(void *from, uint32_t to, uint32_t type);
// As kc_message_send with a copy of data as the payload. The copy lives in the Transceiver's frame heap, which nothing
// frees (it resets when the queue is empty). It has no vtable, so send it only to a receiver that reads raw bytes.
KC_API int32_t kc_message_send_block(void *from, uint32_t to, uint32_t type, const void *data, uint32_t size);

// Message types the game sends as constants (most send sites take the type from their caller or node data):
// 0x08e50000, 0x08e50002 and 0x08e50003 (the velocity setter), 0x20510006, 0x2051000b, 0x20510011, 0x2ca80000,
// 0x2ca80001, 0x565c0000, 0x69060000, 0x55540000, 0x79b80000 and 0x22d90000

#ifdef __cplusplus
}
#endif
