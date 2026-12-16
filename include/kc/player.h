#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Player state: the name of the Main selector's current child, or NULL until the player's AI has run once.
// Game thread (player step).
KC_API const char *kc_player_state(void);
// from and to are state names (NULL when not known yet); runs on the AI thread that switches the state
typedef void (*kc_state_fn)(const char *from, const char *to, void *user);
KC_API int kc_on_player_state(kc_plugin *p, kc_state_fn fn, void *user);

// Stamina of player 1. Game thread (player step).
KC_API bool kc_stamina_add(float delta);
KC_API bool kc_stamina_set(float value);

// Weapon buff bit of an actor's weapon; false when it has no weapon. Game thread.
KC_API bool kc_buff_flag(void *actor, uint32_t bit);
// Temporarily disables the actor's buffs. Game thread.
KC_API bool kc_buff_disable(void *actor);

// Moves player 1 to a 3x4 row-major matrix (translation in m[3], m[7], m[11]). Game thread.
KC_API bool kc_player_warp(const float m[12]);

// Flurry rush (perfect dodge): runs on the player's AI thread when a rush starts (on) or ends (off).
typedef void (*kc_flurry_fn)(void *actor, bool on, void *user);
KC_API int kc_on_flurry(kc_plugin *p, kc_flurry_fn fn, void *user);
// true while the flurry rush's slow motion (reason 5) is on for the actor
KC_API bool kc_flurry_active(void *actor);
// Starts player 1's flurry rush: action verb 144 (JustAvoidAttack) in slot 0, the request the game's own
// JustAvoidAttack scheduler node sends. The player's main scheduler picks its child from that slot's verb.
// False when there is no player. Game thread.
KC_API bool kc_flurry_force(void);

// Slow motion for player 1 under a reason code (5 is the flurry rush).
// scale is the time scale (80.0 for the flurry rush). off ends it for any reason. Game thread.
KC_API bool kc_slow_motion(uint32_t reason, float scale, bool on);

// The restart point of player 1 (x, y, z) and its yaw in radians. Game thread.
KC_API bool kc_respawn_point(float out[3]);
KC_API bool kc_respawn_yaw(float *out);
// Body temperature of player 1; false while it is NaN. Game thread.
KC_API bool kc_player_temperature(float *out);
// Holds player 1's temperature at normal (on) or releases it (off): bit 35 of PlayerRef+0x28, set and cleared as the
// game's temperature-lock trigger nodes do. Game thread.
KC_API bool kc_player_temperature_lock(bool on);

#ifdef __cplusplus
}
#endif
