#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Plugin settings. Register during plugin load. The Options screen's list stays as the game draws it; the right
// stick click opens the settings page over it, and the same click or B returns to the list. On the page, the left
// stick up and down moves the cursor, left and right changes the value, and A toggles or steps a choice.
// Values are kept in memory, loaded from the plugin's config (kc_config_*) on KC's first frame, and written on change.
// Thread: registration during load; the page and the first load on the game thread; getters from any thread.
// Labels and option names are ASCII. Register returns KC_OK, KC_EARGS, KC_EFULL (32 settings), KC_ECONFLICT
// (the plugin already has key) or KC_ECLOSED.
// a toggle: def is 0 or 1; stored as "0" or "1"
KC_API int kc_settings_toggle(kc_plugin *p, const char *key, const char *label, bool def);
// a choice of count options (1 to 8, names of at most 23 characters); stored as the option's index, def is an index
KC_API int kc_settings_choice(kc_plugin *p, const char *key, const char *label, const char *const *options, uint32_t count, uint32_t def);
// a slider from min to max (min < max) that moves by step (step > 0) on the page; stored as a float, def is in range
KC_API int kc_settings_slider(kc_plugin *p, const char *key, const char *label, float min, float max, float step, float def);

// the current value of a registered key; a key the plugin did not register gives 0 (false)
KC_API bool kc_settings_get_bool(kc_plugin *p, const char *key);
// a choice's index
KC_API int32_t kc_settings_get_int(kc_plugin *p, const char *key);
KC_API float kc_settings_get_float(kc_plugin *p, const char *key);

#ifdef __cplusplus
}
#endif
