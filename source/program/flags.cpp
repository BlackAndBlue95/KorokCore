#include <cstring>

#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    void* Manager() { return *At<void**>(game::GameDataMgr); }

    template <typename... A> bool Call(uintptr_t fn, A... a) {
        void* m = Manager();
        return m && (At<uint32_t (*)(void*, A...)>(fn)(m, a...) & 1);
    }

    template <typename T> bool Get(uintptr_t fn, uint32_t hash, int index, T* out) {
        return out && Call(fn, out, hash, index);
    }

    constexpr size_t MaxWatches = 64;

    union Value {
        bool b;
        int32_t i;
        uint32_t u;
        float f;
        float v[3];
        char s[65];
    };

    struct Watch {
        kc_flag_type type;
        uint32_t hash;
        int index;
        kc_flag_fn fn;
        void* user;
        bool primed;
        Value last;
    };

    constinit Watch watches[MaxWatches];
    constinit size_t watchCount;

    bool Read(const Watch& w, Value& v) {
        switch (w.type) {
        case KC_FLAG_BOOL: return Get(game::GetBool, w.hash, w.index, &v.b);
        case KC_FLAG_INT: return Get(game::GetInt, w.hash, w.index, &v.i);
        case KC_FLAG_UINT: return Get(game::GetUInt, w.hash, w.index, &v.u);
        case KC_FLAG_FLOAT: return Get(game::GetFloat, w.hash, w.index, &v.f);
        case KC_FLAG_ENUM: return Get(game::GetEnum, w.hash, w.index, &v.u);
        case KC_FLAG_VEC3: return Get(game::GetVec3, w.hash, w.index, v.v);
        case KC_FLAG_STRING: {
            const char* s = nullptr;
            if (!Get(game::GetString32, w.hash, w.index, &s) && !Get(game::GetString64, w.hash, w.index, &s)) return false;
            strncpy(v.s, s ? s : "", sizeof(v.s) - 1);
            return true;
        }
        }
        return false;
    }

    // after the calc, so watchers run outside the game lock
    void (*CalcNext)(void*, void*);
    void Calc(void* module, void* arg) {
        CalcNext(module, arg);
        for (size_t i = 0; i < watchCount; i++) {
            Watch& w = watches[i];
            Value now = {};
            if (!Read(w, now)) continue;
            const bool changed = w.primed && memcmp(&now, &w.last, sizeof(now));
            w.last = now;
            w.primed = true;
            if (changed) w.fn(w.hash, w.index, w.user);
        }
    }
}
}

using kc::Call;
using kc::Get;
namespace game = kc::game;

uint32_t kc_flag_hash(const char* name) { return name ? kc::Hash(name) : 0; }

bool kc_flag_get_bool(uint32_t hash, int index, bool* out) { return Get(game::GetBool, hash, index, out); }
bool kc_flag_get_int(uint32_t hash, int index, int32_t* out) { return Get(game::GetInt, hash, index, out); }
bool kc_flag_get_uint(uint32_t hash, int index, uint32_t* out) { return Get(game::GetUInt, hash, index, out); }
bool kc_flag_get_float(uint32_t hash, int index, float* out) { return Get(game::GetFloat, hash, index, out); }
bool kc_flag_get_enum(uint32_t hash, int index, uint32_t* out) { return Get(game::GetEnum, hash, index, out); }
bool kc_flag_get_vec3(uint32_t hash, int index, float out[3]) { return Get(game::GetVec3, hash, index, out); }

bool kc_flag_get_string(uint32_t hash, int index, const char** out) {
    return Get(game::GetString32, hash, index, out) || Get(game::GetString64, hash, index, out);
}

bool kc_flag_set_bool(uint32_t hash, int index, bool value) { return Call(game::SetBool, value, hash, index); }
bool kc_flag_set_int(uint32_t hash, int index, int32_t value) { return Call(game::SetInt, value, hash, index); }
bool kc_flag_set_uint(uint32_t hash, int index, uint32_t value) { return Call(game::SetUInt, value, hash, index); }
bool kc_flag_set_float(uint32_t hash, int index, float value) { return Call(game::SetFloat, hash, index, value); }
bool kc_flag_set_enum(uint32_t hash, int index, uint32_t value) { return Call(game::SetEnum, value, hash, index); }
bool kc_flag_set_vec3(uint32_t hash, int index, const float value[3]) { return value && Call(game::SetVec3, value, hash, index); }
bool kc_flag_add_int(uint32_t hash, int index, int32_t delta) { return Call(game::AddInt, delta, hash, index); }
bool kc_flag_add_float(uint32_t hash, int index, float delta) { return Call(game::AddFloat, hash, index, delta); }

bool kc_flag_set_string(uint32_t hash, int index, const char* value) {
    if (!value) return false;
    const char* const* v = &value;
    return Call(game::SetString32, v, hash, index) || Call(game::SetString64, v, hash, index) || Call(game::SetString16, v, hash, index);
}

int kc_flag_watch(kc_plugin* p, kc_flag_type type, uint32_t hash, int index, kc_flag_fn fn, void* user) {
    if (!p || !fn || type > KC_FLAG_VEC3) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    if (kc::watchCount == kc::MaxWatches) return KC_EFULL;
    if (!kc::watchCount) {
        const int r = kc::AddFunc(&kc::core, game::GameDataCalc, kc::CoreOrder, reinterpret_cast<void*>(kc::Calc), reinterpret_cast<void**>(&kc::CalcNext));
        if (r != KC_OK) return r;
    }
    kc::watches[kc::watchCount++] = {type, hash, index, fn, user, false, {}};
    return KC_OK;
}
