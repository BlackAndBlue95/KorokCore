#include <array>
#include <cstring>
#include <utility>

#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    constexpr size_t MaxClasses = 64;
    constexpr size_t VtableSlots = 35;

    // the game's node header is 0x20 bytes; parameters follow it, then the plugin's state
    constexpr uintptr_t Slots = 0x20, State = Slots + KC_NODE_SLOTS * 8;
    constexpr uintptr_t NameSlot = 0x88, CategorySlot = 0x90, BindSlot = 0xc0, ExecuteSlot = 0x110;

    // what each class puts on the game's registration list
    struct Entry {
        uint32_t key;
        void* (*factory)(void*);
        void* link[2];
    };
    static_assert(offsetof(Entry, factory) == 8 && offsetof(Entry, link) == 0x10);

    struct NodeClass {
        const char* name;
        kc_node_kind kind;
        uint32_t size;
        kc_node_ops ops;
        void* user;
        Entry entry;
        void* vtable[2 + VtableSlots];
    };

    constinit NodeClass classes[MaxClasses];
    constinit size_t classCount;

    uintptr_t& Slot(void* node, int i) { return Field<uintptr_t>(node, Slots + 8 * i); }
    // bool parameters hold a plain pointer, the rest tag the low two bits
    template <typename T> const T* Value(void* node, int i, bool tagged = true) {
        const uintptr_t v = Slot(node, i);
        return reinterpret_cast<const T*>(tagged ? v & ~uintptr_t(3) : v);
    }

    // the game's own factories pick their heap this way
    void* Alloc(void* heap, size_t size) {
        void* root = **At<void***>(game::HeapRoot);
        if (!root) return At<void* (*)(size_t, size_t)>(game::AllocNoHeap)(8, size);
        if (!heap) {
            const uint32_t slot = Field<uint32_t>(**At<void***>(game::ThreadHeapSlot), 0x48);
            void* t = At<void* (*)(uint32_t)>(game::ThreadData)(slot);
            heap = t ? Field<void*>(t, 0x88) : Field<void*>(root, 8);
        }
        void** vt = *static_cast<void***>(heap);
        return reinterpret_cast<void* (*)(void*, size_t, size_t)>(vt[0x30 / 8])(heap, size, 8);
    }

    template <size_t I> void* Create(void* heap) {
        const NodeClass& c = classes[I];
        const size_t size = State + ((c.size + 7) & ~size_t(7));
        void* node = Alloc(heap, size);
        if (!node) return nullptr;
        memset(node, 0, size);
        Field<uint8_t>(node, 0x1e) = 0xff;
        Field<void* const*>(node, 0) = &c.vtable[2];
        return node;
    }

    template <size_t I> const char* Name(void*) { return classes[I].name; }
    const char* Category(void*) { return "AI"; }

    template <size_t I> void Bind(void* node) {
        const NodeClass& c = classes[I];
        if (c.ops.bind) c.ops.bind(node, c.user);
    }

    template <size_t I> void Execute(void* node, void*) {
        const NodeClass& c = classes[I];
        const bool ok = c.ops.execute(node, c.user);
        if (c.kind != KC_NODE_ACTION) return;
        uint32_t& state = Field<uint32_t>(node, 0x18);
        state = ok ? 0x80000000 | (state & 0x3fffffff) : state | 0xc0000000;
    }

    struct Fns {
        void* (*create)(void*);
        const char* (*name)(void*);
        void (*bind)(void*);
        void (*execute)(void*, void*);
    };

    template <size_t... I> constexpr std::array<Fns, sizeof...(I)> MakeFns(std::index_sequence<I...>) {
        return {{{&Create<I>, &Name<I>, &Bind<I>, &Execute<I>}...}};
    }
    constexpr auto fns = MakeFns(std::make_index_sequence<MaxClasses>());

    void Build(size_t i) {
        NodeClass& c = classes[i];
        const uintptr_t donor = c.kind == KC_NODE_ACTION ? game::ActionVtable : game::QueryVtable;
        memcpy(c.vtable, At<void* const*>(donor - 0x10), sizeof(c.vtable));
        void** v = &c.vtable[2];
        v[NameSlot / 8] = reinterpret_cast<void*>(fns[i].name);
        v[CategorySlot / 8] = reinterpret_cast<void*>(Category);
        v[BindSlot / 8] = reinterpret_cast<void*>(fns[i].bind);
        v[ExecuteSlot / 8] = reinterpret_cast<void*>(fns[i].execute);
        c.entry = {Hash(c.name) + Hash("AI"), fns[i].create, {}};
    }

    // a class whose key the game already uses loses to it; say so rather than fail quietly
    void Check(const NodeClass& c) {
        const uint32_t* keys = *At<uint32_t**>(game::NodeKeys);
        void* const* factories = *At<void* const**>(game::NodeFactories);
        const uint32_t cap = *At<uint32_t*>(game::NodeCapacity);
        for (uint32_t i = 0; keys && i < cap; i++)
            if (keys[i] == c.entry.key && factories[i] != reinterpret_cast<void*>(c.entry.factory))
                kc_log("korokcore: node class %s clashes with one of the game's; the game's wins", c.name);
    }

    // the classes go on the list just before the AI module builds its table from it, and only once: a link is pushed one time
    constinit bool pushed;
    uint64_t (*BuildTableNext)(void*, void*, void*, void*);
    uint64_t BuildTable(void* a, void* b, void* c, void* d) {
        void* list = At<void* (*)()>(game::NodeRegistry)();
        for (size_t i = 0; !pushed && i < classCount; i++) {
            Build(i);
            void* link = reinterpret_cast<char*>(&classes[i].entry) + Field<int32_t>(list, 0x14);
            At<void (*)(void*, void*)>(game::NodeListPush)(list, link);
            Field<uint32_t>(list, 0x10)++;
        }
        pushed = true;
        const uint64_t r = BuildTableNext(a, b, c, d);
        for (size_t i = 0; i < classCount; i++) Check(classes[i]);
        return r;
    }

    bool Valid(void* node, int slot) { return node && slot >= 0 && slot < KC_NODE_SLOTS; }
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

int kc_node_class(kc_plugin* p, const char* name, kc_node_kind kind, uint32_t state_size, const kc_node_ops* ops, void* user) {
    if (!p || !name || !ops || !ops->execute || kind > KC_NODE_QUERY) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    for (size_t i = 0; i < kc::classCount; i++)
        if (!strcmp(kc::classes[i].name, name)) return KC_ECONFLICT;
    if (kc::classCount == kc::MaxClasses) return KC_EFULL;
    if (!kc::classCount) {
        const int r = kc::AddFunc(&kc::core, game::BuildNodeTable, kc::CoreOrder, reinterpret_cast<void*>(kc::BuildTable), reinterpret_cast<void**>(&kc::BuildTableNext));
        if (r != KC_OK) return r;
    }
    kc::NodeClass& c = kc::classes[kc::classCount++];
    c.name = name;
    c.kind = kind;
    c.size = state_size;
    c.ops = *ops;
    c.user = user;
    return KC_OK;
}

void kc_node_input(void* node, int slot, kc_param_type type, const char* name) {
    if (!kc::Valid(node, slot) || !name || type > KC_PARAM_VEC3) return;
    At<void (*)(void*, const char**, uintptr_t*, uint32_t, uint32_t)>(game::BindIn[type])(node, &name, &kc::Slot(node, slot), 1, 0);
}

void kc_node_output(void* node, int slot, kc_param_type type, const char* name) {
    if (!kc::Valid(node, slot) || !name || type > KC_PARAM_VEC3) return;
    At<void (*)(void*, const char**, uintptr_t*, uint32_t)>(game::BindOut[type])(node, &name, &kc::Slot(node, slot), 1);
}

bool kc_node_get_bool(void* node, int slot) {
    const bool* v = kc::Valid(node, slot) ? kc::Value<bool>(node, slot, false) : nullptr;
    return v && *v;
}

int32_t kc_node_get_int(void* node, int slot) {
    const int32_t* v = kc::Valid(node, slot) ? kc::Value<int32_t>(node, slot) : nullptr;
    return v ? *v : 0;
}

float kc_node_get_float(void* node, int slot) {
    const float* v = kc::Valid(node, slot) ? kc::Value<float>(node, slot) : nullptr;
    return v ? *v : 0;
}

const char* kc_node_get_string(void* node, int slot) {
    const char* const* v = kc::Valid(node, slot) ? kc::Value<const char*>(node, slot) : nullptr;
    return v && *v ? *v : "";
}

bool kc_node_get_vec3(void* node, int slot, float out[3]) {
    const float* v = kc::Valid(node, slot) && out ? kc::Value<float>(node, slot) : nullptr;
    if (!v) return false;
    memcpy(out, v, 3 * sizeof(float));
    return true;
}

void kc_node_set_bool(void* node, int slot, bool value) {
    if (kc::Valid(node, slot)) At<void (*)(uintptr_t*, bool)>(game::OutBool)(&kc::Slot(node, slot), value);
}

void kc_node_set_int(void* node, int slot, int32_t value) {
    if (kc::Valid(node, slot)) At<void (*)(uintptr_t*, int32_t)>(game::OutInt)(&kc::Slot(node, slot), value);
}

void kc_node_set_float(void* node, int slot, float value) {
    if (kc::Valid(node, slot)) At<void (*)(uintptr_t*, float)>(game::OutFloat)(&kc::Slot(node, slot), value);
}

void kc_node_set_string(void* node, int slot, const char* value) {
    if (kc::Valid(node, slot)) At<void (*)(uintptr_t*, const char*)>(game::OutString)(&kc::Slot(node, slot), value ? value : "");
}

void kc_node_set_vec3(void* node, int slot, const float value[3]) {
    if (kc::Valid(node, slot) && value) At<void (*)(uintptr_t*, const float*)>(game::OutVec3)(&kc::Slot(node, slot), value);
}

// the node's AI context leads to its actor, as the game's own nodes read it
void* kc_node_actor(void* node) { return node ? At<void* (*)(void*)>(game::NodeActor)(node) : nullptr; }

void* kc_node_state(void* node) { return node ? static_cast<char*>(node) + kc::State : nullptr; }
