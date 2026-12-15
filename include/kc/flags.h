#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// GameData flags by kc_flag_hash(name). index is the array element, or -1 for a plain flag.
// Everything returns false when the flag does not exist (or before the game has its flags).
// A set shows in gets from the next frame, when the game commits its writes.
KC_API uint32_t kc_flag_hash(const char *name);

KC_API bool kc_flag_get_bool(uint32_t hash, int index, bool *out);
KC_API bool kc_flag_get_int(uint32_t hash, int index, int32_t *out);
KC_API bool kc_flag_get_uint(uint32_t hash, int index, uint32_t *out);
KC_API bool kc_flag_get_float(uint32_t hash, int index, float *out);
// enum flags hold the hash of their value's name
KC_API bool kc_flag_get_enum(uint32_t hash, int index, uint32_t *out);
// the game's own copy of a String32 or String64 flag
KC_API bool kc_flag_get_string(uint32_t hash, int index, const char **out);
KC_API bool kc_flag_get_vec3(uint32_t hash, int index, float out[3]);

KC_API bool kc_flag_set_bool(uint32_t hash, int index, bool value);
KC_API bool kc_flag_set_int(uint32_t hash, int index, int32_t value);
KC_API bool kc_flag_set_uint(uint32_t hash, int index, uint32_t value);
KC_API bool kc_flag_set_float(uint32_t hash, int index, float value);
KC_API bool kc_flag_set_enum(uint32_t hash, int index, uint32_t value);
// String16, String32 or String64, whichever the flag is
KC_API bool kc_flag_set_string(uint32_t hash, int index, const char *value);
KC_API bool kc_flag_set_vec3(uint32_t hash, int index, const float value[3]);
KC_API bool kc_flag_add_int(uint32_t hash, int index, int32_t delta);
KC_API bool kc_flag_add_float(uint32_t hash, int index, float delta);

typedef enum {
    KC_FLAG_BOOL,
    KC_FLAG_INT,
    KC_FLAG_UINT,
    KC_FLAG_FLOAT,
    KC_FLAG_ENUM,
    KC_FLAG_STRING,
    KC_FLAG_VEC3,
} kc_flag_type;

typedef void (*kc_flag_fn)(uint32_t hash, int index, void *user);

// fn runs on the GameData job, once its frame's writes are in, whenever the flag holds a new value
KC_API int kc_flag_watch(kc_plugin *p, kc_flag_type type, uint32_t hash, int index, kc_flag_fn fn, void *user);

#ifdef __cplusplus
}
#endif
