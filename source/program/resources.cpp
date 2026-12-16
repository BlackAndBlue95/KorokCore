#include <cstdio>
#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t MaxFilters = 32;
    constexpr size_t MaxRedirects = 64;
    constexpr size_t MaxServed = 64;
    constexpr size_t NameSize = 128;
    constexpr size_t RingSlots = 16;
    constexpr uint32_t RingSize = 256;

    // the game's device offsets: the mount name, a FileObj's handle, position and flag, the device's status
    constexpr uintptr_t MountName = 0x60, Status = 0x5c;
    constexpr uintptr_t Handle = 0x18, Position = 0x20, FileFlag = 0x28;

    // the name builder's request: the name pointer, and the flags whose bit 1 adds .szs, bit 2 .zs and bit 3 .mc
    constexpr uintptr_t BuildName = 0x2d8, BuildFlags = 0x4;
    constexpr uint8_t Suffixes = 0x0e;

    constexpr size_t LayerCount = 26;

    struct Redirect {
        char from[NameSize];
        char to[NameSize];
    };

    struct Served {
        char name[NameSize];
        const uint8_t* data;
        uint32_t size;
        bool used;
    };

    constinit Callbacks<kc_resource_fn, MaxFilters> filters;
    constinit Redirect redirects[MaxRedirects];
    constinit size_t redirectCount;
    constinit Served served[MaxServed];
    constinit uint32_t aliasCount;

    // LayerEntityCollection of Phive/Config/PhiveConfig.byml (Bootup pack), in index order; checked against that file
    constexpr const char* LayerNames[LayerCount] = {
        "Object", "SmallObject", "GroundObject", "Player", "Friendly", "Character", "HugeCharacter", "Water",
        "GroundHighRes", "GroundHighResSmooth", "GroundHighResRough", "GroundStaticTree", "HitOnlyGround",
        "CharacterSight", "CameraSight", "CameraBody", "NoHit", "CustomReceiver", "Fluid", "UltraHandBlocker",
        "Smoke", "Gas", "Tar", "LowTree", "IK", "RiddenRaumiGolem",
    };

    // the game's write modes are 1 to 3 (the raw mode table at 0x3829588); everything else opens for reading
    bool ReadMode(int mode) { return mode < 1 || mode > 3; }

    bool ContentDevice(void* dev) { return dev && std::strcmp(Field<const char*>(dev, MountName), "content") == 0; }

    Served* Find(const char* name) {
        for (Served& s : served)
            if (s.used && std::strcmp(s.name, name) == 0) return &s;
        return nullptr;
    }

    Served* Claim(const char* name) {
        for (Served& s : served)
            if (!s.used) {
                std::strcpy(s.name, name);
                s.used = true;
                return &s;
            }
        return nullptr;
    }

    const char* RedirectTarget(const char* from) {
        for (size_t i = 0; i < redirectCount; i++)
            if (std::strcmp(redirects[i].from, from) == 0) return redirects[i].to;
        return nullptr;
    }

    bool Redirected(const char* name) {
        for (size_t i = 0; i < redirectCount; i++)
            if (std::strcmp(redirects[i].from, name) == 0 || std::strcmp(redirects[i].to, name) == 0) return true;
        return false;
    }

    // a served or redirected name is read as plain bytes, so the builder adds no .szs, .zs or .mc to it
    void Plain(kc_regs* r, void*) {
        void* req = reinterpret_cast<void*>(r->x[0]);
        const char* name = Field<const char*>(req, BuildName);
        if (name && (Find(name) || Redirected(name))) Field<uint8_t>(req, BuildFlags) &= uint8_t(~Suffixes);
    }

    int ArmNames() {
        static constinit int armed = -1;
        if (armed < 0) armed = AddInline(&core, game::ResourceName, CoreOrder, Plain, nullptr);
        return armed;
    }

    // a served file's handle is the address of its table entry
    Served* FromHandle(void* handle) {
        const auto h = reinterpret_cast<uintptr_t>(handle);
        const auto base = reinterpret_cast<uintptr_t>(served);
        if (h < base || h >= base + sizeof(served) || (h - base) % sizeof(Served)) return nullptr;
        Served* s = reinterpret_cast<Served*>(h);
        return s->used ? s : nullptr;
    }

    uint32_t (*ResourceNext)(void*, void*, const char**, void*);
    uint32_t ResourceRequest(void* mgr, void* req, const char** name, void* info) {
        if (!name || !*name) return ResourceNext(mgr, req, name, info);
        const size_t n = std::strlen(*name);
        if (n >= RingSize) return ResourceNext(mgr, req, name, info);

        // a ring of copies: the rewritten name must outlive this call only, and nested requests take other slots
        static constinit char ring[RingSlots][RingSize];
        static constinit uint32_t cursor;
        char* buf = ring[cursor++ % RingSlots];
        std::memcpy(buf, *name, n + 1);
        for (size_t i = 0; i < redirectCount; i++)
            if (std::strcmp(buf, redirects[i].from) == 0) {
                std::strncpy(buf, redirects[i].to, RingSize - 1);
                buf[RingSize - 1] = 0;
                break;
            }
        filters.Run(buf, RingSize);

        const char* rewritten = buf;
        return ResourceNext(mgr, req, &rewritten, info);
    }

    int ArmResource() {
        static constinit int armed = -1;
        if (armed < 0) armed = AddFunc(&core, game::ResourceRequest, CoreOrder, reinterpret_cast<void*>(ResourceRequest), reinterpret_cast<void**>(&ResourceNext));
        return armed;
    }

    void* (*OpenNext)(void*, void*, const char**, int);
    void* Open(void* dev, void* f, const char** name, int mode) {
        if (ReadMode(mode) && ContentDevice(dev) && name && *name) {
            if (Served* s = Find(*name)) {
                Field<void*>(f, Handle) = s;
                Field<int64_t>(f, Position) = 0;
                Field<uint8_t>(f, FileFlag) = 0;
                Field<uint32_t>(dev, Status) = 0;
                return dev;
            }
        }
        return OpenNext(dev, f, name, mode);
    }

    bool (*CloseNext)(void*, void*);
    bool Close(void* dev, void* f) {
        if (!FromHandle(Field<void*>(f, Handle))) return CloseNext(dev, f);
        Field<uint32_t>(dev, Status) = 0;
        return true;
    }

    bool (*FlushNext)(void*, void*);
    bool Flush(void* dev, void* f) {
        if (!FromHandle(Field<void*>(f, Handle))) return FlushNext(dev, f);
        Field<uint32_t>(dev, Status) = 0;
        return true;
    }

    bool (*ReadNext)(void*, uint32_t*, void*, void*, uint32_t);
    bool Read(void* dev, uint32_t* count, void* f, void* buf, uint32_t size) {
        Served* s = FromHandle(Field<void*>(f, Handle));
        if (!s) return ReadNext(dev, count, f, buf, size);
        int64_t& pos = Field<int64_t>(f, Position);
        const uint64_t left = pos < int64_t(s->size) ? s->size - uint64_t(pos) : 0;
        const uint32_t n = size < left ? size : uint32_t(left);
        if (n) std::memcpy(buf, s->data + pos, n);
        pos += n;
        if (count) *count = n;
        Field<uint32_t>(dev, Status) = 0;
        return true;
    }

    bool (*SizeNext)(void*, uint32_t*, void*);
    bool Size(void* dev, uint32_t* out, void* f) {
        Served* s = FromHandle(Field<void*>(f, Handle));
        if (!s) return SizeNext(dev, out, f);
        if (out) *out = s->size;
        Field<uint32_t>(dev, Status) = 0;
        return true;
    }

    int ArmServe() {
        static constinit int armed = -1;
        if (armed < 0) {
            armed = AddFunc(&core, game::ContentOpen, CoreOrder, reinterpret_cast<void*>(Open), reinterpret_cast<void**>(&OpenNext));
            if (armed == KC_OK) armed = AddFunc(&core, game::ContentClose, CoreOrder, reinterpret_cast<void*>(Close), reinterpret_cast<void**>(&CloseNext));
            if (armed == KC_OK) armed = AddFunc(&core, game::ContentFlush, CoreOrder, reinterpret_cast<void*>(Flush), reinterpret_cast<void**>(&FlushNext));
            if (armed == KC_OK) armed = AddFunc(&core, game::ContentRead, CoreOrder, reinterpret_cast<void*>(Read), reinterpret_cast<void**>(&ReadNext));
            if (armed == KC_OK) armed = AddFunc(&core, game::ContentSize, CoreOrder, reinterpret_cast<void*>(Size), reinterpret_cast<void**>(&SizeNext));
            if (armed == KC_OK) armed = ArmNames();
        }
        return armed;
    }

    // adds the redirect from prefix + arg + suffix to file
    int RedirectNamed(kc_plugin* p, const char* prefix, const char* arg, const char* suffix, const char* file) {
        if (!p || !arg || !*arg || !file) return KC_EARGS;
        const size_t a = std::strlen(prefix), b = std::strlen(arg), c = std::strlen(suffix);
        if (a + b + c >= NameSize) return KC_EARGS;
        char from[NameSize];
        std::memcpy(from, prefix, a);
        std::memcpy(from + a, arg, b);
        std::memcpy(from + a + b, suffix, c + 1);
        return kc_redirect_resource(p, from, file);
    }
}
}

int kc_filter_resource(kc_plugin* p, int order, kc_resource_fn fn, void* user) {
    if (!p || !fn) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const int r = kc::ArmResource();
    return r == KC_OK ? kc::filters.Add(order, fn, user) : r;
}

int kc_redirect_resource(kc_plugin* p, const char* from, const char* to) {
    if (!p || !from || !to || !*from || std::strlen(from) >= kc::NameSize || std::strlen(to) >= kc::NameSize) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    int r = kc::ArmResource();
    if (r == KC_OK) r = kc::ArmNames();
    if (r != KC_OK) return r;
    for (size_t i = 0; i < kc::redirectCount; i++)
        if (std::strcmp(kc::redirects[i].from, from) == 0) return KC_ECONFLICT;
    if (kc::redirectCount == kc::MaxRedirects) return KC_EFULL;
    kc::Redirect& e = kc::redirects[kc::redirectCount++];
    std::strcpy(e.from, from);
    std::strcpy(e.to, to);
    return KC_OK;
}

int kc_serve_bytes(kc_plugin* p, const char* name, const void* data, uint32_t size) {
    if (!p || !name || !*name || !data || std::strlen(name) >= kc::NameSize) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    const int r = kc::ArmServe();
    if (r != KC_OK) return r;
    const auto bytes = static_cast<const uint8_t*>(data);

    if (kc::Served* s = kc::Find(name)) {
        s->data = bytes;
        s->size = size;
        if (const char* alias = kc::RedirectTarget(name))
            if (kc::Served* a = kc::Find(alias)) {
                a->data = bytes;
                a->size = size;
            }
        return KC_OK;
    }
    if (kc::RedirectTarget(name)) return KC_ECONFLICT;

    // the plain entry answers direct opens; the alias is what the filter sees, so no pack holds it. The alias keeps
    // the name's extensions, which the loader reads the file's type from
    const char* base = std::strrchr(name, '/');
    const char* ext = std::strchr(base ? base + 1 : name, '.');
    char alias[kc::NameSize];
    const int n = std::snprintf(alias, sizeof(alias), "KC/served/%u%s", kc::aliasCount, ext ? ext : "");
    if (n < 0 || size_t(n) >= sizeof(alias)) return KC_EARGS;
    kc::Served* s = kc::Claim(name);
    kc::Served* a = s ? kc::Claim(alias) : nullptr;
    if (!a) {
        if (s) s->used = false;
        return KC_EFULL;
    }
    const int rr = kc_redirect_resource(p, name, alias);
    if (rr != KC_OK) {
        s->used = false;
        a->used = false;
        return rr;
    }
    kc::aliasCount++;
    s->data = a->data = bytes;
    s->size = a->size = size;
    return KC_OK;
}

int kc_ai_root_set(kc_plugin* p, const char* actor, const char* file) {
    return kc::RedirectNamed(p, "AI/", actor, ".root.ainb", file);
}

int kc_ai_schedule_set(kc_plugin* p, const char* schedule, const char* file) {
    return kc::RedirectNamed(p, "Component/AIScheduleParam/", schedule, ".game__component__AIScheduleParam.bgyml", file);
}

int kc_actor_param_set(kc_plugin* p, const char* actor, const char* file) {
    return kc::RedirectNamed(p, "Actor/", actor, ".engine__actor__ActorParam.bgyml", file);
}

int kc_actor_model_replace(kc_plugin* p, const char* ref, const char* file) {
    return kc::RedirectNamed(p, "Component/ReplaceModelParam/", ref, ".game__component__ReplaceModelParam.bgyml", file);
}

int kc_player_param_set(kc_plugin* p, kc_player_param which, const char* file) {
    switch (which) {
    case KC_PLAYER_CONDITION_PARAM: return kc_redirect_resource(p, "Component/ConditionParam/Player.game__component__ConditionParam.bgyml", file);
    case KC_PLAYER_GAME_PARAM: return kc_redirect_resource(p, "Player/PlayerGameParam/Player.game__player__PlayerGameParam.bgyml", file);
    }
    return KC_EARGS;
}

int kc_palette_file(kc_plugin* p, const char* name, const char* file) {
    return kc::RedirectNamed(p, "WorldMgr/ResEnvPalette/", name, ".game__wm__ResEnvPalette.bgyml", file);
}

int kc_draw_param_set(kc_plugin* p, const char* file) {
    return kc_redirect_resource(p, "System/GameGraphics/ModelSceneExtensionParam/Default.game__gfx__ModelSceneExtensionParam.bgyml", file);
}

const char* kc_layer_name(uint32_t index) { return index < kc::LayerCount ? kc::LayerNames[index] : nullptr; }
