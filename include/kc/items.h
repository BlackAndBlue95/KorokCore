#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*kc_item_fn)(const char *name, int32_t count, void *user);

// something asks the pouch to add count of an item (pickups, rewards, shops), on the asking thread, before the pouch
// has it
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

// the rupee count (the game's CurrentRupee value)
KC_API bool kc_rupees_get(int32_t *out);
// set the rupee count
KC_API bool kc_rupees_set(int32_t value);
// add to the rupee count, negative to spend
KC_API bool kc_rupees_add(int32_t delta);

// one pouch element: its name, its count, its durability (-1 when the item has none) and whether it is the category's
// selected element
typedef void (*kc_pouch_fn)(const char *name, int32_t index, int32_t count, int32_t durability, bool equipped, void *user);

// each element of a pouch category (0 to 11), in the game's list order, with its pouch index; game thread; returns how
// many were visited. A number the game maps onto a lower category's list visits nothing
KC_API int32_t kc_pouch_each(uint32_t category, kc_pouch_fn fn, void *user);
// the category and index the game shows as active; game thread; false if the pouch is not there
KC_API bool kc_pouch_active(int32_t *category, int32_t *index);
// the arrow count the bow reads from the selected arrow's pouch list; game thread; 0 when no arrow is selected
KC_API int32_t kc_arrow_count(void);

// the price of a shop good by name in the shop of this actor; game thread; false if it has no such good
KC_API bool kc_shop_price(void *shop, const char *name, int32_t *out);
// pay for count purchases of a shop good by name in the shop of this actor: takes its rupee price and removes its
// payment items, multiplied by the game's sale value; game thread; false, with nothing taken, if the good is missing
// or the player cannot pay
KC_API bool kc_shop_buy(void *shop, const char *name, int32_t count);

#ifdef __cplusplus
}
#endif
