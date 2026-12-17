#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KC_VERSION 4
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

// Register from exl_main, or from kc_plugin_main in a plugin. Registration closes when the game sets up its modules.
// order: lower runs first; equal orders run in registration order.

// NULL when this KorokCore is older than version, already has 64 plugins, or registration has closed
KC_API kc_plugin *kc_register(const char *name, uint32_t version);
// A plugin is an NRO in a mod's files, korokcore/plugins/<name>.nro, built with plugin/plugin.mk. KorokCore loads the plugins
// once the game has mounted its files and calls each one's kc_plugin_main, where it registers and sets its hooks. Each
// plugin has a row in KorokCore's settings that turns it off from the next start.
KC_API void kc_plugin_main(void);
// A plugin that needs others defines kc_plugin_needs as their file names, without .nro and separated by spaces. It starts
// after them, so its kc_plugin_main can kc_find what they publish, and stays off if one of them does not run.
KC_API extern const char kc_plugin_needs[];

// Hooks take main-relative offsets.
// replace the function at a function entry; *orig is set to whatever runs next (another plugin's hook or the game)
KC_API int kc_hook_func(kc_plugin *p, uintptr_t offset, int order, void *fn, void **orig);
// run fn before the instruction at offset, with every register
KC_API int kc_hook_inline(kc_plugin *p, uintptr_t offset, int order, kc_regs_fn fn, void *user);
// replace one instruction; fn returns the address to continue at (x17 does not survive)
KC_API int kc_hook_branch(kc_plugin *p, uintptr_t offset, kc_branch_fn fn, void *user);

KC_API uintptr_t kc_main(void);

KC_API void kc_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// The game's heap, from any thread once plugins start loading; a plugin's malloc and free use it. align is a power of
// two up to 4096, 0 for 16. NULL when the heap has no room, or before plugins load.
KC_API void *kc_alloc(size_t size, size_t align);
KC_API void kc_free(void *p);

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
// this thread's game delta in 30 fps frames (TotK's VFR). The game keeps one per core for its actor threads; on another
// thread, such as a kc_on_frame callback's, it can read 0, where kc_step_delta is the frame's.
KC_API float kc_delta(void);

typedef void (*kc_message_fn)(const char *sender, const void *data, uint32_t size, void *user);

// offer something (usually a table of functions) to other plugins under a name; one plugin per name
KC_API int kc_publish(kc_plugin *p, const char *name, void *iface);
// what was published under name, NULL if nothing; plugins start in any order, so look from kc_on_init on (or from
// kc_plugin_main for what the plugins in kc_plugin_needs publish)
KC_API void *kc_find(const char *name);
// fn gets every kc_send to name, on the sender's thread
KC_API int kc_listen(kc_plugin *p, const char *name, kc_message_fn fn, void *user);
// returns how many listeners got it
KC_API int kc_send(kc_plugin *p, const char *name, const void *data, uint32_t size);

// run fn once on the frame job, before that frame's kc_on_frame callbacks; any thread may queue
KC_API int kc_task(kc_fn fn, void *user);

#ifdef __cplusplus
}
#endif

#include "kc/flags.h"
#include "kc/saves.h"
#include "kc/actors.h"
#include "kc/anim.h"
#include "kc/world.h"
#include "kc/input.h"
#include "kc/ui.h"
#include "kc/items.h"
#include "kc/nodes.h"
#include "kc/net.h"
#include "kc/combat.h"
#include "kc/equipment.h"
#include "kc/npcs.h"
#include "kc/resources.h"
#include "kc/filters.h"
#include "kc/version.h"
#include "kc/files.h"
#include "kc/fx.h"
#include "kc/sound.h"
#include "kc/settings.h"
#include "kc/physics.h"
#include "kc/nav.h"
#include "kc/perception.h"
#include "kc/player.h"
#include "kc/abilities.h"
#include "kc/story.h"
#include "kc/map.h"
#include "kc/progress.h"
#include "kc/camera.h"
