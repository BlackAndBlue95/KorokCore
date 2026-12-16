#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// AINB node classes. A class registered here can be named in AI files (and EventFlow actions, which run as AI)
// like the game's own. Each node has 16 parameter slots and state_size zeroed bytes. Nodes run on the AI thread.
typedef enum {
    KC_NODE_ACTION,      // a one-shot: execute runs once and reports success (category AI)
    KC_NODE_QUERY,       // execute writes the outputs whenever the graph asks (category AI)
    KC_NODE_EXECUTE,     // enter, update (returns a kc_node_result each frame) and leave
    KC_NODE_SELECTOR,    // select picks a child; reselect says whether to pick again this frame
    KC_NODE_HOLD,        // Logic: execute on enter, update every frame
    KC_NODE_TRIGGER,     // Logic: execute on enter, update on the rising edge of input 1 (IsDrive); slot 0: edge flag
    KC_NODE_OPERATE,     // Logic: execute on enter, update every frame
    KC_NODE_PULSE_AND,   // Logic: the game's AND pulse; only bind is used, the game's logic runs
    KC_NODE_PULSE_OR,    // Logic: the game's OR pulse; only bind is used, the game's logic runs
} kc_node_kind;

typedef enum {
    KC_PARAM_BOOL,
    KC_PARAM_INT,
    KC_PARAM_FLOAT,
    KC_PARAM_STRING,
    KC_PARAM_VEC3,
    KC_PARAM_POINTER,
} kc_param_type;

// KC_OK is the error code 0, so success is KC_NODE_OK.
typedef enum {
    KC_RUN,        // still running
    KC_BUSY,       // a selector keeps this child
    KC_NODE_OK,    // succeeded
    KC_NODE_FAIL,  // failed
} kc_node_result;

// the callbacks for kc_node_class_def; a NULL callback is left out (see each kind above)
typedef struct {
    void (*bind)(void *node, void *user);
    // ACTION: runs once and reports success. QUERY: runs when the graph asks. HOLD, TRIGGER, OPERATE: on enter.
    bool (*execute)(void *node, void *user);
    // EXECUTE: when entered
    void (*enter)(void *node, void *user);
    // EXECUTE: each frame, returns the result. HOLD, OPERATE: each frame. TRIGGER: on the rising edge of IsDrive.
    kc_node_result (*update)(void *node, void *user);
    // EXECUTE: when left
    void (*leave)(void *node, void *user);
    // SELECTOR: the child to run (from kc_node_child), or -1 to keep the current child
    int (*select)(void *node, void *user);
    // SELECTOR: true to choose again this frame; a busy child is kept otherwise
    bool (*reselect)(void *node, void *user);
    // how many ActorLinks the node holds (kc_node_set_actor takes slots below this); 0 for none
    uint32_t links;
} kc_node_def;

// the callbacks of kc_node_class; ACTION or QUERY only
typedef struct {
    // binds the parameters (kc_node_input / kc_node_output), once per node
    void (*bind)(void *node, void *user);
    // an action's result says whether it succeeded; a query's is ignored
    bool (*execute)(void *node, void *user);
} kc_node_ops;

#define KC_NODE_SLOTS 16

// registers an AI action or query (category AI); see kc_node_class_def for the other kinds
KC_API int kc_node_class(kc_plugin *p, const char *name, kc_node_kind kind, uint32_t state_size, const kc_node_ops *ops, void *user);
// registers a class of any kind in category "AI", "Logic" or "Sequence"; def may be NULL for the pulse kinds.
// Returns KC_EARGS for a kind without its required callback (execute, update or select).
KC_API int kc_node_class_def(kc_plugin *p, const char *category, const char *name, kc_node_kind kind, uint32_t state_size, const kc_node_def *def, void *user);
// from bind: name is the parameter's name in the AI file
KC_API void kc_node_input(void *node, int slot, kc_param_type type, const char *name);
KC_API void kc_node_output(void *node, int slot, kc_param_type type, const char *name);
// a constant from the AI file, read at bind (bool, int, float, string, vec3); pointers have no AI file constant
KC_API void kc_node_immediate(void *node, int slot, kc_param_type type, const char *name);
// from bind: the child named in the file, or -1
KC_API int kc_node_child(void *node, const char *name);
// from execute
KC_API bool kc_node_get_bool(void *node, int slot);
KC_API int32_t kc_node_get_int(void *node, int slot);
KC_API float kc_node_get_float(void *node, int slot);
KC_API const char *kc_node_get_string(void *node, int slot);
KC_API bool kc_node_get_vec3(void *node, int slot, float out[3]);
KC_API void *kc_node_get_pointer(void *node, int slot);
// the ActorLink an input points at (pass it to kc_with_link); NULL if none
KC_API void *kc_node_get_link(void *node, int slot);
KC_API void kc_node_set_bool(void *node, int slot, bool value);
KC_API void kc_node_set_int(void *node, int slot, int32_t value);
KC_API void kc_node_set_float(void *node, int slot, float value);
KC_API void kc_node_set_string(void *node, int slot, const char *value);
KC_API void kc_node_set_vec3(void *node, int slot, const float value[3]);
KC_API void kc_node_set_pointer(void *node, int slot, void *value);
// makes the output slot hold actor (NULL clears it); slot must be below the class links count
KC_API void kc_node_set_actor(void *node, int slot, void *actor);
// the actor whose AI runs the node
KC_API void *kc_node_actor(void *node);
KC_API void *kc_node_state(void *node);

// from any node callback or kc_task (game objects; not from another thread)
// the brain verb of an actor (the game's BSA brain), force as the file's ForceActionSequenceChange
KC_API bool kc_brain_verb(void *actor, int32_t verb, bool force);
// an action verb in the action slot of an actor's BSA
KC_API bool kc_action_verb(void *actor, int32_t slot, int32_t verb);

#ifdef __cplusplus
}
#endif
