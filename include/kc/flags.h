#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// GameData flags by kc_flag_hash(name). index is the array element, or -1 for a plain flag.
// Everything returns false when the flag does not exist (or before the game has its flags).
// A set is queued: gets return the old value until the game commits its queued writes in its GameData calc.
KC_API uint32_t kc_flag_hash(const char *name);

KC_API bool kc_flag_get_bool(uint32_t hash, int index, bool *out);
KC_API bool kc_flag_get_int(uint32_t hash, int index, int32_t *out);
KC_API bool kc_flag_get_uint(uint32_t hash, int index, uint32_t *out);
KC_API bool kc_flag_get_float(uint32_t hash, int index, float *out);
// enum flags hold the hash of their value's name
KC_API bool kc_flag_get_enum(uint32_t hash, int index, uint32_t *out);
// the game's own copy of a String32 or String64 flag
KC_API bool kc_flag_get_string(uint32_t hash, int index, const char **out);
// vector flags: x, y (and z)
KC_API bool kc_flag_get_vec2(uint32_t hash, int index, float out[2]);
KC_API bool kc_flag_get_vec3(uint32_t hash, int index, float out[3]);

KC_API bool kc_flag_set_bool(uint32_t hash, int index, bool value);
KC_API bool kc_flag_set_int(uint32_t hash, int index, int32_t value);
KC_API bool kc_flag_set_uint(uint32_t hash, int index, uint32_t value);
KC_API bool kc_flag_set_float(uint32_t hash, int index, float value);
KC_API bool kc_flag_set_enum(uint32_t hash, int index, uint32_t value);
// String16, String32 or String64, whichever the flag is
KC_API bool kc_flag_set_string(uint32_t hash, int index, const char *value);
KC_API bool kc_flag_set_vec2(uint32_t hash, int index, const float value[2]);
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

// Struct members: st is the struct's name hash, member the member's name hash. The struct is looked up on each call.
// The getters return false when the struct or member is missing, the setters only when the struct is missing.
KC_API bool kc_flag_struct_get_bool(uint32_t st, uint32_t member, bool *out);
KC_API bool kc_flag_struct_get_int(uint32_t st, uint32_t member, int32_t *out);
KC_API bool kc_flag_struct_get_float(uint32_t st, uint32_t member, float *out);
KC_API bool kc_flag_struct_get_enum(uint32_t st, uint32_t member, uint32_t *out);
KC_API bool kc_flag_struct_get_vec3(uint32_t st, uint32_t member, float out[3]);
KC_API bool kc_flag_struct_set_bool(uint32_t st, uint32_t member, bool value);
KC_API bool kc_flag_struct_set_int(uint32_t st, uint32_t member, int32_t value);
KC_API bool kc_flag_struct_set_float(uint32_t st, uint32_t member, float value);
KC_API bool kc_flag_struct_set_enum(uint32_t st, uint32_t member, uint32_t value);
KC_API bool kc_flag_struct_add_int(uint32_t st, uint32_t member, int32_t delta);

typedef void (*kc_flag_fn)(uint32_t hash, int index, void *user);

// fn runs on the GameData job, once its frame's writes are in, whenever the flag holds a new value
KC_API int kc_flag_watch(kc_plugin *p, kc_flag_type type, uint32_t hash, int index, kc_flag_fn fn, void *user);

#ifdef __cplusplus
}
#endif
