#include <cstring>

#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    // a struct board (an actor's, or an owner's shared one) keeps one section per value type, 0x78 bytes each
    enum Section : uintptr_t { SecString, SecInt, SecFloat, SecBool, SecVec3, SecPointer };
    constexpr uintptr_t SectionBase = 0x28, SectionSize = 0x78;
    constexpr uintptr_t Count = 0x8, Values = 0x10, Table = 0x38, Capacity = 0x44;
    constexpr uintptr_t DisabledCount = 0x48, Disabled = 0x50, ChangedCount = 0x58, Changed = 0x60;
    constexpr uintptr_t ActorBoard = 0x228, OwnerBoard = 0x200, InstanceBoard = 0x20, OwnerOfInstance = 0x8;
    constexpr uintptr_t ActorHolder = 0x10;
    // the creator board is the +0x30 of the object owner vtable +0x40 returns
    constexpr uintptr_t OwnerGetCreator = 0x40, CreatorBoard = 0x30, ActorOfOwner = 0x1f8;
    // the AS graph values sit at +0x40 of the AS object
    constexpr uintptr_t AsComponent = 0x40, AsLink = 0x18, AsObject = 0x18, AsValues = 0x40;

    // the AI instance board is an object with a vtable; these slots take a name pointer (&name) or a key (Hash(name))
    constexpr uintptr_t GetBoolPointer = 0xe8;
    constexpr uintptr_t GetIntName = 0x168;
    constexpr uintptr_t GetFloatName = 0x170;
    constexpr uintptr_t GetStringName = 0x160;
    constexpr uintptr_t GetVec3Name = 0x180;
    constexpr uintptr_t SetPointerName = 0x58, GetPointerName = 0x188;

    // the set path of an AI or AS value board, as the set nodes run it: the name's index (the getter, which returns
    // a negative index for a missing name), then the setter with that index
    constexpr uintptr_t BoolIndex = 0x298, BoolSetIndex = 0x78;
    constexpr uintptr_t IntIndex = 0x288, IntSetIndex = 0x68;
    constexpr uintptr_t FloatIndex = 0x290, FloatSetIndex = 0x70;
    constexpr uintptr_t StringIndex = 0x280, StringSetIndex = 0x60;
    constexpr uintptr_t Vec3Index = 0x2a0, Vec3SetIndex = 0x80;

    template <typename F> F Slot(void* obj, uintptr_t offset) {
        return reinterpret_cast<F>((*static_cast<void***>(obj))[offset / 8]);
    }

    // the board of an actor: actor+0x228 -> [0] -> +0x10; NULL when the actor has none
    void* ActorBoardOf(void* actor) {
        void* table = actor ? Field<void*>(actor, ActorBoard) : nullptr;
        void* holder = table ? *static_cast<void**>(table) : nullptr;
        return holder ? Field<void*>(holder, ActorHolder) : nullptr;
    }

    void* InstanceOf(void* node) { return node ? Field<void*>(node, OwnerOfInstance) : nullptr; }

    void* InstanceBoardOf(void* node) {
        void* instance = InstanceOf(node);
        return instance ? Field<void*>(instance, InstanceBoard) : nullptr;
    }

    void* SharedBoardOf(void* node) {
        void* instance = InstanceOf(node);
        void* owner = instance ? Field<void*>(instance, OwnerOfInstance) : nullptr;
        return owner ? Field<void*>(owner, OwnerBoard) : nullptr;
    }

    void* OwnerOf(void* node) {
        void* instance = InstanceOf(node);
        return instance ? Field<void*>(instance, OwnerOfInstance) : nullptr;
    }

    // type 2: the owner's vtable +0x40 returns an object, and its +0x30 is a struct board
    void* CreatorBoardOf(void* node) {
        void* owner = OwnerOf(node);
        void* result = owner ? Slot<void* (*)(void*)>(owner, OwnerGetCreator)(owner) : nullptr;
        return result ? Field<void*>(result, CreatorBoard) : nullptr;
    }

    // type 3: actor+0x228 -> +0x40 -> +0x18 -> +0x18 is the AS object; its +0x40 is the values object (vtable board)
    void* AsValuesOf(void* node) {
        void* owner = OwnerOf(node);
        void* actor = owner ? Field<void*>(owner, ActorOfOwner) : nullptr;
        void* table = actor ? Field<void*>(actor, ActorBoard) : nullptr;
        void* component = table ? Field<void*>(table, AsComponent) : nullptr;
        void* link = component ? Field<void*>(component, AsLink) : nullptr;
        void* as = link ? Field<void*>(link, AsObject) : nullptr;
        return as ? Field<void*>(as, AsValues) : nullptr;
    }

    // the index of a key in a section, or -1 when it is missing or disabled
    int32_t Find(void* board, Section s, uint32_t key) {
        const uintptr_t b = SectionBase + SectionSize * s;
        const uint32_t cap = Field<uint32_t>(board, b + Capacity);
        const uint32_t* table = Field<const uint32_t*>(board, b + Table);
        if (!table || !cap || !key) return -1;
        uint32_t slot = key % cap;
        int32_t index = -1;
        for (uint32_t n = 0; n < cap; n++) {
            const uint32_t k = table[2 * slot];
            if (k == key) {
                index = int32_t(table[2 * slot + 1]);
                break;
            }
            if (!k) break;
            slot = slot + 1 == cap ? 0 : slot + 1;
        }
        if (index < 0 || uint32_t(index) >= Field<uint32_t>(board, b + Count)) return -1;
        if (uint32_t(index) < Field<uint32_t>(board, b + DisabledCount) && Field<uint8_t*>(board, b + Disabled)[index] & 1) return -1;
        return index;
    }

    template <typename T> bool Get(void* board, Section s, const char* name, T* out) {
        if (!board || !name || !out) return false;
        const int32_t i = Find(board, s, Hash(name));
        if (i < 0) return false;
        memcpy(out, static_cast<char*>(Field<void*>(board, SectionBase + SectionSize * s + Values)) + sizeof(T) * i, sizeof(T));
        return true;
    }

    // a game write: the value is stored and the section's changed count for the entry goes up by one
    template <typename T> bool Set(void* board, Section s, const char* name, const T& value) {
        if (!board || !name) return false;
        const int32_t i = Find(board, s, Hash(name));
        const uintptr_t b = SectionBase + SectionSize * s;
        if (i < 0 || uint32_t(i) >= Field<uint32_t>(board, b + ChangedCount)) return false;
        memcpy(static_cast<char*>(Field<void*>(board, b + Values)) + sizeof(T) * i, &value, sizeof(T));
        Field<uint8_t*>(board, b + Changed)[i] += 1;
        return true;
    }

    struct Vec3 {
        float v[3];
    };

    // the index of a name on an AI or AS value board, or -1 when it is missing
    int32_t VtIndex(void* board, uintptr_t getter, const char* name) {
        return Slot<int32_t (*)(void*, const char**)>(board, getter)(board, &name);
    }

    template <typename Setter, typename V> bool VtSet(void* board, uintptr_t getter, uintptr_t setter, const char* name, V value) {
        if (!board || !name) return false;
        const int32_t index = VtIndex(board, getter, name);
        if (index < 0) return false;
        Slot<Setter>(board, setter)(board, index, value);
        return true;
    }

    constexpr uintptr_t BoardQueue = 0x990, BoardGate = 0x980;
    constexpr uint8_t BoardWritable = 4;
    using LookupFn = int32_t (*)(void*, const char**, uint32_t, uint32_t);
    using PushFn = void (*)(void*, int32_t, const void*);

    // a creator board's queue takes a set when the board is writable and the name is on it. Returns the board or NULL;
    // *index is the name's index, which the queue needs.
    void* QueueBoardFor(void* node, const char* name, uintptr_t lookup, int32_t* index) {
        void* board = CreatorBoardOf(node);
        if (!board) return nullptr;
        *index = At<LookupFn>(lookup)(board, &name, 0, 0);
        if (*index < 0 || !(Field<uint8_t>(board, BoardGate) & BoardWritable)) return nullptr;
        return board;
    }

    // a set on the creator board: the game queues it, so it is read after the queue is applied
    template <typename T> bool QueueSet(void* node, const char* name, uintptr_t lookup, uintptr_t push, const T& value) {
        int32_t index = -1;
        void* board = QueueBoardFor(node, name, lookup, &index);
        if (!board) return false;
        At<PushFn>(push)(Field<void*>(board, BoardQueue), index, &value);
        return true;
    }
}
}

using kc::Field;
namespace game = kc::game;

void* kc_blackboard(void* actor) { return kc::ActorBoardOf(actor); }

void* kc_node_blackboard(void* node) { return kc::InstanceBoardOf(node); }

void* kc_node_shared_blackboard(void* node) { return kc::SharedBoardOf(node); }

void* kc_node_typed_blackboard(void* node, int type) {
    switch (type) {
        case KC_BB_INSTANCE: return kc::InstanceBoardOf(node);
        case KC_BB_SHARED: return kc::SharedBoardOf(node);
        case KC_BB_CREATOR: return kc::CreatorBoardOf(node);
        case KC_BB_AS: return kc::AsValuesOf(node);
        default: return nullptr;
    }
}

bool kc_node_bb_get_bool_typed(void* node, int type, const char* name, bool* out) {
    void* board = kc_node_typed_blackboard(node, type);
    if (!board || !name || !out) return false;
    if (type == KC_BB_SHARED || type == KC_BB_CREATOR) return kc_bb_get_bool(board, name, out);
    const bool* v = kc::Slot<const bool* (*)(void*, const char**)>(board, kc::GetBoolPointer)(board, &name);
    *out = v && *v;
    return true;
}

bool kc_bb_get_bool(void* board, const char* name, bool* out) {
    uint8_t v;
    if (!kc::Get(board, kc::SecBool, name, &v)) return false;
    *out = v != 0;
    return true;
}

bool kc_bb_get_int(void* board, const char* name, int32_t* out) { return kc::Get(board, kc::SecInt, name, out); }

bool kc_bb_get_float(void* board, const char* name, float* out) { return kc::Get(board, kc::SecFloat, name, out); }

bool kc_bb_get_string(void* board, const char* name, const char** out) { return kc::Get(board, kc::SecString, name, out); }

bool kc_bb_get_vec3(void* board, const char* name, float out[3]) {
    kc::Vec3 v;
    if (!out || !kc::Get(board, kc::SecVec3, name, &v)) return false;
    memcpy(out, v.v, sizeof(v.v));
    return true;
}

bool kc_bb_get_pointer(void* board, const char* name, void** out) { return kc::Get(board, kc::SecPointer, name, out); }

bool kc_bb_set_bool(void* board, const char* name, bool value) {
    const uint8_t v = value;
    return kc::Set(board, kc::SecBool, name, v);
}

bool kc_bb_set_int(void* board, const char* name, int32_t value) { return kc::Set(board, kc::SecInt, name, value); }

bool kc_bb_set_float(void* board, const char* name, float value) { return kc::Set(board, kc::SecFloat, name, value); }

bool kc_bb_set_string(void* board, const char* name, const char* value) {
    return value && kc::Set(board, kc::SecString, name, value);
}

bool kc_bb_set_vec3(void* board, const char* name, const float value[3]) {
    if (!value) return false;
    kc::Vec3 v;
    memcpy(v.v, value, sizeof(v.v));
    return kc::Set(board, kc::SecVec3, name, v);
}

bool kc_bb_set_pointer(void* board, const char* name, void* value) { return kc::Set(board, kc::SecPointer, name, value); }

bool kc_node_bb_get_bool(void* node, const char* name, bool* out) {
    void* board = kc::InstanceBoardOf(node);
    if (!board || !name || !out) return false;
    const bool* v = kc::Slot<const bool* (*)(void*, const char**)>(board, kc::GetBoolPointer)(board, &name);
    *out = v && *v;
    return true;
}

bool kc_node_bb_set_bool_typed(void* node, int type, const char* name, bool value) {
    switch (type) {
        case KC_BB_INSTANCE:
        case KC_BB_AS: return kc::VtSet<void (*)(void*, int32_t, bool)>(kc_node_typed_blackboard(node, type), kc::BoolIndex, kc::BoolSetIndex, name, value);
        case KC_BB_SHARED: return kc_bb_set_bool(kc_node_typed_blackboard(node, type), name, value);
        case KC_BB_CREATOR: return kc::QueueSet(node, name, game::BbBoolIndex, game::BbBoolPush, uint8_t(value));
        default: return false;
    }
}

bool kc_node_bb_set_int_typed(void* node, int type, const char* name, int32_t value) {
    switch (type) {
        case KC_BB_INSTANCE:
        case KC_BB_AS: return kc::VtSet<void (*)(void*, int32_t, int32_t)>(kc_node_typed_blackboard(node, type), kc::IntIndex, kc::IntSetIndex, name, value);
        case KC_BB_SHARED: return kc_bb_set_int(kc_node_typed_blackboard(node, type), name, value);
        case KC_BB_CREATOR: return kc::QueueSet(node, name, game::BbS32Index, game::BbS32Push, value);
        default: return false;
    }
}

bool kc_node_bb_set_float_typed(void* node, int type, const char* name, float value) {
    switch (type) {
        case KC_BB_INSTANCE:
        case KC_BB_AS: return kc::VtSet<void (*)(void*, int32_t, float)>(kc_node_typed_blackboard(node, type), kc::FloatIndex, kc::FloatSetIndex, name, value);
        case KC_BB_SHARED: return kc_bb_set_float(kc_node_typed_blackboard(node, type), name, value);
        case KC_BB_CREATOR: return kc::QueueSet(node, name, game::BbF32Index, game::BbF32Push, value);
        default: return false;
    }
}

bool kc_node_bb_set_string_typed(void* node, int type, const char* name, const char* value) {
    if (!value) return false;
    switch (type) {
        case KC_BB_INSTANCE:
        case KC_BB_AS: return kc::VtSet<void (*)(void*, int32_t, const char*)>(kc_node_typed_blackboard(node, type), kc::StringIndex, kc::StringSetIndex, name, value);
        case KC_BB_SHARED: return kc_bb_set_string(kc_node_typed_blackboard(node, type), name, value);
        case KC_BB_CREATOR: return kc::QueueSet(node, name, game::BbStringIndex, game::BbStringPush, value);
        default: return false;
    }
}

bool kc_node_bb_set_vec3_typed(void* node, int type, const char* name, const float value[3]) {
    if (!value) return false;
    kc::Vec3 v;
    memcpy(v.v, value, sizeof(v.v));
    switch (type) {
        case KC_BB_INSTANCE:
        case KC_BB_AS: return kc::VtSet<void (*)(void*, int32_t, const float*)>(kc_node_typed_blackboard(node, type), kc::Vec3Index, kc::Vec3SetIndex, name, value);
        case KC_BB_SHARED: return kc_bb_set_vec3(kc_node_typed_blackboard(node, type), name, value);
        case KC_BB_CREATOR: return kc::QueueSet(node, name, game::BbVec3Index, game::BbVec3Push, v);
        default: return false;
    }
}

void kc_node_bb_set_bool(void* node, const char* name, bool value) { kc_node_bb_set_bool_typed(node, KC_BB_INSTANCE, name, value); }

bool kc_node_bb_get_int(void* node, const char* name, int32_t* out) {
    void* board = kc::InstanceBoardOf(node);
    if (!board || !name || !out) return false;
    *out = kc::Slot<int32_t (*)(void*, const char**)>(board, kc::GetIntName)(board, &name);
    return true;
}

void kc_node_bb_set_int(void* node, const char* name, int32_t value) { kc_node_bb_set_int_typed(node, KC_BB_INSTANCE, name, value); }

bool kc_node_bb_get_float(void* node, const char* name, float* out) {
    void* board = kc::InstanceBoardOf(node);
    if (!board || !name || !out) return false;
    *out = kc::Slot<float (*)(void*, const char**)>(board, kc::GetFloatName)(board, &name);
    return true;
}

void kc_node_bb_set_float(void* node, const char* name, float value) { kc_node_bb_set_float_typed(node, KC_BB_INSTANCE, name, value); }

bool kc_node_bb_get_string(void* node, const char* name, const char** out) {
    void* board = kc::InstanceBoardOf(node);
    if (!board || !name || !out) return false;
    *out = kc::Slot<const char* (*)(void*, const char**)>(board, kc::GetStringName)(board, &name);
    return true;
}

void kc_node_bb_set_string(void* node, const char* name, const char* value) { kc_node_bb_set_string_typed(node, KC_BB_INSTANCE, name, value); }

bool kc_node_bb_get_vec3(void* node, const char* name, float out[3]) {
    void* board = kc::InstanceBoardOf(node);
    if (!board || !name || !out) return false;
    const float* v = kc::Slot<const float* (*)(void*, const char**)>(board, kc::GetVec3Name)(board, &name);
    if (!v) return false;
    memcpy(out, v, 3 * sizeof(float));
    return true;
}

void kc_node_bb_set_vec3(void* node, const char* name, const float value[3]) { kc_node_bb_set_vec3_typed(node, KC_BB_INSTANCE, name, value); }

bool kc_node_bb_get_pointer(void* node, const char* name, void** out) {
    void* board = kc::InstanceBoardOf(node);
    if (!board || !name || !out) return false;
    *out = kc::Slot<void* (*)(void*, const char**)>(board, kc::GetPointerName)(board, &name);
    return true;
}

void kc_node_bb_set_pointer(void* node, const char* name, void* value) {
    void* board = kc::InstanceBoardOf(node);
    if (board && name) kc::Slot<void (*)(void*, const char**, void*)>(board, kc::SetPointerName)(board, &name, value);
}
