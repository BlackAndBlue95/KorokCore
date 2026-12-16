#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*kc_durability_fn)(void *life_owner, int32_t value, void *user);

// the weapon type of equipment slot 0 to 2 (0 when empty); slot 3 gives the game's kind 4 when its item has that
// component; 0 for other values
KC_API uint32_t kc_weapon_type(void *actor, uint32_t slot);
// the actor in an equipment slot: 0 to 2 the weapons, 3 the bow, 4 the shield; NULL when the slot is empty
KC_API void *kc_equipped(void *actor, uint32_t slot);
// create equipment in a slot, as the game's equipment create node does; name is a base name, attach may be NULL or
// empty; the slot is the game's slot value (1 to 7); false if the name is empty or the slot is not one of the game's
KC_API bool kc_equip_create(void *actor, uint32_t slot, const char *name, uint32_t state, const char *attach, uint32_t effect_type, uint32_t effect_value);
// the inputs of the game's equipment drop node
typedef struct {
    float velocity[3];   // DropVelocity, scaled by the game's drop rate
    float offset[3];     // DropPosOffset
    bool memory;         // IsMemoryEquipment: release the memory equipment first
    bool weapon_flag;    // IsSetWeaponDropFlag
} kc_drop_params;

// drop what is in an equipment slot, as the game's drop node does; call on the game thread; false if the slot is empty
KC_API bool kc_drop_equipment(void *actor, uint32_t slot, const kc_drop_params *params);
// the durability of the actor's weapon life; false if it has none
KC_API bool kc_durability(void *actor, int32_t *out);
// set a pouch element's durability (its Life), by category and pouch index, and the life of the weapon in hand when the
// element is its category's selected one; game thread; false if the element is not there
KC_API bool kc_durability_set(uint32_t category, int32_t index, int32_t value);
// each durability write; value is the new durability
KC_API int kc_on_durability(kc_plugin *p, kc_durability_fn fn, void *user);
// the armor series name of a piece (0 to 11), NULL if the actor has none; names run from None to ThunderHelm
KC_API const char *kc_armor_series(void *actor, uint32_t piece);
// the game's internal slot for a slot value; 0 for values outside 1 to 7
KC_API uint32_t kc_equip_slot(uint32_t value);

#ifdef __cplusplus
}
#endif
