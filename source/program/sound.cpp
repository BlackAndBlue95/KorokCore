#include <cstddef>
#include <cstdio>
#include <cstring>

#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    // the sound link is holder+0x78, next to the effect link at +0x70
    constexpr uintptr_t SoundLink = 0x78;
    constexpr float MaxVolume = 128;
    constexpr int32_t BusCount = 3;

    struct Bgm {
        uint64_t d[3];
    };
    static_assert(sizeof(Bgm) == sizeof(kc_bgm));

    // the BGM owner, whose +0x38 is the BGM module that the start call takes
    void* BgmOwner() {
        using Fn = void* (*)();
        return At<Fn>(game::BgmOwnerFn)();
    }

    void* BgmModule() {
        void* owner = BgmOwner();
        return owner ? Field<void*>(owner, 0x38) : nullptr;
    }

    void* Audio() {
        void* const* var = *At<void* const* const*>(game::AudioObject);
        return var ? *var : nullptr;
    }

    bool Playable(const kc_fx_handle* h) {
        if (!h) return false;
        int16_t index;
        memcpy(&index, h->b + 2, sizeof(index));
        return h->b[0] != 0xff && index != -1;
    }

    void Clear(kc_fx_handle* h) {
        h->b[0] = 0xff;
        h->b[2] = h->b[3] = 0xff;
        memset(h->b + 4, 0, 4);
    }

    constexpr size_t VoiceNameSize = 0x80;
    constexpr size_t MetaPathSize = 0x100;
    constexpr char EvtmSuffix[] = ".evtm";

    // the game's sead string for the metadata path: data pointer, buffer size, then the buffer
    struct MetaPath {
        char* data;
        int32_t size;
        char buf[MetaPathSize];
    };
    static_assert(offsetof(MetaPath, buf) == 0xc);

    void* EventManager() { return *At<void**>(game::EventMgr); }

    // the GameEventMetadata entry named name (the entry's name pointer at +8, its buffer size at +0x10)
    void* MetaEntry(void* manager, const char* name) {
        void* list = Field<void*>(manager, game::EventMetaList);
        if (!list) return nullptr;
        const int32_t count = Field<int32_t>(list, game::EventMetaCount);
        void* const* entries = Field<void* const*>(list, game::EventMetaEntries);
        for (int32_t i = 0; entries && i < count; i++) {
            void* e = entries[i];
            if (!e) continue;
            const char* n = Field<const char*>(e, 8);
            const int32_t size = Field<int32_t>(e, 0x10);
            if (n && strlen(name) < size_t(size) && strncmp(n, name, size) == 0) return e;
        }
        return nullptr;
    }
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

bool kc_sound_play(void* actor, const char* key, kc_fx_handle* handle) {
    void* holder = actor && key && handle ? At<void* (*)(void*)>(game::EffectHolder)(actor) : nullptr;
    if (!holder || !Field<void*>(holder, kc::SoundLink)) return false;
    // the game's call takes an effect handle and a sound handle, eight bytes each; mode 1 plays only the sound
    kc_fx_handle pair;
    kc::Clear(&pair);
    memcpy(pair.b + 8, pair.b, 8);
    At<void (*)(void*, const char* const*, void*, uint32_t)>(game::HolderPlay)(holder, &key, pair.b, 1);
    kc::Clear(handle);
    memcpy(handle->b, pair.b + 8, 8);
    return kc::Playable(handle);
}

bool kc_sound_hold(void* actor, const char* key, kc_fx_handle* handle) {
    void* holder = actor && key && handle ? At<void* (*)(void*)>(game::EffectHolder)(actor) : nullptr;
    void* link = holder ? Field<void*>(holder, kc::SoundLink) : nullptr;
    if (!link) return false;
    // the sound half of the game's hold call (sub_a3a8a0, mode 1)
    void* kind = *At<void* const*>(game::HoldKind);
    At<void (*)(void*, const char*, kc_fx_handle*, void*, uint64_t)>(game::HoldFind)(link, key, handle, kind, 0);
    At<void (*)(kc_fx_handle*)>(game::HoldMark)(handle);
    return kc::Playable(handle);
}

bool kc_sound_play_link(void* link, const char* key, kc_fx_handle* handle) {
    if (!link || !key || !handle) return false;
    kc::Clear(handle);
    At<void (*)(void*, const char*, kc_fx_handle*, uint64_t)>(game::EffectEmit)(link, key, handle, 0);
    return kc::Playable(handle);
}

void kc_sound_play_ui(void* screen, const char* key) {
    if (!screen || !key) return;
    using Fn = void (*)(void*, const char*);
    reinterpret_cast<Fn>((*static_cast<void***>(screen))[game::ScreenSoundVt / 8])(screen, key);
}

void kc_sound_stop(kc_fx_handle* handle) {
    if (kc::Playable(handle)) At<void (*)(void*)>(game::EffectKill)(handle);
}

void kc_sound_fade(kc_fx_handle* handle, int32_t frames) {
    if (kc::Playable(handle)) At<void (*)(void*, int32_t)>(game::EffectFadeByKey)(handle, frames);
}

bool kc_bgm_start(const char* name, kc_bgm* out) {
    void* bgm = kc::BgmModule();
    if (!bgm || !name || !out) return false;
    const char* n = name;
    const kc::Bgm h = At<kc::Bgm (*)(void*, const char**)>(game::BgmStart)(bgm, &n);
    memcpy(out, &h, sizeof(*out));
    return out->d[0] != 0;
}

void kc_bgm_stop(kc_bgm* bgm) {
    if (bgm && bgm->d[0]) At<void (*)(void*)>(game::BgmStop)(bgm);
}

void kc_bgm_stop_name(const char* name, bool fade) {
    void* bgm = At<void* (*)()>(game::BgmPlayerFn)();
    if (!bgm || !name) return;
    const char* n = name;
    At<void (*)(void*, const char**, int32_t)>(game::BgmStopByName)(bgm, &n, fade ? 1 : 0);
}

void kc_bgm_scene_off(void) { At<void (*)()>(game::BgmSceneOff)(); }

bool kc_bgm_set_s32(const char* bgm, const char* property, int32_t value) {
    if (!bgm || !property) return false;
    void* owner = At<void* (*)()>(game::BgmTableOwner)();
    void* table = owner ? Field<void*>(owner, 0x38) : nullptr;
    if (!table) return false;
    void* entry = nullptr;
    if (!At<bool (*)(void*, void**, uint32_t)>(game::BgmFind)(table, &entry, kc::Hash(bgm)) || !entry) return false;
    At<void (*)(void**, uint32_t, int32_t)>(game::BgmSetS32)(&entry, kc::Hash(property), value);
    return true;
}

bool kc_volume(float level, int32_t bus) {
    void* audio = kc::Audio();
    if (!audio || !(level >= 0 && level <= kc::MaxVolume) || bus < 0 || bus >= kc::BusCount) return false;
    At<void (*)(void*, float, int32_t)>(game::AudioVolume)(audio, level, bus);
    return true;
}

int kc_on_sound(kc_plugin* p, kc_emit_fn fn, void* user) { return kc::OnEmit(p, true, fn, user); }

bool kc_voice_play(const char* evtm, const char* cue) {
    if (!evtm || !cue || !*evtm || !*cue) return false;
    size_t n = strlen(evtm);
    const size_t suffix = sizeof(kc::EvtmSuffix) - 1;
    if (n > suffix && strcmp(evtm + n - suffix, kc::EvtmSuffix) == 0) n -= suffix;
    if (n == 0 || n >= kc::VoiceNameSize) return false;
    char name[kc::VoiceNameSize];
    memcpy(name, evtm, n);
    name[n] = 0;

    void* voices = At<void* (*)()>(game::VoiceManager)();
    if (!voices) return false;
    void* entry = kc::MetaEntry(kc::EventManager(), name);
    if (!entry) return false;

    // the metadata file, loaded as the voice node does; the entry is bound and started once it is ready
    kc::MetaPath path = {};
    path.data = path.buf;
    path.size = kc::MetaPathSize;
    snprintf(path.buf, sizeof(path.buf), "Work/Event/GameEventMetadata/%s.game__event__GameEventMetadata.gyml", name);
    void* loader = Field<void*>(**At<void***>(game::MetaLoaderGot), game::MetaLoaderField);
    if (!At<void* (*)(void*, const kc::MetaPath*)>(game::MetaLoad)(loader, &path)) return false;
    void* const* vt = *static_cast<void* const* const*>(entry);
    reinterpret_cast<void (*)(void*, void*)>(vt[0])(entry, At<void* (*)()>(game::MessageSystem)());
    reinterpret_cast<void (*)(void*)>(vt[game::MetaStartSlot / 8])(entry);

    const char* empty = *At<const char* const*>(game::EmptyString);
    At<void (*)(void*, const char*, const char*, uint32_t, const char*, uint32_t)>(game::VoiceStart)(voices, name, cue, 0, empty, 0);
    return true;
}
