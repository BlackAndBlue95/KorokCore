#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// World map. Stamps and pins are the GameData MapData entries (300 stamp slots, 6 pins); a slot is free when its
// type is "Invalid". Writes go through kc_flag_* (flags.h). Game thread.
typedef struct {
    float pos[2];
    uint32_t type;    // StampData Type: kc_flag_hash of the name (Sword, Pot, Heart, ...)
    uint32_t layer;   // kc_flag_hash of Sky, Ground or Underground
    int32_t slot;
} kc_map_stamp;

typedef struct {
    float pos[3];
    uint32_t type;    // MapPinData Type: kc_flag_hash of Red, Blue, Yellow, Green, Purple or LightBlue
    int32_t slot;
} kc_map_pin;

// the stamps in use, in slot order, up to cap; returns how many were written
KC_API uint32_t kc_map_stamp_list(kc_map_stamp *out, uint32_t cap);
// put a stamp in the first free slot; false when all are used
KC_API bool kc_map_stamp_add(const float pos[2], uint32_t type, uint32_t layer, int32_t *slot);
// free a stamp slot
KC_API bool kc_map_stamp_remove(int32_t slot);
// the same for pins
KC_API uint32_t kc_map_pin_list(kc_map_pin *out, uint32_t cap);
KC_API bool kc_map_pin_add(const float pos[3], uint32_t type, int32_t *slot);
KC_API bool kc_map_pin_remove(int32_t slot);

// show or hide an actor's map icon. Up to 64 icons at once; an icon that is off and has left the game's list
// frees its slot. false when no slot is free.
KC_API bool kc_map_icon(void *actor, bool on);
// the map screen's emphasised icon: type and name
KC_API bool kc_map_emphasize(int32_t type, const char *name);
// open the map centred on center with zoom, showing icons, the player's navigation and challenges
KC_API bool kc_map_show(const float center[3], int32_t zoom, bool icon, bool navi, bool challenge);
// reveal the depths on the map (sets the depths bit of the field mask)
KC_API bool kc_map_reveal_depths(void);
// clear the map's reveal flag and set the rest of the reveal-all state
KC_API bool kc_map_reveal_all(void);

#ifdef __cplusplus
}
#endif
