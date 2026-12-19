#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Where an actor creation came from. Creations inside other creations report the innermost tagged one.
typedef enum {
    KC_SPAWN_GENERIC,      // every create the tagged entries below do not cover
    KC_SPAWN_PLACEMENT,    // the Banc placement walk
    KC_SPAWN_DROP,         // a drop or chest item
    KC_SPAWN_EQUIPMENT,    // an equipment user's weapon or shield
    KC_SPAWN_ATTACHMENT,   // an attachment
    KC_SPAWN_CONNECTED,    // created and connected to another actor
} kc_spawn_source;

// name is rewritten in place (cap bytes); ctx is the game's create context. Return false to refuse the create.
typedef bool (*kc_spawn_fn)(char *name, uint32_t cap, const void *ctx, kc_spawn_source source, void *user);

// every actor creation, on the creating thread; filters run in registration order
KC_API int kc_filter_spawn(kc_plugin *p, int order, kc_spawn_fn fn, void *user);

typedef struct {
    void *life;           // the Life component that took the damage
    void *attacker_link;  // the game's link to the last attacker (kc_with_link)
} kc_damage_info;

// damage is the frame's total of both damage calculators, before the game's reduction record and the life clamps, and
// may be changed. Runs on the victim's Life update when that total is not zero, on the thread that updates it.
typedef void (*kc_damage_filter_fn)(void *victim, int32_t *damage, const kc_damage_info *info, void *user);

KC_API int kc_filter_damage(kc_plugin *p, int order, kc_damage_filter_fn fn, void *user);

// the command (a pointer the game reads, rewrite it to another AS command name) and rate of each AS command request,
// on the requesting thread. Return false to drop the request: the game's request then returns false, as it does
// for a command it does not play, and its callers do not read the result.
typedef bool (*kc_anim_filter_fn)(void *actor, const char **command, float *rate, void *user);

KC_API int kc_filter_anim(kc_plugin *p, int order, kc_anim_filter_fn fn, void *user);

// the ride rules the game reads from the rider's RiderParam, and the stick ride's tilt limit
typedef enum {
    KC_RIDE_BREAKABLE,         // IsConstraintsBreakable: the rider is tied on with a link that can break
    KC_RIDE_MESSAGE_GET_OFF,   // IsAutoGetOffByRidableMessage: a get-off message from the ridden actor ends the ride
    KC_RIDE_TILT_FAIL,         // the player's stick ride fails: the player tilted past the game's limit
} kc_ride_rule;

// value is the game's (or the previous filter's) answer; return the one to use. ridden is NULL when the rider's link
// to it is empty.
typedef bool (*kc_ride_filter_fn)(void *rider, void *ridden, kc_ride_rule rule, bool value, void *user);

// each time the game tests one of the rules, on the rider's update thread; filters run in order
KC_API int kc_filter_ride(kc_plugin *p, int order, kc_ride_filter_fn fn, void *user);

// a placement entry of a Banc Actors list, as the game parses it; the accessors below read and write it
typedef void (*kc_placement_fn)(void *entry, void *user);

// runs after the game parses each placement entry, before the entry is created
KC_API int kc_filter_placement(kc_plugin *p, int order, kc_placement_fn fn, void *user);
KC_API const char *kc_placement_name(void *entry);
KC_API uint64_t kc_placement_hash(void *entry);
// the name (up to 127 characters) is kept once and for good, shared by every entry given it; KC_EFULL once the
// 8 KB for names is used up (the entry keeps its name), KC_EARGS for a missing entry or name or a longer one
KC_API int kc_placement_set_name(void *entry, const char *name);
KC_API void kc_placement_set_hash(void *entry, uint64_t hash);

// the live actor whose instance id is a placement's Banc hash, NULL if none; game thread, and it walks the live actors,
// so not for every frame
KC_API void *kc_actor_find_hash(uint64_t hash);

// The cooked dish as the pouch add (sub_1a5f684) reads it, at the game's offsets. The effects list is the game's
// intrusive list: its head is the link at +0x20 (prev at +0x20, next at +0x28), and each entry has its name pointer
// at +0x00 (the string "None" for no effect), prev at +0x08 and next at +0x10. The entry is the link minus 8.
typedef struct {
    uint8_t reserved[8];         // +0x00, not read by the pouch add
    float life_recover;          // +0x08, the LifeRecover value (GameData key 0x515632a9), stored as an int
    uint32_t kind;               // +0x0c, index into the cooking table; kc_cook_name gives its actor name
    float level;                 // +0x10, the Level value (GameData key 0x195a67f5), stored as an int in the cook branch
    int32_t time;                // +0x14, the Time value (GameData key 0xaa1f82b8), stored in the cook branch
    uint8_t head_name[8];        // +0x18, the list head's name slot (unused)
    void *effects_prev;          // +0x20, the list head's prev link
    void *effects_next;          // +0x28, the first entry's link, or the head again when empty
} kc_dish;
typedef void (*kc_cook_fn)(void *pouch, kc_dish *dish, void *user);
// every cooked dish on its way into the pouch, before the game adds it; the dish may be changed
KC_API int kc_filter_cook(kc_plugin *p, int order, kc_cook_fn fn, void *user);
// the actor name of a cooking kind (0 to 71), NULL for any other kind
KC_API const char *kc_cook_name(uint32_t kind);

#ifdef __cplusplus
}
#endif
