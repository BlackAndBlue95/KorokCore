#include "core.hpp"

namespace kc {
namespace {
    // the scene's system array: count and entries
    constexpr uintptr_t SystemCount = 0x50, Systems = 0x58;
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

bool kc_location_name(const char** out) {
    if (!out) return false;
    void* scene = *At<void**>(game::SystemScene);
    void* systems = scene ? At<void* (*)(void*)>(game::SceneSystems)(scene) : nullptr;
    if (!systems || Field<uint32_t>(systems, kc::SystemCount) <= game::LocationSystem) return false;
    void* entries = Field<void*>(systems, kc::Systems);
    void* system = entries ? Field<void*>(entries, game::LocationSystem * sizeof(void*)) : nullptr;
    void* ui = nullptr;
    if (game::build == game::Build::V143) ui = kc::Typed(system, game::LocationUiKey);
    else if (system) ui = At<void* (*)(void*)>(game::LocationUi)(system);
    if (!ui) return false;
    void* record = At<void* (*)(void*)>(game::LocationName)(ui);
    const char* name = record ? *static_cast<const char**>(record) : nullptr;
    if (!name) return false;
    *out = name;
    return true;
}
