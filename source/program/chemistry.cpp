#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t MaxSpawns = 8;
    constexpr int SpawnFrames = 600;   // frames an element actor is held before it is let go

    // the game's own actor for each kc_element
    const char* const ElementActor[] = {
        "Wizzrobe_WeatherFireBall",
        "ExpandChuchuJellyIceField",
        "DragonThunderBall",
        "Lizalfos_Water",
    };

    struct Spawn {
        kc_handle handle;
        int frames;
        bool used;
    };
    constinit Spawn spawns[MaxSpawns];

    // lets go of the actor once the game has created it, or after SpawnFrames frames; runs as a frame task
    void Release(void* user) {
        Spawn& s = *static_cast<Spawn*>(user);
        if (kc_spawned(&s.handle) || --s.frames <= 0) {
            kc_release(&s.handle);
            s.used = false;
            return;
        }
        if (kc_task(Release, &s) != KC_OK) {
            kc_release(&s.handle);
            s.used = false;
        }
    }
}
}

bool kc_chem_at(const float pos[3], kc_element element) {
    if (!pos || element < KC_ELEMENT_FIRE || element > KC_ELEMENT_WATER) return false;
    for (kc::Spawn& s : kc::spawns) {
        if (s.used) continue;
        memset(&s.handle, 0, sizeof(s.handle));
        if (!kc_spawn(kc::ElementActor[element], pos, nullptr, nullptr, &s.handle)) return false;
        s.frames = kc::SpawnFrames;
        s.used = true;
        if (kc_task(kc::Release, &s) != KC_OK) {
            kc_release(&s.handle);
            s.used = false;
            return false;
        }
        return true;
    }
    return false;
}
