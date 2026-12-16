#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Plugin settings. Register during plugin load. The game's Options screen gets a KorokCore button under the amiibo
// button. It opens a list of the plugins: each one's title, a box that opens its page, and for a plugin from the plugins
// folder a toggle for whether it loads at the next start. The page holds its settings in the order they were
// registered. The rows are the game's: a toggle is an Enabled/Disabled row, a choice, a slider or an int is a row with
// arrows, an action is a row that A runs.
// B goes back a step, and Y on a page puts that page's settings back to their defaults. The caption box shows the
// focused setting's help, or its label.
// A value is read from the plugin's config (kc_config_*) when it is registered, so the getters give the stored value in
// kc_plugin_main. A key the file lacks keeps its default and is written. Changes are written when the player leaves the
// page or closes the menu, one write a plugin.
// Thread: registration during load; the page and its callbacks on the game thread; getters and kc_settings_set from any
// thread.
// Text is UTF-8. Register returns KC_OK, KC_EARGS, KC_EFULL (30 settings on one page, 256 in all, 16 pages, or no room
// left for their text), KC_ECONFLICT (the plugin already has key) or KC_ECLOSED.
// a toggle: def is 0 or 1; stored as "0" or "1"
KC_API int kc_settings_toggle(kc_plugin *p, const char *key, const char *label, bool def);
// a choice of count options (1 to 32, names of at most 23 bytes); stored as the option's index, def is an index
KC_API int kc_settings_choice(kc_plugin *p, const char *key, const char *label, const char *const *options, uint32_t count, uint32_t def);
// a slider from min to max (min < max) in steps of step (step > 0, at most 100 steps); stored as a float, def is in range
KC_API int kc_settings_slider(kc_plugin *p, const char *key, const char *label, float min, float max, float step, float def);
// a slider of whole numbers, within -16777216 to 16777216; stored without a fraction, read with kc_settings_get_int
KC_API int kc_settings_int(kc_plugin *p, const char *key, const char *label, int32_t min, int32_t max, int32_t step, int32_t def);
// an action: A on its row calls fn(user) on the game thread. text (may be NULL) gives what the row shows beside the label
// and is read a few times a second while the row is up; NULL or "" shows "Press A". An action stores nothing, and the
// getters give 0.
typedef const char *(*kc_settings_text_fn)(void *user);
KC_API int kc_settings_action(kc_plugin *p, const char *key, const char *label, kc_fn fn, kc_settings_text_fn text, void *user);
// the caption for a key the plugin registered (at most 159 bytes, wrapped to the box); KC_EARGS if it has no such key
KC_API int kc_settings_help(kc_plugin *p, const char *key, const char *text);

// the text a slider or an int shows for value: write at most size bytes, NUL included, to text. Without one a slider
// shows "%g" and an int "%d". Called on the game thread whenever the row's text is made.
typedef void (*kc_settings_format_fn)(float value, char *text, uint32_t size, void *user);
// KC_EARGS for a key that is not a slider or an int
KC_API int kc_settings_format(kc_plugin *p, const char *key, kc_settings_format_fn fn, void *user);
// whether the row of key is on the page. Asked on the game thread each time the page opens and after each change made
// on it, so a row can depend on another setting's value. A hidden setting keeps its value.
typedef bool (*kc_settings_shown_fn)(void *user);
KC_API int kc_settings_shown(kc_plugin *p, const char *key, kc_settings_shown_fn fn, void *user);
// fn(key, user) after the player changes one of the plugin's settings on its page, Y included, on the game thread. One
// a plugin; KC_ECONFLICT for a second. Values set with kc_settings_set do not call it.
typedef void (*kc_settings_change_fn)(const char *key, void *user);
KC_API int kc_settings_on_change(kc_plugin *p, kc_settings_change_fn fn, void *user);
// the name of the plugin's page and its row on the list (at most 31 bytes); the NRO's file name, or the plugin's name,
// until it is set
KC_API int kc_settings_title(kc_plugin *p, const char *title);

// sets a registered key from code, at any time; the value is clamped as the page would, saved with the page's changes,
// and shown when the page is up. KC_EARGS for an action or a key the plugin did not register
KC_API int kc_settings_set(kc_plugin *p, const char *key, float value);
// the current value of a registered key; a key the plugin did not register gives 0 (false)
KC_API bool kc_settings_get_bool(kc_plugin *p, const char *key);
// a choice's index, or an int's value
KC_API int32_t kc_settings_get_int(kc_plugin *p, const char *key);
KC_API float kc_settings_get_float(kc_plugin *p, const char *key);

#ifdef __cplusplus
}
#endif
