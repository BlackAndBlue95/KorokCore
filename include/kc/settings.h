#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Plugin settings. Register during plugin load. The game's Options screen gets a KorokCore button under the amiibo
// button; it opens a page of every plugin's settings, one plugin after another, apart from the game's options. The rows
// are the game's: a toggle is an Enabled/Disabled row, a choice or a slider is a row with arrows, an action is a row that
// A runs. B goes back to the game's options and Y puts every plugin setting back to its default. The caption box shows
// the plugin's name and the focused setting's help, or its label.
// Values are kept in memory, loaded from the plugin's config (kc_config_*) on KC's first frame, and written on change.
// Thread: registration during load; the page and the first load on the game thread; getters from any thread.
// Labels, help, option names and action text are ASCII. Register returns KC_OK, KC_EARGS, KC_EFULL (32 settings), KC_ECONFLICT
// (the plugin already has key) or KC_ECLOSED.
// a toggle: def is 0 or 1; stored as "0" or "1"
KC_API int kc_settings_toggle(kc_plugin *p, const char *key, const char *label, bool def);
// a choice of count options (1 to 8, names of at most 23 characters); stored as the option's index, def is an index
KC_API int kc_settings_choice(kc_plugin *p, const char *key, const char *label, const char *const *options, uint32_t count, uint32_t def);
// a slider from min to max (min < max) in steps of step (step > 0, at most 100 steps); stored as a float, def is in range
KC_API int kc_settings_slider(kc_plugin *p, const char *key, const char *label, float min, float max, float step, float def);
// an action: A on its row calls fn(user) on the game thread. text (may be NULL) gives what the row shows beside the label
// and is read a few times a second while the page is up; NULL or "" shows "Press A". An action stores nothing, and the
// getters give 0.
typedef const char *(*kc_settings_text_fn)(void *user);
KC_API int kc_settings_action(kc_plugin *p, const char *key, const char *label, kc_fn fn, kc_settings_text_fn text, void *user);
// the caption for a key the plugin registered (at most 159 characters, wrapped to the box); KC_EARGS if it has no such key
KC_API int kc_settings_help(kc_plugin *p, const char *key, const char *text);

// the current value of a registered key; a key the plugin did not register gives 0 (false)
KC_API bool kc_settings_get_bool(kc_plugin *p, const char *key);
// a choice's index
KC_API int32_t kc_settings_get_int(kc_plugin *p, const char *key);
KC_API float kc_settings_get_float(kc_plugin *p, const char *key);

#ifdef __cplusplus
}
#endif
