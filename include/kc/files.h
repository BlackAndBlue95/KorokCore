#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Plugin files live in sd:/korokcore/<plugin>/. The SD card is mounted on first use.
// The file's size in bytes (copying up to size of them into buf), or -1 if it is missing or cannot be read
KC_API int32_t kc_file_read(kc_plugin *p, const char *name, void *buf, uint32_t size);
// replace the file with size bytes; false if it cannot be written
KC_API bool kc_file_write(kc_plugin *p, const char *name, const void *buf, uint32_t size);
KC_API bool kc_file_exists(kc_plugin *p, const char *name);

// A plugin's config is a text file of "key = value" lines (blank lines and lines starting with # are skipped).
// Each read takes the file again, so cache values that are read often.
// copy the value of key into out (NUL-terminated, at most size bytes); false if the key is missing
KC_API bool kc_config_string(kc_plugin *p, const char *key, char *out, uint32_t size);
KC_API bool kc_config_int(kc_plugin *p, const char *key, int32_t *out);
KC_API bool kc_config_float(kc_plugin *p, const char *key, float *out);
// set key to value, adding the line if the key is new; one writer at a time; false if the file cannot be written
KC_API bool kc_config_set(kc_plugin *p, const char *key, const char *value);

#ifdef __cplusplus
}
#endif
