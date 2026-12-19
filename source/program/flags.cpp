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

    // the manager's hash maps: (hash, value) pairs probed on from hash % capacity, a zero hash ending the probe
    const int32_t* MapFind(void* m, uintptr_t map, uintptr_t capacity, uint32_t hash) {
        const uint32_t* pairs = Field<const uint32_t*>(m, map);
        const uint32_t n = Field<uint32_t>(m, capacity);
        if (!pairs || !n) return nullptr;
        const uint32_t start = hash % n;
        uint32_t i = start;
        do {
            if (pairs[i * 2] == hash) return reinterpret_cast<const int32_t*>(&pairs[i * 2 + 1]);
            if (!pairs[i * 2]) return nullptr;
            i = i + 1 >= n ? 0 : i + 1;
        } while (i != start);
        return nullptr;
    }

    // 1.4.3's String16 lookup, as its setter makes it: an array flag whose length (entry vtable +0x20) takes the
    // index, else a plain flag
    constexpr uintptr_t String16Arrays = 0x500, String16ArrayCapacity = 0x50c;
    constexpr uintptr_t String16Entries = 0x4f8, String16EntryCount = 0x4f0;
    constexpr uintptr_t String16Plain = 0x4a0, String16PlainCapacity = 0x4ac;
    constexpr size_t String16EntrySize = 0x60;

    bool HasString16(void* m, uint32_t hash, int index) {
        if (!hash) return false;
        const int32_t* e = MapFind(m, String16Arrays, String16ArrayCapacity, hash);
        if (e && index >= 0) {
            const int32_t at = uint32_t(*e) < Field<uint32_t>(m, String16EntryCount) ? *e : 0;
            void* entry = Field<char*>(m, String16Entries) + at * String16EntrySize;
            if (Virtual<int32_t (*)(void*)>(entry, 0x20)(entry) > index) return true;
        }
        return MapFind(m, String16Plain, String16PlainCapacity, hash) != nullptr;
    }

    // 1.2.1's setters say whether the flag was there; 1.4.3's return nothing, so there the getter of the type is asked
    // first (get 0: String16, which has no getter)
    template <typename... A> bool Set(uintptr_t set, uintptr_t get, uint32_t hash, int index, A... a) {
        void* m = Manager();
        if (!m) return false;
        if (game::build != game::Build::V143) return At<uint32_t (*)(void*, A...)>(set)(m, a...) & 1;
        uint64_t probe[4] = {};
        if (get ? !(At<uint32_t (*)(void*, void*, uint32_t, int)>(get)(m, probe, hash, index) & 1) : !HasString16(m, hash, index))
            return false;
        At<void (*)(void*, A...)>(set)(m, a...);
        return true;
    }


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

    // the calc updates each one's last value in place
    constinit List<Watch*> watches;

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
        const uint32_t n = watches.Size();
        Watch* const* all = watches.Items();
        for (uint32_t i = 0; i < n; i++) {
            Watch& w = *all[i];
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
using kc::Set;
namespace game = kc::game;

uint32_t kc_flag_hash(const char* name) { return name ? kc::Hash(name) : 0; }

bool kc_flag_get_bool(uint32_t hash, int index, bool* out) { return Get(game::GetBool, hash, index, out); }
bool kc_flag_get_int(uint32_t hash, int index, int32_t* out) { return Get(game::GetInt, hash, index, out); }
bool kc_flag_get_uint(uint32_t hash, int index, uint32_t* out) { return Get(game::GetUInt, hash, index, out); }
bool kc_flag_get_float(uint32_t hash, int index, float* out) { return Get(game::GetFloat, hash, index, out); }
bool kc_flag_get_enum(uint32_t hash, int index, uint32_t* out) { return Get(game::GetEnum, hash, index, out); }
bool kc_flag_get_vec2(uint32_t hash, int index, float out[2]) { return Get(game::GetVec2, hash, index, out); }
bool kc_flag_get_vec3(uint32_t hash, int index, float out[3]) { return Get(game::GetVec3, hash, index, out); }

bool kc_flag_get_string(uint32_t hash, int index, const char** out) {
    return Get(game::GetString32, hash, index, out) || Get(game::GetString64, hash, index, out);
}

bool kc_flag_set_bool(uint32_t hash, int index, bool value) { return Set(game::SetBool, game::GetBool, hash, index, value, hash, index); }
bool kc_flag_set_int(uint32_t hash, int index, int32_t value) { return Set(game::SetInt, game::GetInt, hash, index, value, hash, index); }
bool kc_flag_set_uint(uint32_t hash, int index, uint32_t value) { return Set(game::SetUInt, game::GetUInt, hash, index, value, hash, index); }
bool kc_flag_set_float(uint32_t hash, int index, float value) { return Set(game::SetFloat, game::GetFloat, hash, index, hash, index, value); }
bool kc_flag_set_enum(uint32_t hash, int index, uint32_t value) { return Set(game::SetEnum, game::GetEnum, hash, index, value, hash, index); }
bool kc_flag_add_int(uint32_t hash, int index, int32_t delta) { return Set(game::AddInt, game::GetInt, hash, index, delta, hash, index); }
bool kc_flag_add_float(uint32_t hash, int index, float delta) { return Set(game::AddFloat, game::GetFloat, hash, index, hash, index, delta); }

bool kc_flag_set_vec2(uint32_t hash, int index, const float value[2]) {
    return value && Set(game::SetVec2, game::GetVec2, hash, index, value, hash, index);
}

bool kc_flag_set_vec3(uint32_t hash, int index, const float value[3]) {
    return value && Set(game::SetVec3, game::GetVec3, hash, index, value, hash, index);
}

bool kc_flag_set_string(uint32_t hash, int index, const char* value) {
    if (!value) return false;
    const char* const* v = &value;
    return Set(game::SetString32, game::GetString32, hash, index, v, hash, index) ||
           Set(game::SetString64, game::GetString64, hash, index, v, hash, index) || Set(game::SetString16, 0, hash, index, v, hash, index);
}

int kc_flag_watch(kc_plugin* p, kc_flag_type type, uint32_t hash, int index, kc_flag_fn fn, void* user) {
    if (!p || !fn || type > KC_FLAG_VEC3) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    if (!kc::watches.Size()) {
        const int r = kc::AddFunc(&kc::core, game::GameDataCalc, kc::CoreOrder, reinterpret_cast<void*>(kc::Calc), reinterpret_cast<void**>(&kc::CalcNext));
        if (r != KC_OK) return r;
    }
    kc::Watch* w = kc::Make<kc::Watch>();
    if (!w) return KC_EFULL;
    *w = {type, hash, index, fn, user, false, {}};
    return kc::watches.Add(w);
}

namespace kc {
namespace {
    // the game's struct reference: entry, element index, array flag
    struct StructRef {
        void* entry;
        int32_t index;
        uint8_t array;
        uint8_t pad[3];
    };

    bool StructLookup(uint32_t hash, StructRef* ref) {
        void* m = Manager();
        return m && (At<uint32_t (*)(void*, StructRef*, uint32_t)>(game::StructFind)(m, ref, hash) & 1);
    }

    template <typename T> bool StructGet(uintptr_t fn, uint32_t st, uint32_t member, T* out) {
        StructRef ref = {};
        return out && StructLookup(st, &ref) && (At<uint32_t (*)(void*, T*, StructRef*, uint32_t)>(fn)(Manager(), out, &ref, member) & 1);
    }

    template <typename T> bool StructSet(uintptr_t fn, uint32_t st, uint32_t member, T value) {
        StructRef ref = {};
        if (!StructLookup(st, &ref)) return false;
        At<void (*)(void*, T, StructRef*, uint32_t)>(fn)(Manager(), value, &ref, member);
        return true;
    }
}
}

bool kc_flag_struct_get_bool(uint32_t st, uint32_t member, bool* out) { return kc::StructGet(game::StructGetBool, st, member, out); }
bool kc_flag_struct_get_int(uint32_t st, uint32_t member, int32_t* out) { return kc::StructGet(game::StructGetInt, st, member, out); }
bool kc_flag_struct_get_float(uint32_t st, uint32_t member, float* out) { return kc::StructGet(game::StructGetFloat, st, member, out); }
bool kc_flag_struct_get_enum(uint32_t st, uint32_t member, uint32_t* out) { return kc::StructGet(game::StructGetEnum, st, member, out); }
bool kc_flag_struct_get_vec3(uint32_t st, uint32_t member, float out[3]) { return kc::StructGet(game::StructGetVec3, st, member, out); }
bool kc_flag_struct_set_bool(uint32_t st, uint32_t member, bool value) { return kc::StructSet(game::StructSetBool, st, member, value ? 1u : 0u); }
bool kc_flag_struct_set_int(uint32_t st, uint32_t member, int32_t value) { return kc::StructSet(game::StructSetInt, st, member, value); }
bool kc_flag_struct_set_enum(uint32_t st, uint32_t member, uint32_t value) { return kc::StructSet(game::StructSetEnum, st, member, value); }
bool kc_flag_struct_add_int(uint32_t st, uint32_t member, int32_t delta) { return kc::StructSet(game::StructAddInt, st, member, delta); }

bool kc_flag_struct_set_float(uint32_t st, uint32_t member, float value) {
    kc::StructRef ref = {};
    if (!kc::StructLookup(st, &ref)) return false;
    kc::At<void (*)(void*, kc::StructRef*, uint32_t, float)>(game::StructSetFloat)(kc::Manager(), &ref, member, value);
    return true;
}
