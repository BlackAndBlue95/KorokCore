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

#ifdef __cplusplus
}
#endif
