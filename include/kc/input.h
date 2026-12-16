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

// left and right are the sticks' x and y as the controller reads them: +x is right, +y is up, and the direction
// bits follow the same signs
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

// Presses the buttons in player 1's controller for frames game frames: the first frame sets the pressed edge.
// Injected bits are added after the claims and remaps. Returns false when no slot is free or the arguments are 0.
// Game thread.
KC_API bool kc_input_press(uint32_t buttons, uint32_t frames);

// vibrate by a game RumbleCall name for seconds at gain (1.0 is full); false if the game has no rumble module
KC_API bool kc_rumble(const char *name, float seconds, float gain);

// Button remap: a press of from (one button bit) also counts as to, in the game's input from then on; to = 0 removes
// it. Claimed bits (kc_claim_buttons) are hidden first. Several plugins may remap; false unless from and to are single
// buttons (or to is 0).
KC_API int kc_remap(kc_plugin *p, uint32_t from, uint32_t to);

enum {
    KC_BUTTONS_PRESSED = 0,
    KC_BUTTONS_HELD = 1,
    KC_BUTTONS_RELEASED = 2,
};

// Button filters change what the player does, not what the controller reports: the player's controls read the pressed,
// held and released words of player 1's controller (claims and remaps already applied), and each read passes the word
// through the filters. pad is the controller at that read. A filter that returns false keeps the word from later ones.
typedef bool (*kc_buttons_fn)(uint32_t *buttons, uint32_t kind, const kc_pad *pad, void *user);
KC_API int kc_on_buttons(kc_plugin *p, int order, kc_buttons_fn fn, void *user);

// the gyroscope of a player (0 to 7) in revolutions per second; false if the game has no sensor for that player
KC_API bool kc_gyro(int32_t player, float gyro[3]);

#ifdef __cplusplus
}
#endif
