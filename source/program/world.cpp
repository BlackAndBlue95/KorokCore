#include <cmath>
#include <cstring>
#include <limits>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t MaxCallbacks = 32;
    constexpr float DayLength = 86400.0f;
    constexpr float MaxTimeSpeed = 10.0f;
    constexpr float SceneRadius = 300.0f;

    // the world manager: its lock, the active area, and one weather block per area
    constexpr uintptr_t WmMutex = 0x20, WmArea = 0x2380, AreaBlockSize = 0xd20;
    constexpr uintptr_t BlockFlags = 0x940, BlockWind = 0xa84;
    constexpr uintptr_t BlockDay = 0xa90, BlockNight = 0xa94, BlockDayNext = 0xb80, BlockNightNext = 0xb84;
    constexpr uint64_t TemperatureSet = 0x10000;
    constexpr uintptr_t ClockBloodMoonSlot = 0xf0, ClockAreaSlot = 0x298, ClockAreaNameSlot = 0x338;
    constexpr uintptr_t WorldSceneCount = 0x2c0, WorldScenes = 0x2c8;
    constexpr uintptr_t SceneTerrain = 0x70, TerrainLayerCount = 0x540, TerrainNames = 0x568, NameList = 8;
    constexpr size_t MaterialPrefix = 2;
    constexpr uintptr_t InfoMiasma = 0x28, MiasmaRefs = 0x164, MiasmaRequirement = 0x150;
    constexpr uintptr_t FieldState = 0x128, LightObject = 0xa38;

    void* Wm() { return *At<void**>(game::WorldMgr); }

    // the lock the game's world setters take
    struct WmLock {
        void* mutex;
        explicit WmLock(void* wm) : mutex(static_cast<char*>(wm) + WmMutex) { At<void (*)(void*)>(game::MutexLock)(mutex); }
        ~WmLock() { At<void (*)(void*)>(game::MutexUnlock)(mutex); }
        WmLock(const WmLock&) = delete;
        WmLock& operator=(const WmLock&) = delete;
    };

    // the wind and weather block for the active area (0 or 1, else area 0)
    void* Block(void* wm) {
        const uint32_t area = Field<uint32_t>(wm, WmArea);
        return static_cast<char*>(wm) + (area < 2 ? area : 0) * AreaBlockSize;
    }

    void* Clock(void* wm) { return Field<void*>(wm, game::WmClock); }

    constinit uint64_t worldWanted = 0;

    // the active request block's flag word; the game's nodes OR their bit into it under the same lock
    void AssertWorldFlags(uint64_t bits) {
        void* wm = Wm();
        if (!wm || !bits) return;
        WmLock lock(wm);
        Field<uint64_t>(Block(wm), BlockFlags) |= bits;
    }

    constinit Callbacks<kc_location_fn, MaxCallbacks> banner;

    uint64_t (*BannerNext)(void*, const char*, bool, bool, float);
    uint64_t Banner(void* ui, const char* name, bool needOpen, bool overrideCave, float distSq) {
        banner.Run(name, needOpen, overrideCave, distSq);
        return BannerNext(ui, name, needOpen, overrideCave, distSq);
    }

    // the chemistry on an actor: its Chemical component
    void* Chemical(void* actor) {
        void* comp = actor ? Field<void*>(actor, game::ActorComponent) : nullptr;
        return comp ? Field<void*>(comp, game::ActorChemical) : nullptr;
    }

    // terrain: the scene under pos, or null
    void* FieldScene(const float pos[3]) {
        void* world = *At<void**>(game::WorldRoot);
        if (!world) return nullptr;
        return At<void* (*)(void*, const float*, int32_t, int32_t, float)>(game::FieldScene)(world, pos, 1, 0, SceneRadius);
    }

    // the game's ground and water status codes that mean a usable answer
    bool Ok(uint32_t status) { return status - 1 < 2; }

    // the scene under x, z and the layer byte of the cell there
    bool TerrainLayer(float x, float z, void** scene, uint8_t* layer) {
        const float pos[3] = {x, 0, z};
        const float xz[2] = {x, z};
        *scene = FieldScene(pos);
        if (!*scene) return false;
        // the cell lookup answers 0 to 2 when it found the cell
        uint32_t cell = 0xff;
        if (At<uint32_t (*)(uint32_t*, const float*, void*, int32_t)>(game::SceneCell)(&cell, xz, *scene, -1) > 2) return false;
        const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&cell);
        *layer = static_cast<int8_t>(bytes[1]) >= 0 ? bytes[3] : bytes[2];
        return true;
    }

    // the light request as the game's locational light node fills it (0x20 bytes)
    struct LightRequest {
        const char* name;
        float color[3];
        float one;
        float intensity;
        int32_t frames;
    };
    static_assert(sizeof(LightRequest) == 0x20);
    static_assert(offsetof(LightRequest, color) == 8 && offsetof(LightRequest, one) == 0x14);
    static_assert(offsetof(LightRequest, intensity) == 0x18 && offsetof(LightRequest, frames) == 0x1c);
}

// runs in RunFrame on the game thread; the game's nodes assert their flag every frame while active, and so does KC
// while a state is on
void TickWorldFlags() { AssertWorldFlags(worldWanted); }
}

using kc::At;
using kc::Field;
namespace game = kc::game;

bool kc_clock_get(float* seconds) {
    void* wm = kc::Wm();
    void* clock = wm ? kc::Clock(wm) : nullptr;
    if (!clock || !seconds) return false;
    void** vt = *static_cast<void***>(clock);
    *seconds = reinterpret_cast<float (*)(void*)>(vt[game::ClockSecondsSlot / 8])(clock);
    return true;
}

bool kc_clock_set(float seconds) {
    void* wm = kc::Wm();
    void* request = wm ? Field<void*>(wm, game::WmClockRequest) : nullptr;
    if (!request || !(seconds >= 0 && seconds < kc::DayLength)) return false;
    At<void (*)(void*, uint32_t, int32_t, float)>(game::SetClock)(request, 1, -1, seconds);
    return true;
}

bool kc_time_speed(float scale) {
    void* wm = kc::Wm();
    if (!wm || !(scale >= 0 && scale <= kc::MaxTimeSpeed)) return false;
    Field<float>(wm, game::WmTimeScale) = scale;
    return true;
}

bool kc_weather_get(void* actor, int32_t* out) {
    void* wm = kc::Wm();
    void* comp = actor ? Field<void*>(actor, game::ActorComponent) : nullptr;
    void* info = comp ? Field<void*>(comp, game::ActorWorldInfo) : nullptr;
    if (!wm || !info || !out || !(At<uint32_t (*)(void*)>(game::WmReady)(wm) & 1)) return false;
    *out = At<int32_t (*)(void*)>(game::WeatherQuery)(info);
    return true;
}

bool kc_weather_set(int32_t weather, bool now) {
    void* wm = kc::Wm();
    if (!wm || weather < 0 || weather > KC_WEATHER_MAX) return false;
    At<void (*)(void*, int32_t, uint32_t)>(game::SetWeather)(wm, weather, now);
    return true;
}

bool kc_blood_moon_day(bool* out) {
    void* wm = kc::Wm();
    void* clock = wm ? kc::Clock(wm) : nullptr;
    if (!clock || !out) return false;
    kc::WmLock lock(wm);
    void** vt = *static_cast<void***>(clock);
    *out = reinterpret_cast<uint32_t (*)(void*, uint32_t, uint32_t)>(vt[kc::ClockBloodMoonSlot / 8])(clock, 1, 1) & 1;
    return true;
}

bool kc_blood_moon_start(void) {
    void* wm = kc::Wm();
    if (!wm) return false;
    At<void (*)(void*)>(game::BloodyMoonStart)(wm);
    return true;
}

bool kc_wind_get(float out[3]) {
    void* wm = kc::Wm();
    if (!wm || !out) return false;
    kc::WmLock lock(wm);
    memcpy(out, static_cast<char*>(kc::Block(wm)) + kc::BlockWind, 3 * sizeof(float));
    return true;
}

bool kc_wind_set(float azimuth, float elevation, float speed) {
    void* wm = kc::Wm();
    if (!wm) return false;
    At<void (*)(void*, float, float, float)>(game::SetWind)(wm, azimuth, elevation, speed);
    return true;
}

bool kc_temperature_set(float day, float night) {
    void* wm = kc::Wm();
    if (!wm) return false;
    kc::WmLock lock(wm);
    char* block = static_cast<char*>(kc::Block(wm));
    Field<float>(block, kc::BlockDay) = day;
    Field<float>(block, kc::BlockDayNext) = day;
    Field<float>(block, kc::BlockNight) = night;
    Field<float>(block, kc::BlockNightNext) = night;
    Field<uint64_t>(block, kc::BlockFlags) |= kc::TemperatureSet;
    return true;
}

bool kc_area_index(const float pos[3], int32_t* out) {
    void* wm = kc::Wm();
    void* clock = wm ? kc::Clock(wm) : nullptr;
    if (!clock || !pos || !out) return false;
    void** vt = *static_cast<void***>(clock);
    const int32_t index = reinterpret_cast<int32_t (*)(void*, const float*)>(vt[kc::ClockAreaSlot / 8])(clock, pos);
    if (index < 0 || index >= KC_AREA_COUNT) return false;
    *out = index;
    return true;
}

bool kc_area_name(const float pos[3], const char** out) {
    int32_t index;
    if (!out || !kc_area_index(pos, &index)) return false;
    void* clock = kc::Clock(kc::Wm());
    void** vt = *static_cast<void***>(clock);
    const char* const* name = reinterpret_cast<const char* const* (*)(void*, int32_t)>(vt[kc::ClockAreaNameSlot / 8])(clock, index);
    if (!name) return false;
    *out = *name;
    return true;
}

int kc_on_location_banner(kc_plugin* p, kc_location_fn fn, void* user) {
    return kc::On(p, kc::banner, 0, fn, user, game::LocationBanner, reinterpret_cast<void*>(kc::Banner), reinterpret_cast<void**>(&kc::BannerNext));
}

int32_t kc_layer_at(const float pos[3]) {
    if (!pos) return -1;
    return At<int32_t (*)(const float*, int32_t)>(game::LayerAt)(pos, 1);
}

bool kc_ground_height(float x, float z, float* out) {
    const float pos[3] = {x, 0, z};
    const float xz[2] = {x, z};
    void* scene = out ? kc::FieldScene(pos) : nullptr;
    if (!scene) return false;
    float height = 0;
    if (!kc::Ok(At<uint32_t (*)(float*, const float*, void*, int32_t, int32_t, int32_t, int32_t)>(game::SceneGround)(&height, xz, scene, -1, 0, 1, 0))) return false;
    *out = height;
    return true;
}

bool kc_water_depth_at(const float pos[3], float* out) {
    void* world = *At<void**>(game::WorldRoot);
    if (!world || !pos || !out) return false;
    const char* name = At<const char*>(game::MainFieldName);
    const float xz[2] = {pos[0], pos[2]};
    void* scene = At<void* (*)(void*, const char* const*)>(game::NamedScene)(world, &name);
    if (!scene) {
        // the game's fallback: the first scene in the list, when the flag word says there is one
        void* list = Field<uint32_t>(world, kc::WorldSceneCount) ? Field<void*>(world, kc::WorldScenes) : nullptr;
        scene = list ? Field<void*>(list, 0) : nullptr;
        if (!scene) {
            *out = 0;
            return true;
        }
    }
    float level[2] = {0, 0};   // level[0] surface, level[1] ground
    if (!kc::Ok(At<uint32_t (*)(float*, const float*, void*, int32_t, int32_t, int32_t, int32_t)>(game::SceneGround)(&level[1], xz, scene, -1, 0, 1, 0)) ||
        !kc::Ok(At<uint32_t (*)(float*, const float*, void*, int32_t, int32_t)>(game::SceneWater)(level, xz, scene, -1, 0))) {
        *out = 0;
        return true;
    }
    const float depth = level[0] - level[1];
    *out = depth > 0 ? depth : 0;
    return true;
}

bool kc_terrain_index(float x, float z, int32_t* out) {
    void* scene;
    uint8_t layer;
    if (!out || !kc::TerrainLayer(x, z, &scene, &layer)) return false;
    uint32_t index = 0;
    if (!(At<uint32_t (*)(uint32_t*, void*, uint32_t)>(game::TerrainLayerIndex)(&index, scene, layer) & 1)) return false;
    *out = static_cast<int32_t>(index);
    return true;
}

bool kc_terrain_material(float x, float z, const char** out) {
    void* scene;
    uint8_t layer;
    if (!out || !kc::TerrainLayer(x, z, &scene, &layer)) return false;
    // the scene's terrain texture table: the attribute record holds one name per layer
    void* table = Field<void*>(Field<void*>(scene, kc::SceneTerrain), 0);
    if (layer >= Field<uint32_t>(table, kc::TerrainLayerCount)) return false;
    void* block = Field<void*>(table, kc::TerrainNames);
    void* names = block ? Field<void*>(block, kc::NameList) : nullptr;
    const char* name = names ? static_cast<const char*>(Field<void*>(names, layer * sizeof(void*))) : nullptr;
    if (!name) return false;
    *out = name + kc::MaterialPrefix;
    return true;
}

bool kc_gloom_on(void* actor, int32_t* out) {
    void* comp = actor ? Field<void*>(actor, game::ActorComponent) : nullptr;
    void* condition = comp ? Field<void*>(comp, game::ActorCondition) : nullptr;
    if (!condition || !out) return false;
    *out = At<int32_t (*)(void*)>(game::GloomLevel)(condition);
    return true;
}

bool kc_miasma_level(void* actor, int32_t* out) {
    void* comp = actor ? Field<void*>(actor, game::ActorComponent) : nullptr;
    void* info = comp ? Field<void*>(comp, game::ActorWorldInfo) : nullptr;
    if (!info || !out) return false;
    int32_t level = 0;
    void* holder = Field<void*>(info, kc::InfoMiasma);
    if (holder) {
        // the game holds a reference across the check
        __atomic_fetch_add(&Field<uint32_t>(holder, kc::MiasmaRefs), 1, __ATOMIC_RELAXED);
        void* requirement = Field<void*>(holder, kc::MiasmaRequirement);
        const uint8_t* enabled = requirement ? At<const uint8_t* (*)(void*)>(game::MiasmaCheck)(requirement) : nullptr;
        if (enabled && *enabled) level = At<int32_t (*)(void*)>(game::MiasmaLevel)(info);
        void* ref = holder;
        At<void (*)(void*)>(game::ReleaseRef)(&ref);
    }
    *out = level;
    return true;
}

bool kc_chem_ignite(void* actor) {
    void* chemical = kc::Chemical(actor);
    if (!chemical) return false;
    At<void (*)(void*, int32_t, int32_t)>(game::ChemIgnite)(chemical, 2, -1);
    return true;
}

bool kc_chem_extinguish(void* actor) {
    void* chemical = kc::Chemical(actor);
    if (!chemical) return false;
    At<void (*)(void*, int32_t, int32_t)>(game::ChemExtinguish)(chemical, 0, -1);
    return true;
}

bool kc_chem_detonate(void* actor, uint32_t reason) {
    void* chemical = kc::Chemical(actor);
    if (!chemical) return false;
    const float none = std::numeric_limits<float>::quiet_NaN();
    At<void (*)(void*, uint32_t, int32_t, const float*)>(game::ChemDetonate)(chemical, reason, -1, &none);
    return true;
}

bool kc_chem_dry(void* actor) {
    void* chemical = kc::Chemical(actor);
    if (!chemical) return false;
    At<void (*)(void*)>(game::ChemDry)(chemical);
    return true;
}

bool kc_chem_strike(void* actor) {
    void* chemical = kc::Chemical(actor);
    if (!chemical) return false;
    At<void (*)(void*, uint32_t, uint32_t)>(game::ChemStrike)(chemical, 2, 0);
    return true;
}

bool kc_freeze(void* actor) {
    float pos[3];
    if (!kc_actor_pos(actor, pos)) return false;
    // the field's 1 m sphere, raised off the feet onto the body
    pos[1] += 0.5f;
    return kc_chem_at(pos, KC_ELEMENT_ICE);
}

bool kc_locational_light(const char* name, const float color[3], float intensity, int32_t frames) {
    if (!name || !color) return false;
    void* root = *At<void**>(game::FieldRoot);
    void* field = root ? Field<void*>(root, kc::FieldState) : nullptr;
    void* light = field ? Field<void*>(field, kc::LightObject) : nullptr;
    if (!light) return false;
    kc::LightRequest request = {name, {color[0], color[1], color[2]}, 1.0f, intensity, frames};
    At<void (*)(void*, const kc::LightRequest*)>(game::LightRequest)(light, &request);
    return true;
}

bool kc_world_flag(kc_world_state state, bool on) {
    void* wm = kc::Wm();
    if (!wm) return false;
    const uint64_t bit = static_cast<uint64_t>(state);
    if (on) {
        kc::worldWanted |= bit;
        kc::AssertWorldFlags(bit);
        return true;
    }
    kc::worldWanted &= ~bit;
    return true;
}

bool kc_env_palette(const char* palette, const char* time_table, int32_t speed, int32_t apply, int32_t priority) {
    void* wm = kc::Wm();
    if (!wm || !palette || !time_table) return false;
    At<void (*)(void*, const char*, const char*, int32_t, int32_t, int32_t)>(game::EnvPalette)(wm, palette, time_table, speed, apply, priority);
    return true;
}
