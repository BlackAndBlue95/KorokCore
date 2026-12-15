#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*kc_item_fn)(const char *name, int32_t count, void *user);

// something asks the pouch to add count of an item (pickups, rewards, shops), on the asking thread, before the pouch has it
KC_API int kc_on_pouch_add(kc_plugin *p, kc_item_fn fn, void *user);

// Pouch. These do what the game's OneShotAddOrRemovePouchContent node does, on the game thread like it.
// why the item comes or goes, as the node names it (it picks the game's messages and sounds)
typedef enum {
    KC_POUCH_PICKUP,
    KC_POUCH_MAKE,
    KC_POUCH_USE,
    KC_POUCH_PUT,
    KC_POUCH_BREAK,
    KC_POUCH_SELL,
    KC_POUCH_BUY,
    KC_POUCH_SCRAP,
    KC_POUCH_UPGRADE,
    KC_POUCH_EVENT,
    KC_POUCH_SCRIPT,
    KC_POUCH_SCRABUILD,
    KC_POUCH_AUTOBUILDER,
} kc_pouch_reason;

// add count of an item by actor name; returns its pouch index, or -1 if the game did not take it
KC_API int32_t kc_pouch_add(const char *name, int32_t count, kc_pouch_reason reason);
// add one weapon or shield with a modifier (the node's EffectType and EffectValue)
KC_API int32_t kc_pouch_add_effect(const char *name, kc_pouch_reason reason, int32_t effect_type, int32_t effect_value);
// false if the pouch holds fewer than count
KC_API bool kc_pouch_remove(const char *name, int32_t count, kc_pouch_reason reason);
KC_API int32_t kc_pouch_count(const char *name);

#ifdef __cplusplus
}
#endif
