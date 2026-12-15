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

#ifdef __cplusplus
}
#endif
