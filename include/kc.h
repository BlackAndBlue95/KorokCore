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

#ifdef __cplusplus
}
#endif
