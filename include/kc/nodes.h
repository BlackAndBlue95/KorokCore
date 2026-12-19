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

// the methods of a node class that kc_node_wrap can take
typedef enum {
    KC_NODE_ON_ENTER,     // an EXECUTE node starts
    KC_NODE_ON_UPDATE,    // each frame while it runs
    KC_NODE_ON_LEAVE,     // it stops
    KC_NODE_ON_EXECUTE,   // an action, query or selector runs; a logic node's execute
} kc_node_method;

typedef void (*kc_node_method_fn)(void *node, void *ctx);

// Wraps one method of a node class, the game's or a plugin's, by the category and name the AI files use ("AI",
// "ExecutePlayerCalcStick"). fn runs in place of the method for every node of the class and calls *next to run the
// rest: wraps with a higher order, then the class's own method. KorokCore finds the class when the game makes its
// first node of it, so the wrap holds from that node on. A name the game does not have, or a class without the method,
// is logged at that point and left alone. order: lower runs first, outside the others.
KC_API int kc_node_wrap(kc_plugin *p, const char *category, const char *name, kc_node_method method, int order, kc_node_method_fn fn, kc_node_method_fn *next);
// whether the game's class table has a class by that name; false until the AI module builds the table
KC_API bool kc_node_class_exists(const char *category, const char *name);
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

// the board of an actor (its own named values); NULL if the actor has none. From the AI thread or a kc_task.
KC_API void *kc_blackboard(void *actor);
// the AI instance's board, which the instance's nodes read and write; NULL if the node has none
KC_API void *kc_node_blackboard(void *node);
// the owner's shared board, which the instance's nodes read and write as the shared type; NULL if none
KC_API void *kc_node_shared_blackboard(void *node);
// the game's BlackboardType values: 0 the node's instance board, 1 the owner's shared board, 2 the creator board
// (owner's vtable +0x40, then +0x30), 3 the AS graph values (the actor's AS object, +0x40). Logic flags use 0 and 1
// only.
enum kc_bb_type { KC_BB_INSTANCE = 0, KC_BB_SHARED = 1, KC_BB_CREATOR = 2, KC_BB_AS = 3 };
// the board of a node for a BlackboardType; NULL when the chain is missing. Types 1 and 2 are struct boards for
// kc_bb_*; types 0 and 3 are vtable boards for kc_node_bb_*. Game thread or a kc_task, as the node's own reads.
KC_API void *kc_node_typed_blackboard(void *node, int type);
// a bool by name on the board of a BlackboardType; false for an unknown type, a missing board, or (types 1 and 2)
// a name not on the board
KC_API bool kc_node_bb_get_bool_typed(void *node, int type, const char *name, bool *out);
// typed sets by name on a BlackboardType, as the game's set nodes do them. Instance and AS boards: the name's index,
// then the set with that index. Shared: as kc_bb_set_*. Creator: the game queues the write (applied later by the
// game, so a get does not see it until then) and the set fails unless the board is writable and has the name. False
// when a set fails.
KC_API bool kc_node_bb_set_bool_typed(void *node, int type, const char *name, bool value);
KC_API bool kc_node_bb_set_int_typed(void *node, int type, const char *name, int32_t value);
KC_API bool kc_node_bb_set_float_typed(void *node, int type, const char *name, float value);
KC_API bool kc_node_bb_set_string_typed(void *node, int type, const char *name, const char *value);
KC_API bool kc_node_bb_set_vec3_typed(void *node, int type, const char *name, const float value[3]);
// typed values by name on a board from kc_blackboard or kc_node_shared_blackboard. A get fails for a missing or
// disabled name. A set stores the value and marks it changed as the game does. Strings are stored as given (not
// copied).
KC_API bool kc_bb_get_bool(void *board, const char *name, bool *out);
KC_API bool kc_bb_get_int(void *board, const char *name, int32_t *out);
KC_API bool kc_bb_get_float(void *board, const char *name, float *out);
KC_API bool kc_bb_get_string(void *board, const char *name, const char **out);
KC_API bool kc_bb_get_vec3(void *board, const char *name, float out[3]);
KC_API bool kc_bb_get_pointer(void *board, const char *name, void **out);
KC_API bool kc_bb_set_bool(void *board, const char *name, bool value);
KC_API bool kc_bb_set_int(void *board, const char *name, int32_t value);
KC_API bool kc_bb_set_float(void *board, const char *name, float value);
KC_API bool kc_bb_set_string(void *board, const char *name, const char *value);
KC_API bool kc_bb_set_vec3(void *board, const char *name, const float value[3]);
KC_API bool kc_bb_set_pointer(void *board, const char *name, void *value);
// typed values by name on an AI instance board (kc_node_blackboard). A getter returns false only when the node has
// no board; the board does not report a missing name, so its value is whatever the board returns. Setters go to the
// instance board's set path (kc_node_bb_set_*_typed with KC_BB_INSTANCE).
KC_API bool kc_node_bb_get_bool(void *node, const char *name, bool *out);
KC_API void kc_node_bb_set_bool(void *node, const char *name, bool value);
KC_API bool kc_node_bb_get_int(void *node, const char *name, int32_t *out);
KC_API void kc_node_bb_set_int(void *node, const char *name, int32_t value);
KC_API bool kc_node_bb_get_float(void *node, const char *name, float *out);
KC_API void kc_node_bb_set_float(void *node, const char *name, float value);
KC_API bool kc_node_bb_get_string(void *node, const char *name, const char **out);
KC_API void kc_node_bb_set_string(void *node, const char *name, const char *value);
KC_API bool kc_node_bb_get_vec3(void *node, const char *name, float out[3]);
KC_API void kc_node_bb_set_vec3(void *node, const char *name, const float value[3]);
KC_API bool kc_node_bb_get_pointer(void *node, const char *name, void **out);
KC_API void kc_node_bb_set_pointer(void *node, const char *name, void *value);

// the logic flags of an actor's map logic: the bool board that Logic nodes of type 1 read. Game thread.
// get reads the board's current values, as the game's getter does. set queues the value as the game's LogicBoolSet
// does (one entry per name; a later set of the same name replaces it), and the board applies its queue when a logic
// node on it runs its active state, so get returns the old value until then. set is false when the actor has no
// logic board, the board is not writable, or the name is not on it.
KC_API bool kc_logic_flag_get(void *actor, const char *name, bool *out);
KC_API bool kc_logic_flag_set(void *actor, const char *name, bool value);
// the same for a BlackboardType: owner is the logic node for KC_BB_INSTANCE (its instance board, written directly,
// not queued) and the actor for KC_BB_SHARED (the actor's logic board, queued as above). Other types return false.
KC_API bool kc_logic_flag_get_typed(void *owner, int type, const char *name, bool *out);
KC_API bool kc_logic_flag_set_typed(void *owner, int type, const char *name, bool value);

// called at the start of an actor's update when the actor has a map logic graph (game thread). Fires once per
// actor per frame even though two game sites run the graph; the stamp table holds 64 actors and evicts the oldest
// frame.
typedef void (*kc_logic_fn)(void *actor, void *user);
KC_API int kc_on_logic_run(kc_plugin *p, kc_logic_fn fn, void *user);

#ifdef __cplusplus
}
#endif
