#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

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

// player 1's sead controller, NULL before the game has one
KC_API void *kc_controller(void);
KC_API bool kc_read_pad(kc_pad *out);

enum {
    KC_STICK_LEFT = 0x1,
    KC_STICK_RIGHT = 0x2,
};

// Claims hide input from the game (player 1's controller) from its next read on, until the plugin claims again.
// kc_read_pad still returns the real input. Claims from several plugins add up.
KC_API int kc_claim_buttons(kc_plugin *p, uint32_t mask);
KC_API int kc_claim_sticks(kc_plugin *p, uint32_t sticks);

#ifdef __cplusplus
}
#endif
