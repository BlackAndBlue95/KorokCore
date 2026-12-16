#include <cstring>

#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    constexpr size_t MaxCallbacks = 32;
    constexpr uint8_t NoType = 0xff;
    constexpr int16_t NoIndex = -1;
    // the link's kind byte: 0x8 set = effect (the game's Effect manager), clear = sound (the Sound manager)
    constexpr uintptr_t LinkKind = 0x19;
    constexpr uint8_t EffectFlag = 0x8;

    // the effect holder's XLink user
    constexpr uintptr_t HolderLink = 0x70;

    void Clear(kc_fx_handle* h) {
        h->b[0] = NoType;
        h->b[2] = h->b[3] = 0xff;
        memset(h->b + 4, 0, 4);
    }

    // a handle names an instance by type (byte 0), index (int16 at 2) and serial (u32 at 4); the instance keeps its
    // serial at +0x20 until the slot is reused
    constexpr uintptr_t InstanceSerial = 0x20;

    bool Live(const kc_fx_handle* h) {
        if (!h) return false;
        int16_t index;
        memcpy(&index, h->b + 2, sizeof(index));
        return h->b[0] != NoType && index != NoIndex;
    }

    constinit Callbacks<kc_emit_fn, MaxCallbacks> effects, sounds;
    constinit bool emitArmed;

    using EmitFn = void (*)(void* user, const char* key, void* handle, uint64_t extra);
    EmitFn EmitNext;

    // The emit hook runs the callbacks before the game's emit, so a callback can rewrite or drop the key.
    void Emit(void* user, const char* key, void* handle, uint64_t extra) {
        if (!user) return EmitNext(user, key, handle, extra);
        const char* k = key;
        if (Field<uint8_t>(user, LinkKind) & EffectFlag) effects.Run(&k, user);
        else sounds.Run(&k, user);
        if (!k) {
            if (handle) Clear(static_cast<kc_fx_handle*>(handle));
            return;
        }
        EmitNext(user, k, handle, extra);
    }

    void* Holder(void* actor) { return actor ? At<void* (*)(void*)>(game::EffectHolder)(actor) : nullptr; }

    // the game's emit takes the link, a key and the handle, and the caller's handle is only written on success
    bool EmitTo(void* link, const char* name, kc_fx_handle* handle) {
        if (!link || !name || !handle) return false;
        Clear(handle);
        At<void (*)(void*, const char*, kc_fx_handle*, uint64_t)>(game::EffectEmit)(link, name, handle, 0);
        return Live(handle);
    }
}

int OnEmit(const kc_plugin* p, bool sound, kc_emit_fn fn, void* user) {
    auto& list = sound ? sounds : effects;
    int r = On(p, list, 0, fn, user);
    if (r != KC_OK || emitArmed) return r;
    r = AddFunc(&core, game::EffectEmit, CoreOrder, reinterpret_cast<void*>(Emit), reinterpret_cast<void**>(&EmitNext));
    if (r == KC_OK) emitArmed = true;
    else list.count--;
    return r;
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

bool kc_effect_emit(void* actor, const char* name, kc_fx_handle* handle) {
    void* holder = kc::Holder(actor);
    return holder && kc::EmitTo(Field<void*>(holder, kc::HolderLink), name, handle);
}

bool kc_effect_emit_at(void* actor, const float pos[3], const char* name, kc_fx_handle* handle) {
    static constexpr float unit[3] = {1, 1, 1};
    if (!pos || !kc_effect_emit(actor, name, handle)) return false;
    return kc_effect_move(handle, pos, unit);
}

bool kc_effect_move(kc_fx_handle* handle, const float pos[3], const float scale[3]) {
    if (!handle || !pos || !scale || !kc::Live(handle)) return false;
    At<void (*)(void*, const float*, const float*)>(game::EffectMove)(handle, pos, scale);
    return true;
}

bool kc_effect_matrix(kc_fx_handle* handle, const float mtx[12], const float scale[3]) {
    if (!handle || !mtx || !scale || !kc::Live(handle)) return false;
    At<void (*)(void*, const float*, const float*)>(game::EffectMatrix)(handle, mtx, scale);
    return true;
}

void kc_effect_fade(kc_fx_handle* handle, int32_t frames) {
    if (handle && kc::Live(handle)) At<void (*)(void*, int32_t)>(game::EffectFade)(handle, frames);
}

void kc_effect_kill(kc_fx_handle* handle) {
    if (handle && kc::Live(handle)) At<void (*)(void*)>(game::EffectKill)(handle);
}

bool kc_fx_alive(const kc_fx_handle* handle) {
    if (!kc::Live(handle)) return false;
    const int8_t type = int8_t(handle->b[0]);
    int16_t index;
    uint32_t serial;
    memcpy(&index, handle->b + 2, sizeof(index));
    memcpy(&serial, handle->b + 4, sizeof(serial));
    if (type < 0) return false;
    char* const* pools = *At<char* const* const*>(game::FxPools);
    const int64_t* sizes = *At<const int64_t* const*>(game::FxSizes);
    char* instance = pools[type] + sizes[type] * index;
    return instance && Field<uint32_t>(instance, kc::InstanceSerial) == serial;
}

bool kc_effect_prop(void* actor, const char* name, int32_t value) {
    void* holder = kc::Holder(actor);
    if (!holder || !name) return false;
    At<void (*)(void*, uint32_t, int32_t)>(game::EffectProperty)(holder, kc::Hash(name), value);
    return true;
}

int kc_on_effect(kc_plugin* p, kc_emit_fn fn, void* user) { return kc::OnEmit(p, false, fn, user); }
