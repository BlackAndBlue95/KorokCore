#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KC_VERSION 1
#ifndef KC_API
#define KC_API __attribute__((visibility("default")))
#endif

enum {
    KC_OK = 0,
    KC_EARGS = -1,
    KC_EFULL = -2,
    KC_ECLOSED = -3,
    KC_ECONFLICT = -4,
};

typedef struct kc_plugin kc_plugin;

typedef union {
    uint8_t b[16];
    uint32_t w[4];
    uint64_t d[2];
    float s[4];
    double f[2];
} kc_vreg;

// every register at a hooked instruction; writes go back to the game, sp is read-only
typedef struct {
    kc_vreg v[32];
    uint64_t x[31];
    uint64_t sp;
} kc_regs;

typedef void (*kc_regs_fn)(kc_regs *r, void *user);
typedef uintptr_t (*kc_branch_fn)(kc_regs *r, uintptr_t site, void *user);

// Register from exl_main. Registration closes when the game sets up its modules.
// order: lower runs first; equal orders run in registration order.

// NULL when this KorokCore is older than version, already has 16 plugins, or registration has closed
KC_API kc_plugin *kc_register(const char *name, uint32_t version);

// Hooks take main-relative offsets.
// replace the function at a function entry; *orig is set to whatever runs next (another plugin's hook or the game)
KC_API int kc_hook_func(kc_plugin *p, uintptr_t offset, int order, void *fn, void **orig);
// run fn before the instruction at offset, with every register
KC_API int kc_hook_inline(kc_plugin *p, uintptr_t offset, int order, kc_regs_fn fn, void *user);
// replace one instruction; fn returns the address to continue at (x17 does not survive)
KC_API int kc_hook_branch(kc_plugin *p, uintptr_t offset, kc_branch_fn fn, void *user);

KC_API uintptr_t kc_main(void);

KC_API void kc_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

typedef void (*kc_fn)(void *user);
typedef void (*kc_module_fn)(uint32_t index, void *user);

// once, after every game module has initialised
KC_API int kc_on_init(kc_plugin *p, kc_fn fn, void *user);
// each time the game finishes initialising module `index` (KorokCore's own index included)
KC_API int kc_on_module(kc_plugin *p, kc_module_fn fn, void *user);
// every full game frame (graph A), after input and before any actor; other modules may run at the same time
KC_API int kc_on_frame(kc_plugin *p, int order, kc_fn fn, void *user);

// game frames run
KC_API uint64_t kc_frame(void);

// the game's module list, KorokCore included; empty until the game builds it
KC_API uint32_t kc_module_count(void);
KC_API void *kc_module(uint32_t index);
KC_API void *kc_module_find(const char *name);

typedef struct {
    void *actor;
    void *graph;
    void *equipment;
    void *slots;
} kc_player;

typedef void (*kc_player_fn)(const kc_player *p, void *user);
typedef void (*kc_camera_fn)(void *camera, void *user);
typedef void (*kc_step_fn)(void *comp, void *ctx, void *user);

// each player step, on the player's update thread
KC_API int kc_on_player(kc_plugin *p, int order, kc_player_fn fn, void *user);
// each player camera update, before the game's own
KC_API int kc_on_camera(kc_plugin *p, int order, kc_camera_fn fn, void *user);
// after each actor's animation step; comp is the actor's +0x228 -> +0x50 -> +0x20 object
KC_API int kc_on_actor_step(kc_plugin *p, int order, kc_step_fn fn, void *user);

// player steps run
KC_API uint64_t kc_step(void);
// game seconds: player steps times their delta, so pause and slow motion hold or slow it
KC_API double kc_time(void);
// the latest player step's delta in 30 fps frames
KC_API float kc_step_delta(void);
// this thread's game delta in 30 fps frames (TotK's VFR)
KC_API float kc_delta(void);

// sead controller button bits
enum {
    KC_PAD_A = 0x1,
    KC_PAD_B = 0x2,
    KC_PAD_ZL = 0x4,
    KC_PAD_X = 0x8,
    KC_PAD_Y = 0x10,
    KC_PAD_ZR = 0x20,
    KC_PAD_RSTICK = 0x40,
    KC_PAD_LSTICK = 0x80,
    KC_PAD_L = 0x2000,
    KC_PAD_R = 0x4000,
};

typedef struct {
    uint32_t pressed;
    uint32_t released;
    uint32_t held;
    float left[2];
    float right[2];
} kc_pad;

typedef void (*kc_actor_fn)(void *actor, void *user);

// player 1's sead controller, NULL before the game has one
KC_API void *kc_controller(void);
KC_API bool kc_read_pad(kc_pad *out);

KC_API bool kc_has_tag(void *actor, const char *tag);
// runs fn with the actor the rider (the player) sits on, under the game's lock
KC_API void kc_with_ridden(void *rider, kc_actor_fn fn, void *user);
// AS graph values by name; false if the graph has no such value
KC_API bool kc_graph_set_bool(void *graph, const char *name, bool value);
KC_API bool kc_graph_set_float(void *graph, const char *name, float value);

// GameData flags by kc_flag_hash(name). index is the array element, or -1 for a plain flag.
// Everything returns false when the flag does not exist (or before the game has its flags).
// A set shows in gets from the next frame, when the game commits its writes.
KC_API uint32_t kc_flag_hash(const char *name);

KC_API bool kc_flag_get_bool(uint32_t hash, int index, bool *out);
KC_API bool kc_flag_get_int(uint32_t hash, int index, int32_t *out);
KC_API bool kc_flag_get_uint(uint32_t hash, int index, uint32_t *out);
KC_API bool kc_flag_get_float(uint32_t hash, int index, float *out);
// enum flags hold the hash of their value's name
KC_API bool kc_flag_get_enum(uint32_t hash, int index, uint32_t *out);
// the game's own copy of a String32 or String64 flag
KC_API bool kc_flag_get_string(uint32_t hash, int index, const char **out);
KC_API bool kc_flag_get_vec3(uint32_t hash, int index, float out[3]);

KC_API bool kc_flag_set_bool(uint32_t hash, int index, bool value);
KC_API bool kc_flag_set_int(uint32_t hash, int index, int32_t value);
KC_API bool kc_flag_set_uint(uint32_t hash, int index, uint32_t value);
KC_API bool kc_flag_set_float(uint32_t hash, int index, float value);
KC_API bool kc_flag_set_enum(uint32_t hash, int index, uint32_t value);
// String16, String32 or String64, whichever the flag is
KC_API bool kc_flag_set_string(uint32_t hash, int index, const char *value);
KC_API bool kc_flag_set_vec3(uint32_t hash, int index, const float value[3]);
KC_API bool kc_flag_add_int(uint32_t hash, int index, int32_t delta);
KC_API bool kc_flag_add_float(uint32_t hash, int index, float delta);

typedef enum {
    KC_FLAG_BOOL,
    KC_FLAG_INT,
    KC_FLAG_UINT,
    KC_FLAG_FLOAT,
    KC_FLAG_ENUM,
    KC_FLAG_STRING,
    KC_FLAG_VEC3,
} kc_flag_type;

typedef void (*kc_flag_fn)(uint32_t hash, int index, void *user);

// fn runs on the GameData job, once its frame's writes are in, whenever the flag holds a new value
KC_API int kc_flag_watch(kc_plugin *p, kc_flag_type type, uint32_t hash, int index, kc_flag_fn fn, void *user);

typedef void (*kc_slot_fn)(int slot, void *user);

// a new game's world state is set up (the Opening sequence)
KC_API int kc_on_new_game(kc_plugin *p, kc_fn fn, void *user);
// a save has loaded (title, retry or pause menu) and the world has taken its state
KC_API int kc_on_loaded(kc_plugin *p, kc_fn fn, void *user);
// on the GameData thread, before the game packs its flags for a save; flags set here miss this save
KC_API int kc_on_save(kc_plugin *p, kc_slot_fn fn, void *user);

typedef void (*kc_message_fn)(const char *sender, const void *data, uint32_t size, void *user);

// offer something (usually a table of functions) to other plugins under a name; one plugin per name
KC_API int kc_publish(kc_plugin *p, const char *name, void *iface);
// what was published under name, NULL if nothing; plugins may register in any order, so look from kc_on_init on
KC_API void *kc_find(const char *name);
// fn gets every kc_send to name, on the sender's thread
KC_API int kc_listen(kc_plugin *p, const char *name, kc_message_fn fn, void *user);
// returns how many listeners got it
KC_API int kc_send(kc_plugin *p, const char *name, const void *data, uint32_t size);

// run fn once on the frame job, before that frame's kc_on_frame callbacks; any thread may queue
KC_API int kc_task(kc_fn fn, void *user);

enum {
    KC_SCENE_LOAD_START,   // a map load begins (LoadBanc)
    KC_SCENE_LOADED,       // the world manager has finished loading it
    KC_SCENE_OPENED,       // the scenery opens to the player
};

typedef void (*kc_actor_reason_fn)(void *actor, uint32_t reason, void *user);
typedef void (*kc_damage_fn)(void *actor, int32_t before, int32_t after, void *attacker_link, void *user);
typedef void (*kc_scene_fn)(int what, void *user);
typedef void (*kc_screen_fn)(void *screen, int mode, void *user);
typedef void (*kc_item_fn)(const char *name, int32_t count, void *user);
typedef void (*kc_screen_update_fn)(void *screen, void *user);

// Actor events run on the thread doing the work, which is often a worker.
// an actor has finished initialising
KC_API int kc_on_actor_created(kc_plugin *p, kc_actor_fn fn, void *user);
// an actor has been queued for deletion; it stays valid until the game deletes it
KC_API int kc_on_actor_deleting(kc_plugin *p, kc_actor_reason_fn fn, void *user);
// an actor's life went down in its Life update; attacker_link is the game's link to the last attacker (kc_with_link)
KC_API int kc_on_damage(kc_plugin *p, kc_damage_fn fn, void *user);
// each death request for an actor; reason is the request's hash
KC_API int kc_on_death(kc_plugin *p, kc_actor_reason_fn fn, void *user);
KC_API int kc_on_scene(kc_plugin *p, kc_scene_fn fn, void *user);
// a screen's requested state rose (open) or fell (close); mode is the game's request
KC_API int kc_on_screen_open(kc_plugin *p, kc_screen_fn fn, void *user);
KC_API int kc_on_screen_close(kc_plugin *p, kc_screen_fn fn, void *user);
// after a screen's own update, each time the game updates it (screens that keep the base update, which is most)
KC_API int kc_on_screen_update(kc_plugin *p, kc_screen_update_fn fn, void *user);
// something asks the pouch to add count of an item (pickups, rewards, shops), on the asking thread, before the pouch has it
KC_API int kc_on_pouch_add(kc_plugin *p, kc_item_fn fn, void *user);

// runs fn with the actor behind one of the game's actor links, under the game's lock; false if the link is empty
KC_API bool kc_with_link(void *link, kc_actor_fn fn, void *user);

enum {
    KC_STICK_LEFT = 0x1,
    KC_STICK_RIGHT = 0x2,
};

// Claims hide input from the game (player 1's controller) from its next read on, until the plugin claims again.
// kc_read_pad still returns the real input. Claims from several plugins add up.
KC_API int kc_claim_buttons(kc_plugin *p, uint32_t mask);
KC_API int kc_claim_sticks(kc_plugin *p, uint32_t sticks);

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

// Save sections: a plugin's own bytes, kept in korokcore.sav beside every progress.sav the game writes (and
// TemporaryKorokCore.sav beside TemporaryGame.sav), committed with it, and handed back when that file loads.
#define KC_SAVE_MAX 0x20000   // the whole file
// on the game's save thread, while the game writes its file: fill buf with at most size bytes and return how many
typedef uint32_t (*kc_save_write_fn)(void *buf, uint32_t size, void *user);
// on the game thread when a load or a new game finishes, before kc_on_loaded and kc_on_new_game; data is NULL and
// size 0 after a new game or for a save made without the section. data is gone once read returns.
typedef void (*kc_save_read_fn)(const void *data, uint32_t size, void *user);
// one section per plugin, keyed by its name
KC_API int kc_save_section(kc_plugin *p, kc_save_write_fn write, kc_save_read_fn read, void *user);

// Pouch. These do what the game's OneShotAddOrRemovePouchContent node does, on the game thread like it.
// why the item comes or goes, as the node names it (it picks the game's messages and sounds)
typedef enum {
    KC_POUCH_PICKUP,
    KC_POUCH_MAKE,
    KC_POUCH_USE,
    KC_POUCH_PUT,
    KC_POUCH_BREAK,
    KC_POUCH_SELL,
    KC_POUCH_BUY,
    KC_POUCH_SCRAP,
    KC_POUCH_UPGRADE,
    KC_POUCH_EVENT,
    KC_POUCH_SCRIPT,
    KC_POUCH_SCRABUILD,
    KC_POUCH_AUTOBUILDER,
} kc_pouch_reason;

// add count of an item by actor name; returns its pouch index, or -1 if the game did not take it
KC_API int32_t kc_pouch_add(const char *name, int32_t count, kc_pouch_reason reason);
// add one weapon or shield with a modifier (the node's EffectType and EffectValue)
KC_API int32_t kc_pouch_add_effect(const char *name, kc_pouch_reason reason, int32_t effect_type, int32_t effect_value);
// false if the pouch holds fewer than count
KC_API bool kc_pouch_remove(const char *name, int32_t count, kc_pouch_reason reason);
KC_API int32_t kc_pouch_count(const char *name);

// Screens and their nn::ui2d layouts. A screen's own update may set the same pane values again;
// set them from kc_on_screen_update to come after it.
// a screen by its layout name (as the screen manager registers it, e.g. "MessageDialog_00"), NULL before the game has it
KC_API void *kc_screen_find(const char *name);
KC_API void *kc_screen_layout(void *screen);
// a pane anywhere under the layout's root pane, or under another pane
KC_API void *kc_pane_find(void *layout, const char *name);
KC_API void *kc_pane_find_in(void *pane, const char *name);
KC_API bool kc_pane_visible(void *pane);
KC_API void kc_pane_show(void *pane, bool visible);
// translation in layout units; the layout rebuilds the pane's matrix each frame
KC_API void kc_pane_move(void *pane, float x, float y);
KC_API void kc_pane_alpha(void *pane, uint8_t alpha);

// AINB node classes. A class registered here can be named in AI files (and EventFlow actions, which run as AI) like the
// game's own: the game looks it up by name in category "AI". Each node has 16 parameter slots and state_size zeroed bytes.
typedef enum {
    KC_NODE_ACTION,   // a one-shot: execute runs once and reports success
    KC_NODE_QUERY,    // execute writes the outputs whenever the graph asks
} kc_node_kind;

typedef enum {
    KC_PARAM_BOOL,
    KC_PARAM_INT,
    KC_PARAM_FLOAT,
    KC_PARAM_STRING,
    KC_PARAM_VEC3,
} kc_param_type;

typedef struct {
    // binds the parameters (kc_node_input / kc_node_output), once per node
    void (*bind)(void *node, void *user);
    // an action's result says whether it succeeded; a query's is ignored
    bool (*execute)(void *node, void *user);
} kc_node_ops;

#define KC_NODE_SLOTS 16

KC_API int kc_node_class(kc_plugin *p, const char *name, kc_node_kind kind, uint32_t state_size, const kc_node_ops *ops, void *user);
// from bind: name is the parameter's name in the AI file
KC_API void kc_node_input(void *node, int slot, kc_param_type type, const char *name);
KC_API void kc_node_output(void *node, int slot, kc_param_type type, const char *name);
// from execute
KC_API bool kc_node_get_bool(void *node, int slot);
KC_API int32_t kc_node_get_int(void *node, int slot);
KC_API float kc_node_get_float(void *node, int slot);
KC_API const char *kc_node_get_string(void *node, int slot);
KC_API bool kc_node_get_vec3(void *node, int slot, float out[3]);
KC_API void kc_node_set_bool(void *node, int slot, bool value);
KC_API void kc_node_set_int(void *node, int slot, int32_t value);
KC_API void kc_node_set_float(void *node, int slot, float value);
KC_API void kc_node_set_string(void *node, int slot, const char *value);
KC_API void kc_node_set_vec3(void *node, int slot, const float value[3]);
// the actor whose AI runs the node
KC_API void *kc_node_actor(void *node);
KC_API void *kc_node_state(void *node);

#ifdef __cplusplus
}
#endif
