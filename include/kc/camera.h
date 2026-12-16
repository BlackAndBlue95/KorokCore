#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Angles are in degrees. The player's game camera is read and written from the game thread, on the frame job or in a
// player step.

// the eye, target and up vectors and the vertical field of view of the view the game draws (the render camera). The
// game writes it only in the camera manager's copy, so it changes when that calc runs and holds between runs. false
// before the manager has run.
KC_API bool kc_camera(float eye[3], float target[3], float up[3], float *fovy);

// whether the sphere (pos, radius) touches the view the game draws
KC_API bool kc_in_view(const float pos[3], float radius);

// the drawn view's normalised device coordinates of pos: x and y in -1 to 1 across the view, z the distance ahead.
// aspect is the view's width over its height; false when pos is behind the camera
KC_API bool kc_world_to_ndc(const float pos[3], float aspect, float out[3]);

// the lock-on marker's projection of pos into layout units: out[0] and out[1] are x and y from the centre of the
// 1920 by 1080 layout canvas (x right, y up, the units of a pane translate). Runs the game's projection, so it reads
// the camera the layout draws with. false when pos is behind the camera
KC_API bool kc_world_to_screen(const float pos[3], float out[2]);

// hold the camera at eye, target, up and fovy in the camera manager, after its own view update and before the copy to
// the render camera, every frame until kc_camera_release
KC_API bool kc_camera_set(const float eye[3], const float target[3], const float up[3], float fovy);
// give the camera back to the game
KC_API void kc_camera_release(void);

// the camera mode the switcher uses (an AINB PlayerCamera mode value, e.g. 50 = Normal); mode < 0 is refused.
// Kept while a plugin sets it every frame; the game's own choice returns once it stops.
KC_API bool kc_camera_mode(int32_t mode);

// a camera shake request, as the game's shake node fills it
typedef struct {
    int32_t apply_type;
    uint32_t from_event;   // nonzero when the shake comes from an event
    uint32_t reserved;
    float y_dir[3];
    float pos[3];
    float impact_range;
    float power;
    int32_t loop_end_count;
    int32_t pattern;
    uint8_t enduring;
    uint8_t dis_attenuation;
    uint8_t rumble_controller;
} kc_camera_shake_request;

// start a camera shake; returns its handle for kc_camera_shake_stop, or -1 when the game refuses it
KC_API int32_t kc_camera_shake(const kc_camera_shake_request *req);
// stop a camera shake by the handle the game returned for it, fading over fade seconds (0 stops it now)
KC_API bool kc_camera_shake_stop(int32_t handle, float fade);

// The calls below run the game's own camera node updates on a stand-in node for the player.
// the camera target: eye, target and fovy. up is the up vector, or NULL to derive it from eye and target
KC_API bool kc_camera_target(const float eye[3], const float target[3], const float up[3], float fovy);
// the near and far clip planes; each is set only when its enable flag is nonzero
KC_API bool kc_camera_near_far(int32_t near_on, float near_dist, int32_t far_on, float far_dist);

// depth of field: distance and blur in the game's units, f-number, the requester type, near enables near blur,
// final_blur adds the second pass and primary_apply scales the blur for requester type 3
typedef struct {
    float distance;
    float f_number;
    float blur;
    uint32_t requester;
    uint8_t near;
    uint8_t final_blur;
    uint8_t primary_apply;
} kc_camera_dof_params;

KC_API bool kc_camera_dof(const kc_camera_dof_params *p);
// coc depth of field: the five float params in node order (+0x20, +0x28, +0x30, +0x38, +0x40) and the requester type
KC_API bool kc_camera_cocdof(const float params[5], uint32_t requester);

// the default projection: near and far clip distances and vertical fov. The game's own projection block is set for
// one run of its node and put back. false when the player camera or the block is missing, or the block's gate
// refuses it
typedef struct {
    float near_dist;
    float far_dist;
    float fovy;
} kc_projection;

KC_API bool kc_default_projection(const kc_projection *p);

// ExecuteCameraMoveToTargetPos, as its update reads and writes the node. status bits 30 and 31 are 3 when the move is
// done. Input ports are bound as pointers in the slots from 0x178 on (each points at the value; vectors are tagged in
// the low two bits). at and pos are the update's working vectors. The outputs are the pointer slots At, Pos, Up and
// AtTargetActor.
typedef struct {
    uint8_t head[0x18];
    uint32_t status;
    uint8_t pad_1c[0x8];
    float cache_a[3];
    float cache_b[3];
    uint8_t pad_3c[0x4];
    float cache_c[3];
    int32_t pos_vector_set_type;                 // 0x4c, from the PosVectorSetType port
    int32_t at_vector_set_type;                  // 0x50, from the AtVectorSetType port
    uint8_t pad_54[0xa0];
    float at[3];                                 // 0xf4
    float pos[3];                                // 0x100
    uint8_t cached_ref[0x8];                     // 0x10c, tagged pointer to the cached vector (set by the start step)
    int32_t cached_ref_type;                     // 0x114
    uint8_t pad_118[0x18];
    uint8_t flag;                                // 0x130
    uint8_t pad_131[0x7];
    uint8_t actor1_name[0x10];                   // 0x138, ActorName object
    uint8_t actor1_instance_name[0x10];          // 0x148, InstanceName object
    uint8_t actor2_name[0x10];                   // 0x158
    uint8_t actor2_instance_name[0x10];          // 0x168
    void *pos_vector_set_type_port;              // 0x178
    void *ignore_pos_vector_ref_rot_port;        // 0x180, bool
    void *pos_vector_ref_pos_once_port;          // 0x188, bool
    void *pos_vector_port;                       // 0x190, vec3
    void *at_vector_set_type_port;               // 0x198
    void *ignore_at_vector_ref_rot_port;         // 0x1a0, bool
    void *at_vector_ref_pos_once_port;           // 0x1a8, bool
    void *at_vector_port;                        // 0x1b0, vec3
    void *lerp_rate_port;                        // 0x1b8, float
    void *move_to_target_pos_type_port;          // 0x1c0, int
    void *camera_collision_look_at_actor_port;   // 0x1c8, int
    void *lat_shift_range_port;                  // 0x1d0, float
    void *long_shift_range_port;                 // 0x1d8, float
    void *pos_out_port;                          // 0x1e0, vec3 output
    void *at_out_port;                           // 0x1e8, vec3 output
    void *up_out_port;                           // 0x1f0, vec3 output
    void *at_target_actor_out_port;              // 0x1f8, actor output
} kc_camera_move;

// a camera parameter entry by name ("Normal", "Bow", "Bow_Crouch" and the ones mods add) from the Params of the camera
// component of owner, the actor whose AI runs the camera nodes; NULL when missing
KC_API void *kc_camera_param(void *owner, const char *name);
// a chase entry's (Normal and the like) Fovy in degrees, from its own values or the entry it inherits from
KC_API float kc_camera_param_fovy(void *entry);

// each ExecuteCameraMoveToTargetPos update, before (after = 0) and after (after = 1) the game's own
typedef void (*kc_camera_param_fn)(kc_camera_move *node, int32_t after, void *user);
KC_API int kc_on_camera_param(kc_plugin *p, int order, kc_camera_param_fn fn, void *user);

#ifdef __cplusplus
}
#endif
