#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    KC_SCENE_LOAD_START,   // a map load begins (LoadBanc)
    KC_SCENE_LOADED,       // the world manager has finished loading it
    KC_SCENE_OPENED,       // the scenery opens to the player
};

typedef void (*kc_scene_fn)(int what, void *user);

KC_API int kc_on_scene(kc_plugin *p, kc_scene_fn fn, void *user);

enum {
    KC_WEATHER_MAX = 10,
    KC_AREA_COUNT = 24,
};

// The game's world state. Call these from a frame or player callback.

// the game clock in seconds of the day, 0 to 86400, read as the game's date-time node reads it
KC_API bool kc_clock_get(float *seconds);
// jump the game clock to seconds of the day at once, as the game's clock-set node does
KC_API bool kc_clock_set(float seconds);
// the world manager's time scale: 1 is the game's own speed, 0 stops the clock, up to 10. The game scales the
// frame time that advances the clock by it, and its other world timers with it. False when the world is not loaded
// or scale is out of range.
KC_API bool kc_time_speed(float scale);

// weather type at the actor, 0 to 10
KC_API bool kc_weather_get(void *actor, int32_t *out);
// change the weather; now skips the blend
KC_API bool kc_weather_set(int32_t weather, bool now);

// whether today is a Blood Moon day
KC_API bool kc_blood_moon_day(bool *out);
// start the Blood Moon event now
KC_API bool kc_blood_moon_start(void);

// global wind: azimuth and elevation in radians (as the game stores them), speed as the game uses it
KC_API bool kc_wind_get(float out[3]);
KC_API bool kc_wind_set(float azimuth, float elevation, float speed);

// day and night temperature, the values the game's temperature node writes
KC_API bool kc_temperature_set(float day, float night);

// the area index (0 to KC_AREA_COUNT - 1) at pos, the actor's position
KC_API bool kc_area_index(const float pos[3], int32_t *out);
// the area name at pos, e.g. "CentralHyrule"; the string is the game's
KC_API bool kc_area_name(const float pos[3], const char **out);

typedef void (*kc_location_fn)(const char *name, bool need_open, bool override_cave, float dist_sq, void *user);
// each location banner the game opens; name is the game's location name
KC_API int kc_on_location_banner(kc_plugin *p, kc_location_fn fn, void *user);
// the name of the location the game reports as current; the string is the game's. Game thread.
KC_API bool kc_location_name(const char **out);

// 0 surface, 1 sky, 2 depths at pos; -1 if the game has no answer there
KC_API int32_t kc_layer_at(const float pos[3]);
// the terrain height at x, z in metres; false when the terrain is not loaded there
KC_API bool kc_ground_height(float x, float z, float *out);
// how deep water is at pos (its surface minus the ground), 0 when dry or unknown; kc_water_depth (physics.h) is
// how deep an actor stands in water
KC_API bool kc_water_depth_at(const float pos[3], float *out);
// the terrain texture index at x, z
KC_API bool kc_terrain_index(float x, float z, int32_t *out);
// the terrain material name at x, z, e.g. "Material_Grass_Leaf"; the string is the game's
KC_API bool kc_terrain_material(float x, float z, const char **out);

// the gloom (miasma) level on an actor, from its condition
KC_API bool kc_gloom_on(void *actor, int32_t *out);
// the gloom level the world info uses for the actor's damage check
KC_API bool kc_miasma_level(void *actor, int32_t *out);

// the chemistry on an actor; each acts on the actor's chemical component
KC_API bool kc_chem_ignite(void *actor);
KC_API bool kc_chem_extinguish(void *actor);
// reason is the game's DetonationReason
KC_API bool kc_chem_detonate(void *actor, uint32_t reason);
KC_API bool kc_chem_dry(void *actor);
KC_API bool kc_chem_strike(void *actor);
typedef enum {
    KC_ELEMENT_FIRE,      // the fire burst of a thrown red Chuchu Jelly
    KC_ELEMENT_ICE,       // the ice burst of a thrown white Chuchu Jelly, which freezes what it reaches
    KC_ELEMENT_ELECTRIC,  // a thunder ball (shock)
    KC_ELEMENT_WATER,     // a water ball (water magic)
} kc_element;

// spawn the game's actor for an element at pos and let it go once the game has made it; false for a bad element
// or when none is free. Game thread.
KC_API bool kc_chem_at(const float pos[3], kc_element element);
// freeze an actor: kc_chem_at with KC_ELEMENT_ICE half a metre above its position
KC_API bool kc_freeze(void *actor);

// a locational light by name, with colour (r, g, b), intensity and the frames the change takes
KC_API bool kc_locational_light(const char *name, const float color[3], float intensity, int32_t frames);

typedef enum {
    KC_WORLD_CAVE = 0x40,     // the cave state (HoldWmSetCave)
    KC_WORLD_SKY = 0x20,      // the sky state (HoldWmSetSky)
    KC_WORLD_NOCAVE = 0x100,  // the no-cave state (HoldWmSetNoCave)
} kc_world_state;

// switch one of the world manager's state flags on or off; while on it is asserted every frame, as the game's cave,
// sky and no-cave nodes do; off leaves the bit as the game's own nodes do on leave
KC_API bool kc_world_flag(kc_world_state state, bool on);

// the environment palette and its time table, applied as the game's palette node does
KC_API bool kc_env_palette(const char *palette, const char *time_table, int32_t speed, int32_t apply, int32_t priority);

// the visible state of a render layer by its tag (the game's LayerTag); false when the tag is unknown
KC_API bool kc_layer_visible(int32_t tag, bool on);

// fog overwrite: change speed, density, the y density, and the near and far minimums
KC_API bool kc_fog(int32_t change_speed, float density, float y_density, float near_min, float far_min);

#ifdef __cplusplus
}
#endif
