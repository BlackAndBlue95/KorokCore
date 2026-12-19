#include "core.hpp"

namespace kc {
namespace {
    constexpr uintptr_t TagIds = 8;
    constexpr uintptr_t RootLayers = 0x28;
    constexpr uintptr_t LayerOwner = 0x20, LayerBits = 0x88;
    constexpr game::Ver OwnerMutex = {0x488, 0x460};
    constexpr uint16_t Visible = 1;

    bool KnownTag(uint32_t tag) {
        if (!__atomic_load_n(At<uint8_t*>(game::LayerTagsReady), __ATOMIC_ACQUIRE)) return false;
        const uint32_t count = *At<uint32_t*>(game::LayerTags);
        const uint32_t* ids = *At<uint32_t**>(game::LayerTags + TagIds);
        for (uint32_t i = 0; i < count; i++) {
            if (ids[i] == tag) return true;
        }
        return false;
    }
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

bool kc_fog(int32_t change_speed, float density, float y_density, float near_min, float far_min) {
    void* wm = *At<void**>(game::WorldMgr);
    if (!wm) return false;
    // 1.4.3 tests the whole register, so the speed goes in zero-extended
    const uint64_t speed = static_cast<uint32_t>(change_speed);
    At<void (*)(void*, uint64_t, float, float, float, float)>(game::Fog)(wm, speed, density, y_density, near_min, far_min);
    return true;
}

bool kc_layer_visible(int32_t tag, bool on) {
    if (!kc::KnownTag(static_cast<uint32_t>(tag))) return false;
    void* root = *At<void**>(game::LayerGlobal);
    void* manager = root ? Field<void*>(root, kc::RootLayers) : nullptr;
    void* layer = manager ? At<void* (*)(void*, uint32_t)>(game::LayerLookup)(manager, static_cast<uint32_t>(tag)) : nullptr;
    if (!layer) return false;
    uint16_t& bits = Field<uint16_t>(layer, kc::LayerBits);
    if (((bits & kc::Visible) != 0) == on) return true;
    // the layer's owner holds the lock for its visible bit
    void* mutex = static_cast<char*>(Field<void*>(layer, kc::LayerOwner)) + kc::OwnerMutex;
    At<void (*)(void*)>(game::MutexLock)(mutex);
    bits = static_cast<uint16_t>((bits & ~kc::Visible) | (on ? kc::Visible : 0));
    At<void (*)(void*)>(game::MutexUnlock)(mutex);
    return true;
}
