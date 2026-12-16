#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*kc_screen_fn)(void *screen, int mode, void *user);
typedef void (*kc_screen_update_fn)(void *screen, void *user);

// a screen's requested state rose (open) or fell (close); mode is the game's request
KC_API int kc_on_screen_open(kc_plugin *p, kc_screen_fn fn, void *user);
KC_API int kc_on_screen_close(kc_plugin *p, kc_screen_fn fn, void *user);
// after a screen's own update, each time the game updates it (screens that keep the base update, which is most)
KC_API int kc_on_screen_update(kc_plugin *p, kc_screen_update_fn fn, void *user);

// Screens and their nn::ui2d layouts. A screen's own update may set the same pane values again;
// set them from kc_on_screen_update to come after it.
// a screen by its layout name (as the screen manager registers it, e.g. "MessageDialog_00"), NULL before the game has
// it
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

// Screens are named as the screen manager registers them (kc_screen_find). Calls run on the game thread.
// open or close a loaded screen with the game's request mode (the open node passes 1, the close node -1); false if it
// is not loaded
KC_API bool kc_screen_open(const char *name, int32_t mode);
KC_API bool kc_screen_close(const char *name, int32_t mode);
// load a screen that is not loaded yet; waits for the game's load step. NULL if the name is unknown or loaded.
KC_API void *kc_screen_load(const char *name);
// unload a loaded screen
KC_API void kc_screen_unload(const char *name);

// set a pane's text by name under a layout; text is UTF-16 and length is in units. The text is copied. false if the
// pane is missing.
KC_API bool kc_pane_text(void *layout, const char *pane, const uint16_t *text, uint32_t length);
// set one corner (0 top left, 1 top right, 2 bottom left, 3 bottom right) of a Picture or TextBox to 0xRRGGBBAA; false
// for another corner
KC_API bool kc_pane_colour(void *pane, uint32_t corner, uint32_t rgba);

// start loading a layout archive by category (the string must outlive the load); kc_layout_ready is true once the
// loader is idle
KC_API bool kc_layout_load(const char *category);
KC_API bool kc_layout_ready(void);

// show or hide the control guide (button prompts)
KC_API bool kc_ctrl_guide(bool on);
// show the action guide of the game's ActionGuide type
KC_API bool kc_action_guide(int32_t type);
// force the do-command prompt closed (true) or let it close by itself (false)
KC_API bool kc_do_command_close(bool force);

#ifdef __cplusplus
}
#endif
