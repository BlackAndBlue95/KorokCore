#pragma once

#include "../kc.h"
#include "nodes.h"

#ifdef __cplusplus
extern "C" {
#endif

// the game's sensor-hit attack request, 0x28 bytes; type 0 does nothing
typedef struct {
    int32_t direction;
    int32_t type;
    int32_t extra_damage;
    float damage_rate;
    uint64_t attributes;
    uint16_t reserved;
    int32_t kind;
    uint8_t flag;
} kc_attack_req;

// owner is the shooter's actor, req the game's shot request (the shot id is the u32 at +0x1928)
typedef void (*kc_shot_fn)(void *owner, const void *req, void *user);
typedef void (*kc_attack_fn)(void *victim, const void *info, void *user);
typedef void (*kc_just_avoid_fn)(void *actor, uint32_t kind, void *attacker, void *user);
typedef void (*kc_frozen_fn)(void *actor, bool frozen, void *user);

// the game's 12-byte shot key (an id and a tag)
typedef struct {
    uint64_t id;
    uint32_t tag;
} kc_shot_key;

// set up the actor's own attack sensors from req, as the game's SensorHitSetupAttack node does; false if it has no
// sensor or req->type is 0
KC_API bool kc_attack(void *actor, const kc_attack_req *req);
// fire a shot from the actor's shooter, as the game's shooter node does; offset is the 3-float offset of the shot;
// false if no shooter
KC_API bool kc_attack_shot(void *actor, uint32_t type, const float offset[3], const kc_shot_key *key);
// a value the shot actor is made with, by the name its parameters use ("Obj_CannonBall_InitVel")
typedef struct {
    const char *name;
    kc_param_type type;   // KC_PARAM_FLOAT (value[0]) or KC_PARAM_VEC3
    float value[3];
} kc_shot_param;

#define KC_SHOT_PARAMS 32   // the most values one kc_shoot takes

// fire an actor by name from the actor's shooter at a world position, as the game's cannons do: the shooter reserves
// one made with params, and launches it once one is ready. The name has to be in the shooter's ShooterParam
// (ShootableActorSettings). The first call for a name usually makes it and returns false, so call again on later
// frames. False without a shooter, for a name it does not list, a bad param or more than KC_SHOT_PARAMS, and while
// none is ready.
KC_API bool kc_shoot(void *actor, const char *shootable, const float pos[3], const kc_shot_param *params, uint32_t count);
// each shot the game launches
KC_API int kc_on_shot(kc_plugin *p, kc_shot_fn fn, void *user);
// release a drawn bow at speed; false unless the player has a bow drawn
KC_API bool kc_bow_release(void *player, float speed);
// each time the game handles a hit on victim; info starts with the game's float pair
KC_API int kc_on_attack(kc_plugin *p, kc_attack_fn fn, void *user);
// start a hit stop for reason; false if that reason was already running
KC_API bool kc_hit_stop(uint32_t reason);

// light shock is a condition entry bit
KC_API bool kc_light_shock(void *actor);
// ask the game to heal the actor's light shock conditions
KC_API bool kc_light_shock_heal(void *actor);
// the actor has a frozen condition entry
KC_API bool kc_is_frozen(void *actor);
// called on each frozen change of an actor, checked once per frame (64 frozen actors at most); an actor removed while
// frozen gets no thaw call
KC_API int kc_on_frozen(kc_plugin *p, kc_frozen_fn fn, void *user);
// end the freeze on the actor's condition entries
KC_API bool kc_defrost(void *actor);

// the life of the actor linked by entry index in the actor's weak point list, with the game's second life value (rest);
// zeros if the entry has no actor, false for an index past the list
KC_API bool kc_weak_point_life(void *actor, uint32_t index, int32_t *life, int32_t *rest);
// set or clear weak point index (0 to 7) of the actor's life
KC_API bool kc_weak_point(void *actor, uint32_t index, bool on);

// each perfect dodge the game reads; attacker may be NULL
KC_API int kc_on_just_avoid(kc_plugin *p, kc_just_avoid_fn fn, void *user);
// add the actor to the game's perfect-dodge balance client; false if it has none
KC_API bool kc_just_avoid_add(void *actor);

// state of target slot (0 to 17; 2 is set); -1 if the actor has no target component or the slot is out of range
KC_API int32_t kc_target_info_state(void *actor, uint32_t slot);
// set target slot (0 to 17) to target, as the game's set-target node does (kc_target_perceive with param 0, sense 1)
KC_API bool kc_target_set(void *actor, uint32_t slot, void *target);
// reset one target slot (0 to 17)
KC_API bool kc_target_reset(void *actor, uint32_t slot);
// reset every target slot
KC_API bool kc_target_clear(void *actor);

// true while the actor's AI schedule is in battle; follows the game's redirects, so it can change a few frames late.
// Game thread only.
KC_API bool kc_in_battle(void *actor);

#ifdef __cplusplus
}
#endif
