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
