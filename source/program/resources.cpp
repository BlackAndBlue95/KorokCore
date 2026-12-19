#include <cstdio>
#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t NameSize = 128;
    constexpr uint32_t RequestNameSize = 256;

    // the game's device offsets: the mount name, a FileObj's handle, position and flag, the device's status
    constexpr uintptr_t MountName = 0x60, Status = 0x5c;
    constexpr uintptr_t Handle = 0x18, Position = 0x20, FileFlag = 0x28;

    // the name builder's request: the name pointer, and the flags whose bit 1 adds .szs, bit 2 .zs and bit 3 .mc
    constexpr uintptr_t BuildName = 0x2d8, BuildFlags = 0x4;
    constexpr uint8_t Suffixes = 0x0e;

    constexpr size_t LayerCount = 26;

    struct Redirect {
        const char* from;
        const char* to;
    };

    // an open served file's handle is its entry
    struct Served {
        const char* name;
        const uint8_t* data;
        uint32_t size;
    };

    constinit Callbacks<kc_resource_fn> filters;
    constinit List<Redirect> redirects;
    constinit List<Served*> served;
    constinit uint32_t aliasCount;

    // LayerEntityCollection of Phive/Config/PhiveConfig.byml (Bootup pack), in index order; checked against that file
    constexpr const char* LayerNames[LayerCount] = {
        "Object", "SmallObject", "GroundObject", "Player", "Friendly", "Character", "HugeCharacter", "Water",
        "GroundHighRes", "GroundHighResSmooth", "GroundHighResRough", "GroundStaticTree", "HitOnlyGround",
        "CharacterSight", "CameraSight", "CameraBody", "NoHit", "CustomReceiver", "Fluid", "UltraHandBlocker",
        "Smoke", "Gas", "Tar", "LowTree", "IK", "RiddenRaumiGolem",
    };

    // the game's write modes are 1 to 3 (the raw mode table, 1.2.1 0x3829588); everything else opens for reading
    bool ReadMode(int mode) { return mode < 1 || mode > 3; }

    bool ContentDevice(void* dev) { return dev && std::strcmp(Field<const char*>(dev, MountName), "content") == 0; }

    Served* Find(const char* name) {
        const uint32_t n = served.Size();
        Served* const* all = served.Items();
        for (uint32_t i = 0; i < n; i++)
            if (std::strcmp(all[i]->name, name) == 0) return all[i];
        return nullptr;
    }

    const char* KeepName(const char* name) {
        const size_t n = std::strlen(name) + 1;
        char* at = static_cast<char*>(Keep(n, 1));
        if (at) std::memcpy(at, name, n);
        return at;
    }

    // not yet on the list: a name and its alias go on together
    Served* NewServed(const char* name) {
        Served* s = Make<Served>();
        if (s && !(s->name = KeepName(name))) s = nullptr;
        return s;
    }

    const char* RedirectTarget(const char* from) {
        const uint32_t n = redirects.Size();
        const Redirect* all = redirects.Items();
        for (uint32_t i = 0; i < n; i++)
            if (std::strcmp(all[i].from, from) == 0) return all[i].to;
        return nullptr;
    }

    bool Redirected(const char* name) {
        const uint32_t n = redirects.Size();
        const Redirect* all = redirects.Items();
        for (uint32_t i = 0; i < n; i++)
            if (std::strcmp(all[i].from, name) == 0 || std::strcmp(all[i].to, name) == 0) return true;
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

    Served* FromHandle(void* handle) {
        const uint32_t n = served.Size();
        Served* const* all = served.Items();
        for (uint32_t i = 0; i < n; i++)
            if (all[i] == handle) return all[i];
        return nullptr;
    }

    // loader threads request at once, so each call rewrites its own copy; the game copies it (main+0x7b7354)
    const char* const* Rewrite(const char* const* name, char (&buf)[RequestNameSize], const char*& rewritten) {
        if (!name || !*name) return name;
        const size_t n = std::strlen(*name);
        if (n >= RequestNameSize) return name;
        std::memcpy(buf, *name, n + 1);
        if (const char* to = RedirectTarget(buf)) {
            std::strncpy(buf, to, RequestNameSize - 1);
            buf[RequestNameSize - 1] = 0;
        }
        filters.Run(buf, RequestNameSize);
        rewritten = buf;
        return &rewritten;
    }

    uint32_t (*ResourceNext)(void*, void*, const char* const*, void*);
    uint32_t ResourceRequest(void* mgr, void* req, const char* const* name, void* info) {
        char buf[RequestNameSize];
        const char* rewritten;
        return ResourceNext(mgr, req, Rewrite(name, buf, rewritten), info);
    }

    // 1.4.3 builds the request inside the load call, keeping the old body for one caller only
    bool (*LoadNext)(void*, const char* const*, void*, uint32_t*);
    bool Load(void* handle, const char* const* name, void* info, uint32_t* status) {
        char buf[RequestNameSize];
        const char* rewritten;
        return LoadNext(handle, Rewrite(name, buf, rewritten), info, status);
    }

    int ArmResource() {
        static constinit int armed = -1;
        if (armed >= 0) return armed;
        armed = AddFunc(&core, game::ResourceRequest, CoreOrder, reinterpret_cast<void*>(ResourceRequest), reinterpret_cast<void**>(&ResourceNext));
        if (armed == KC_OK && game::build == game::Build::V143)
            armed = AddFunc(&core, game::ResourceLoad, CoreOrder, reinterpret_cast<void*>(Load), reinterpret_cast<void**>(&LoadNext));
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
            // served handles must only ever meet the hooked slots
            if (game::build == game::Build::V143) {
                armed = KC_OK;
                for (const auto& pair : game::ContentInlined)
                    if (armed == KC_OK) armed = ForceSlotCall(pair);
                if (armed != KC_OK) return armed;
            }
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
    if (kc::RedirectTarget(from)) return KC_ECONFLICT;
    const kc::Redirect e = {kc::KeepName(from), kc::KeepName(to)};
    return e.from && e.to ? kc::redirects.Add(e) : KC_EFULL;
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
    const int n = std::snprintf(alias, sizeof(alias), "KC/served/%u%s", kc::aliasCount++, ext ? ext : "");
    if (n < 0 || size_t(n) >= sizeof(alias)) return KC_EARGS;
    kc::Served* s = kc::NewServed(name);
    kc::Served* a = s ? kc::NewServed(alias) : nullptr;
    if (!a) return KC_EFULL;
    s->data = a->data = bytes;
    s->size = a->size = size;
    const int rr = kc_redirect_resource(p, name, alias);
    if (rr != KC_OK) return rr;
    return kc::served.Add(s) == KC_OK && kc::served.Add(a) == KC_OK ? KC_OK : KC_EFULL;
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
