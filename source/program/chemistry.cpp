#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t MaxSpawns = 8;
    constexpr int SpawnFrames = 600;   // frames an element actor is held before it is let go

    // the game's own actor for each kc_element
    const char* const ElementActor[] = {
        "ExpandChuchuJellyFireField",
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

    // ends the request once the game has made the actor, as the game's own spawners do, or after SpawnFrames frames;
    // runs as a frame task
    void Release(void* user) {
        Spawn& s = *static_cast<Spawn*>(user);
        const int32_t state = kc_spawn_state(&s.handle);
        if (state != KC_SPAWN_PENDING || --s.frames <= 0) {
            if (state == KC_SPAWN_READY) kc_spawn_take(&s.handle);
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
