#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// AINB node classes. A class registered here can be named in AI files (and EventFlow actions, which run as AI) like the
// game's own: the game looks it up by name in category "AI". Each node has 16 parameter slots and state_size zeroed bytes.
typedef enum {
    KC_NODE_ACTION,   // a one-shot: execute runs once and reports success
    KC_NODE_QUERY,    // execute writes the outputs whenever the graph asks
} kc_node_kind;

typedef enum {
    KC_PARAM_BOOL,
    KC_PARAM_INT,
    KC_PARAM_FLOAT,
    KC_PARAM_STRING,
    KC_PARAM_VEC3,
} kc_param_type;

typedef struct {
    // binds the parameters (kc_node_input / kc_node_output), once per node
    void (*bind)(void *node, void *user);
    // an action's result says whether it succeeded; a query's is ignored
    bool (*execute)(void *node, void *user);
} kc_node_ops;

#define KC_NODE_SLOTS 16

KC_API int kc_node_class(kc_plugin *p, const char *name, kc_node_kind kind, uint32_t state_size, const kc_node_ops *ops, void *user);
// from bind: name is the parameter's name in the AI file
KC_API void kc_node_input(void *node, int slot, kc_param_type type, const char *name);
KC_API void kc_node_output(void *node, int slot, kc_param_type type, const char *name);
// from execute
KC_API bool kc_node_get_bool(void *node, int slot);
KC_API int32_t kc_node_get_int(void *node, int slot);
KC_API float kc_node_get_float(void *node, int slot);
KC_API const char *kc_node_get_string(void *node, int slot);
KC_API bool kc_node_get_vec3(void *node, int slot, float out[3]);
KC_API void kc_node_set_bool(void *node, int slot, bool value);
KC_API void kc_node_set_int(void *node, int slot, int32_t value);
KC_API void kc_node_set_float(void *node, int slot, float value);
KC_API void kc_node_set_string(void *node, int slot, const char *value);
KC_API void kc_node_set_vec3(void *node, int slot, const float value[3]);
// the actor whose AI runs the node
KC_API void *kc_node_actor(void *node);
KC_API void *kc_node_state(void *node);

#ifdef __cplusplus
}
#endif
