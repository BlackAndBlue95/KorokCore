#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Special powers, in the order of the game's GameData enum (the value the ability wheel stores).
typedef enum {
    KC_ABILITY_NONE,
    KC_ABILITY_ULTRAHAND,
    KC_ABILITY_ONE_TOUCH_BOND,
    KC_ABILITY_CEILING_CLIPPER,
    KC_ABILITY_REVERSE_RECORDER,
    KC_ABILITY_AUTOBUILDER,
    KC_ABILITY_SHEIKAH_CAMERA,
    KC_ABILITY_MAP,
    KC_ABILITY_AMIIBO,
} kc_ability;

// ability_state bits
enum {
    KC_ABILITY_STATE_GRABBED = 0x1,
    KC_ABILITY_STATE_MANIPULATED = 0x2,
    KC_ABILITY_STATE_REWINDING = 0x4,
    KC_ABILITY_STATE_REWOUND = 0x8,
};

// the special power selector switches to an ability (on) or away from it (off); runs on the AI thread
typedef void (*kc_ability_fn)(kc_ability kind, bool on, void *actor, void *user);
KC_API int kc_on_ability(kc_plugin *p, kc_ability_fn fn, void *user);

// The power the player chose on the ability wheel (KC_ABILITY_NONE when the game has no choice yet). Game thread.
KC_API kc_ability kc_ability_selected(void);
// Stores power as the chosen one, so the next L press uses it. false for an unknown power. Game thread.
KC_API bool kc_ability_select(kc_ability power);
// Selects power, then presses L for one frame, which uses the selected power. One frame is the shortest tap; the
// ability wheel opens only after L has been held past 6.0 GameFrameStepRate units. Game thread.
KC_API bool kc_ability_start(kc_ability power);

// Ultrahand grab, Autobuild manipulation and Recall state of an actor, and whether Recall is rewinding it. Game thread.
KC_API bool kc_ability_grabbed(void *actor);
KC_API bool kc_ability_manipulated(void *actor);
KC_API bool kc_ability_rewinding(void *actor);
KC_API bool kc_rewound(void *actor);
// the KC_ABILITY_STATE_ bits of the four above
KC_API uint32_t kc_ability_state(void *actor);

// Forbids (on) or allows (off) every special power on the actor. Game thread.
KC_API bool kc_ability_forbid(void *actor, bool on);

// Integrator (the thing an Ultrahand throw lands on): fire it, or ignore it. The actor is the one holding it. Game
// thread.
KC_API bool kc_integrator_fire(void *actor);
KC_API bool kc_integrator_ignore(void *actor);

// true while the actor is combined: its own combined-self test, or the manipulation test of its special power receiver.
// Game thread.
KC_API bool kc_combined(void *actor);

// Marks the actor as a special power user. Game thread.
KC_API bool kc_special_power_user(void *actor, bool on);

// Bonds the actor to other: self_id and other_id are the bond slots on each side, pos the bond point (in other's
// frame). The game's connect node passes two 3x4 row-major matrices to the bond: identity for the actor side (no offset
// from its bond slot pose) and a translation to pos for the other side. Both are offsets applied to each side's own
// slot pose, not world matrices. The bond transform blends the two results with weights read at +0x130 of each slot (-1
// when its flags skip it). Returns false when the actor has no receiver or bond owner, the slot is not ready, or other
// or pos is missing. Game thread.
KC_API bool kc_bond_create(void *actor, void *other, uint32_t self_id, uint32_t other_id, const float pos[3]);
// breaks every bond of the actor
KC_API bool kc_bond_remove_all(void *actor);

// Turns a Zonai device attachment slot on (on) or off (off); slot is 0..7. Game thread.
KC_API bool kc_attachment_on(void *actor, uint32_t slot, bool on);
// runs once per completed fused attachment, after its state is set to complete (attach is the attachment component,
// actor its owner). Game thread.
typedef void (*kc_attach_fn)(void *attach, void *actor, void *user);
KC_API int kc_on_attach_complete(kc_plugin *p, kc_attach_fn fn, void *user);

// Ascend (the ceiling clipper) starts (on) or ends (off) for an actor; runs on the AI thread
typedef void (*kc_ascend_fn)(void *actor, bool on, void *user);
KC_API int kc_on_ascend(kc_plugin *p, kc_ascend_fn fn, void *user);

// Zonai energy: the value is set through the game's energy request. Game thread.
KC_API bool kc_energy_set(float value);
// the battery capacity (GameData float, 1000 per cell, 3000 by default)
KC_API bool kc_energy_capacity(float *out);
KC_API bool kc_energy_capacity_set(float value);
// refills the energy gauge to capacity; kc_energy_fill_forbid blocks that refill (on) or allows it (off)
KC_API bool kc_energy_fill(void);
KC_API bool kc_energy_fill_forbid(bool on);

#ifdef __cplusplus
}
#endif
