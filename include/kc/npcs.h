#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// send the sage on the actor back to the shrine, as the game's unsummon message does; game thread
KC_API bool kc_sage_unsummon(void *actor);
// the sage type of the actor (0 none, 1 Zora, 2 Goron, 3 Gerudo, 4 Rito, 5 Zonau); game thread
KC_API int32_t kc_sage_type(void *actor);
typedef enum {
    KC_SAGE_WARP = 0,       // the sages warp to x, z, as the game's WarplSageFormation does
    KC_SAGE_WARP_SOUL = 1,  // the sage soul warps to x, z, as WarpSoulSageFormation does
    KC_SAGE_FOLLOW = 2,     // set (flag true) or clear the follow bit for value (0 to 31)
    KC_SAGE_BRAKE_AWAY = 3, // brake away the sage type value (0 to 5), as the game's BrakeAway does
} kc_sage_kind;

// the sage manager's formation value (+0xf50), the mode the game's formation query returns; false if there is no sage
// manager; game thread
KC_API bool kc_sage_slot(uint32_t *out);
// run a sage command; x and z are the warp position (warp kinds), value and flag as in kc_sage_kind; false for an
// unknown kind or a bad value; game thread
KC_API bool kc_sage_command(kc_sage_kind kind, float x, float z, uint32_t value, bool flag);
// summon a sage soul by its item name: SageSoul_Fire, SageSoul_Water, SageSoul_Wind, SageSoul_Electric, SageSoul_Soul,
// or the SageSoulPlus_ names; sets the GameData bool the game's summon sets; false for another name or when the
// GameData path is missing; game thread
KC_API bool kc_sage_summon(const char *name);
// mount the rider on the horse actor, as the game's ride node does: kind and seat are the node's values (kind 0 does
// nothing); false if the horse actor is gone or the mount was refused; game thread
KC_API bool kc_mount(void *rider, void *horse, uint32_t kind, uint32_t seat);
// kc_mount through the actor link of a spawn handle (kc_spawn_take fills it), with no link of its own; false when the
// link is empty or the mount was refused; game thread
KC_API bool kc_mount_spawned(void *rider, kc_handle *mount, uint32_t kind, uint32_t seat);
// dismount the rider; mode goes to the game as its low 32 bits, used when the rider state is 1; flag as the game's bool
// (1 in its own calls); false if the rider has no rider component; game thread
KC_API bool kc_dismount(void *rider, uint32_t mode, bool flag);
// The actor's behaviour state arbiter holds five current state ids (0..283). On the player, 71 is a ladder, 19 a dive,
// 94 a glide and 33 a fall.
#define KC_BSA_STATES 5
// the current state ids; false when the actor has no arbiter
KC_API bool kc_bsa_states(void *actor, uint32_t out[KC_BSA_STATES]);
// true when a current state carries flag bit (0..63); the game asks bit 22 for climbing
KC_API bool kc_bsa_flag(void *actor, uint32_t bit);
// the state of the rider in a seat of a ridable actor (a horse, a vehicle): 0 for an empty seat; 1 while the rider
// drives, the only state in which the game hands the stick to the ridden actor; game thread
KC_API int32_t kc_ride_state(void *ridable, int32_t seat);
// true while the rider sits on an actor that still exists; game thread
KC_API bool kc_riding(void *rider);
// send a rider's horse toward pos at gear 1..3, as the NPC ride move action does. Each order restarts the horse's move,
// so the game's action repeats it no more than every 10 frames; game thread
KC_API bool kc_ride_move(void *rider, const float pos[3], int32_t gear);
// a horse's speed in m/s at gear 1..4 (walk, trot, canter, gallop; 0 gives 0) in its row of HorseGearSpeeds, or of
// LargeHorseGearSpeeds for the large horses; 0 without a horse component; game thread
KC_API float kc_horse_gear_speed(void *horse, int32_t gear);
// the speed row a horse uses (0..4), -1 without a horse component; set moves it to another row
KC_API int32_t kc_horse_speed_row(void *horse);
KC_API bool kc_horse_speed_row_set(void *horse, int32_t row);
// register the horse actor as the player's horse (on) or clear it (off, only when the horse is the registered one);
// false if there is no horse registry or the actor is gone; game thread
KC_API bool kc_horse_register(void *horse, bool on);
// the registered horse's familiarity in *out (-1 when unknown or no horse is registered); false if there is no
// horse registry; game thread
KC_API bool kc_horse_familiarity(float *out);
// the affiliation type of the actor, one of the kc_affiliation_type values (the game's AffiliationType names in order);
// false if the actor has no affiliation component; game thread
KC_API bool kc_affiliation(void *actor, int32_t *out);
typedef enum {
    KC_AFFILIATION_NONE = 0,
    KC_AFFILIATION_ENEMY = 1,
    KC_AFFILIATION_ENEMY_ZONAU = 2,
    KC_AFFILIATION_PREDATOR = 3,
    KC_AFFILIATION_ENEMY_LIKE_LIKE = 4,
    KC_AFFILIATION_NEUTRAL = 5,
    KC_AFFILIATION_PLAYER = 6,
    KC_AFFILIATION_SAGE = 7,
    KC_AFFILIATION_FRIENDLY = 8,
    KC_AFFILIATION_DOMESTIC_ANIMAL = 9,
    KC_AFFILIATION_PLAYER_CREATED = 10,
    KC_AFFILIATION_ENEMY_ASSASSIN = 11,
} kc_affiliation_type;
// the HaveTalked flag of the actor in GameData, read as the game's query reads it; true when the key is missing. false
// if there is no GameData; game thread
KC_API bool kc_talked_get(void *actor, bool *talked);
// set the talked state of an NPC (bit 3 of its schedule flags) and write the GameData HaveTalked bool when the game's
// gates allow it, else the write waits for the game's schedule update; false if the actor has no AI schedule; game
// thread
KC_API bool kc_talked_set(void *actor, bool talked);

#ifdef __cplusplus
}
#endif
