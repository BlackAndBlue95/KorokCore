#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Collision layers: the entity layers of PhiveConfig's LayerEntityCollection, in index order.
enum {
    KC_LAYER_OBJECT,
    KC_LAYER_SMALL_OBJECT,
    KC_LAYER_GROUND_OBJECT,
    KC_LAYER_PLAYER,
    KC_LAYER_FRIENDLY,
    KC_LAYER_CHARACTER,
    KC_LAYER_HUGE_CHARACTER,
    KC_LAYER_WATER,
    KC_LAYER_GROUND_HIGH_RES,
    KC_LAYER_GROUND_HIGH_RES_SMOOTH,
    KC_LAYER_GROUND_HIGH_RES_ROUGH,
    KC_LAYER_GROUND_STATIC_TREE,
    KC_LAYER_HIT_ONLY_GROUND,
    KC_LAYER_CHARACTER_SIGHT,
    KC_LAYER_CAMERA_SIGHT,
    KC_LAYER_CAMERA_BODY,
    KC_LAYER_NO_HIT,
    KC_LAYER_CUSTOM_RECEIVER,
    KC_LAYER_FLUID,
    KC_LAYER_ULTRA_HAND_BLOCKER,
    KC_LAYER_SMOKE,
    KC_LAYER_GAS,
    KC_LAYER_TAR,
    KC_LAYER_LOW_TREE,
    KC_LAYER_IK,
    KC_LAYER_RIDDEN_RAUMI_GOLEM,
    KC_LAYER_COUNT,
};

// Physics calls run on the actor's update thread, unless a comment says otherwise.
// the actor's main rigid body: its character body, or a prop's first named body; NULL when it has none
KC_API void *kc_body(void *actor);
// linear velocity of the actor's controller in m/s, or of its body when it has no controller
KC_API bool kc_body_velocity(void *actor, float out[3]);
// set the body's linear velocity in m/s; false for a NaN or a missing body
KC_API bool kc_body_velocity_set(void *actor, const float vel[3]);
// set the body's angular velocity in rad/s
KC_API bool kc_body_angular_velocity_set(void *actor, const float vel[3]);
// the body's current angular velocity in rad/s, read the way the game's setter does; false without a body
KC_API bool kc_body_angular_velocity(void *actor, float out[3]);
// the body's row-major 3x4 matrix, read as the game's rail move reads it; false without a body
KC_API bool kc_body_matrix(void *actor, float out[12]);
// the body's own linear velocity in m/s (kc_body_velocity gives the controller's), read as the game's velocity setter
// reads it; false without a body
KC_API bool kc_body_linear_velocity(void *actor, float out[3]);
// the character controller's row-major 3x4 matrix, as the player's AI nodes read it; false without a controller
KC_API bool kc_controller_matrix(void *actor, float out[12]);
// turns the character toward target on the ground plane, at most rate degrees a second, through the facing its controller
// takes as the game's turn nodes set it; true once it faces target. False without a controller.
KC_API bool kc_controller_turn_to(void *actor, const float target[3], float rate);
// add impulse / mass to the actor's velocity (kg m/s): its controller's, or its rigid body's without one
KC_API bool kc_body_impulse(void *actor, const float impulse[3]);
// the controller's mass in kg, or the rigid body's without one
KC_API bool kc_body_mass(void *actor, float *out);
// set the body's mass scale for alias and priority, as the game's physics nodes do; false without a physics object
KC_API bool kc_body_mass_set(void *actor, int32_t alias, int32_t priority, float scale);
// set the character controller's gravity scale; 1 is normal. false without a controller
KC_API bool kc_body_gravity_set(void *actor, float scale);
// set the body's motion type, 1 or 2 (the game's two values)
KC_API bool kc_body_motion_set(void *actor, int32_t mode);
// the body's layer (0..25), -1 when it has none
KC_API int32_t kc_body_layer(void *actor);
// move the body to a layer; the game ignores a request for KC_LAYER_WATER, and a request for the current layer does
// nothing
KC_API bool kc_body_layer_set(void *actor, int32_t layer);
// the collision mask of a layer index, from the game's table; false past the table
KC_API bool kc_layer_mask(int32_t index, uint32_t *out);
// set the body's collision mask: bit n collides with layer n
KC_API bool kc_body_mask_set(void *actor, uint32_t mask);
// set the body's collision mask to the table's mask for a layer index; false past the table
KC_API bool kc_body_mask_index_set(void *actor, int32_t index);

// Ray cast from `from` to `to` against layer (0..25); the game's own probes cast on KC_LAYER_PLAYER. ignore is an
// actor whose own collision the ray passes through, or NULL; an actor without collision counts as NULL. filter indexes
// the game's filter list (the kc_layer_mask table): its probes pass 0x25 (HitOnlyGroundAndObjectWithoutSmallObject)
// or 0x26 (HitOnlyGroundAndObjectAndWater). fraction (may be NULL) gets the hit distance along the ray, 0..1. False
// without a hit or with a filter past the table.
KC_API bool kc_raycast(const float from[3], const float to[3], int32_t layer, void *ignore, uint32_t filter, float *fraction);
// kc_raycast with the query's radius given; kc_raycast uses 0.1. The game raises it to its own minimum and caps it at
// 2000.
KC_API bool kc_sweep(const float from[3], const float to[3], float radius, int32_t layer, void *ignore, uint32_t filter, float *fraction);
// Sphere cast of radius from `from` to `to` against layer and sub layer (0..25), with the game's HitAll filter. hit
// gets the first hit point. False without a hit.
KC_API bool kc_shape_cast(const float from[3], const float to[3], float radius, int32_t layer, int32_t sub_layer, float hit[3]);
// Shape cast with a game shape object (the game's own shape pointer, not a sphere). Same results as kc_shape_cast. The
// query's record flag (+0x5c) stays clear: only the game's own sweep node sets it, and it does not run through this
// cast.
KC_API bool kc_shape_cast_custom(const float from[3], const float to[3], const void *shape, float radius, int32_t layer, int32_t sub_layer, float hit[3]);

typedef struct {
    float velocity[3];
    bool in_water;
    void *ground_body; // the rigid body the controller stands on; NULL when none
} kc_cct_status;

// the controller's velocity and water flag; false without a controller
KC_API bool kc_cct_state(void *actor, kc_cct_status *out);
// the water depth at the controller in metres; false when it is not in water or the game holds no depth for it
KC_API bool kc_water_depth(void *actor, float *out);

// start (on) or end a ragdoll; param is the RagdollReactionParam name for on. False without a ragdoll component.
KC_API bool kc_ragdoll(void *actor, bool on, const char *param);
// the controller's water object: enable turns floating on, keep_calculating keeps it running. False without a water
// object.
KC_API bool kc_buoyancy(void *actor, bool enable, bool keep_calculating);
// drive a body to the next 3x4 transform over one step; the game derives its linear and angular velocities
KC_API bool kc_rail_move(void *body, const float next[12]);

// One contact of an actor's body: the body it touches and that body's actor. The game's contact entry holds
// only the other body and a flag byte, so there is no contact point or normal here.
typedef struct kc_actor_contact {
    void *other;          // the other body's actor, NULL when the body has none
    void *other_body;     // the other rigid body
    uint16_t body_flags;  // the other body's flag word (+0x4c)
    uint8_t entry_flags;  // the contact entry's flag byte (+0x8)
} kc_actor_contact;

typedef void (*kc_actor_contact_fn)(const kc_actor_contact *contact, void *user);
// Visits the contacts of the actor's rigid bodies, each named body of its physics component; a character controller's
// own body is not walked. Each body's contacts come from the game's own contact cursor: it skips an entry whose body
// flag bit 2 or entry flag bit 1 is set, and in a linked-list body it also needs body flag bit 7. Actor thread.
// False when the actor has no physics component.
KC_API bool kc_actor_contacts(void *actor, kc_actor_contact_fn fn, void *user);

#ifdef __cplusplus
}
#endif
