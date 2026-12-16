#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Perception calls run on the actor's update thread.
// Sense types: 0 to 5, the game's sense slots.
typedef void (*kc_perceived_fn)(void *entry, void *user);
// calls fn for each entry the actor perceives through sense, after the game's filter. entry holds the target's
// perception id at +0x64 (kc_perceived_target). Returns how many it called, -1 for a bad sense or actor.
KC_API int32_t kc_perceived(void *actor, uint32_t sense, kc_perceived_fn fn, void *user);
// the perception id of a perceived entry
KC_API uint32_t kc_perceived_target(void *entry);
// scale a sense's range (sight, hearing) by scale, 0 or more
KC_API bool kc_sense_scale(void *actor, uint32_t sense, float scale);
// whether the actor can perceive others
KC_API bool kc_perceive_enable(void *actor, bool on);
// whether others can perceive the actor
KC_API bool kc_emit_enable(void *actor, bool on);
// make a noise at level from the actor. loud and high_frequency set the noise's flags; target_id is the
// perception id of its source (0xffffffff for none); last_pos is where the source was.
KC_API bool kc_noise(void *actor, float level, bool loud, bool high_frequency, uint32_t target_id, const float last_pos[3]);
// emit terror at level within radius metres, of emit type (0..31), offset from the actor
KC_API bool kc_terror(void *actor, float level, int32_t emit_type, float radius, const float offset[3]);
// set target slot (0..17) to target as a perceived target, with the game's param and sense type. False without a
// target ref. kc_target_reset and kc_target_clear (combat.h) clear slots.
KC_API bool kc_target_perceive(void *actor, int32_t slot, void *target, uint8_t param, uint32_t sense);
// turn the actor's attention prompt for one do action on or off, for one player user (0..7); do_action is below 0x40
KC_API bool kc_attention(void *actor, uint32_t do_action, uint32_t user, bool on);
// turn the actor's whole attention sender on or off
KC_API bool kc_attention_sender(void *actor, bool on);
// reserve a do action on the player's receiver from a sender link
KC_API bool kc_attention_reserve(void *actor, uint32_t do_action, void *sender_link);

// A spot to flee to: the game's flee query from the actor's position, away from `from`, within radius metres.
// False when the query finds no spot, and out is then left as it was.
KC_API bool kc_eqs_flee(void *actor, const float from[3], float radius, float out[3]);

// the player pressed the do-action button; flag is the game's (1 sends the message, 0 does not). Runs before the game.
typedef void (*kc_prompt_fn)(void *player, uint32_t flag, void *user);
KC_API int kc_on_prompt_accept(kc_plugin *p, kc_prompt_fn fn, void *user);

#ifdef __cplusplus
}
#endif
