#include <array>
#include <atomic>
#include <cstring>
#include <utility>

#include "core.hpp"
#include "hash.hpp"
#include "nn/os.hpp"
#include <lib/util/sys/modules.hpp>

namespace kc {
namespace {
    constexpr size_t MaxClasses = 64;
    constexpr size_t VtableSlots = 36;

    // the game's node header is 0x20 bytes; parameters follow it, then the ActorLinks, then the plugin's state
    constexpr uintptr_t Slots = 0x20, Links = Slots + KC_NODE_SLOTS * 8, LinkSize = 0x48;
    constexpr uintptr_t ResultSlot = 0x78, NameSlot = 0x88, CategorySlot = 0x90, BindSlot = 0xc0;
    constexpr uintptr_t DestroyBase = 0x10, DestroyDeleting = 0x18;
    constexpr uintptr_t EnterSlot = 0xc8, UpdateSlot = 0xd0, LeaveSlot = 0xd8, SetupSlot = 0xe8;
    constexpr uintptr_t ExecuteSlot = 0x110, ReselectSlot = 0x118;
    constexpr uint32_t QuietNaN = 0x7fc00000;

    // the node's state word: the result sits in the top two bits, where the game reads it (+0x78)
    constexpr uintptr_t NodeState = 0x18, NodeFlags = 0x1e;
    constexpr uint32_t ResultMask = 0xc0000000, Succeeded = 0x80000000, Failed = 0xc0000000;
    constexpr uint32_t ResultShift = 30;
    constexpr uintptr_t DefChildCount = 0x94;
    constexpr uintptr_t LinkId = 0x10, LinkFlag = 0x14;
    constexpr uintptr_t ListCount = 0x10, ListLinkOffset = 0x14;
    constexpr uintptr_t ThreadHeapIndex = 0x48, ThreadHeap = 0x88, RootHeap = 8;
    constexpr uintptr_t HeapAlloc = 0x30;

    // what each class puts on the game's registration list
    struct Entry {
        uint32_t key;
        void* (*factory)(void*);
        void* link[2];
    };
    static_assert(offsetof(Entry, factory) == 8 && offsetof(Entry, link) == 0x10);

    constexpr game::Ver Donors[] = {
        game::ActionVtable, game::QueryVtable, game::ExecuteVtable, game::SelectorVtable,
        game::HoldVtable, game::TriggerVtable, game::OperateVtable, game::PulseAndVtable, game::PulseOrVtable,
    };
    static_assert(sizeof(Donors) / sizeof(Donors[0]) == KC_NODE_PULSE_OR + 1);

    struct NodeClass {
        const char* name;
        const char* category;
        kc_node_kind kind;
        uint32_t size;
        kc_node_def def;
        void* user;
        Entry entry;
        void* donorBind;
        void* donorDestroy;
        void* donorDelete;
        bool chainBind;
        void* vtable[2 + VtableSlots];
    };

    // kept with the other registrations; the game's vtable pointer for a class points into it
    constinit NodeClass* classes[MaxClasses];
    constinit size_t classCount;

    uintptr_t& Slot(void* node, int i) { return Field<uintptr_t>(node, Slots + 8 * i); }
    void* Link(void* node, uint32_t i) { return static_cast<char*>(node) + Links + LinkSize * i; }
    // bool parameters hold a plain pointer, the rest tag the low two bits
    template <typename T> const T* Value(void* node, int i, bool tagged = true) {
        const uintptr_t v = Slot(node, i);
        return reinterpret_cast<const T*>(tagged ? v & ~uintptr_t(3) : v);
    }

    // the game's own factories pick their heap this way; outside a heap scope the thread has none, so the root's is used
    void* Alloc(void* heap, size_t size) {
        void* root = **At<void***>(game::HeapRoot);
        if (!root) return At<void* (*)(size_t, size_t)>(game::AllocNoHeap)(8, size);
        if (!heap) {
            const uint32_t slot = Field<uint32_t>(**At<void***>(game::ThreadHeapSlot), ThreadHeapIndex);
            void* t = At<void* (*)(uint32_t)>(game::ThreadData)(slot);
            heap = t ? Field<void*>(t, ThreadHeap) : nullptr;
            if (!heap) heap = Field<void*>(root, RootHeap);
            if (!heap) return nullptr;
        }
        void** vt = *static_cast<void***>(heap);
        return reinterpret_cast<void* (*)(void*, size_t, size_t)>(vt[HeapAlloc / 8])(heap, size, 8);
    }

    // the class a node was made from, by its vtable, or null for any other node
    const NodeClass* ClassOf(void* node) {
        void* const* vt = *static_cast<void* const**>(node);
        for (size_t i = 0; i < classCount; i++)
            if (vt == &classes[i]->vtable[2]) return classes[i];
        return nullptr;
    }

    // a node of one of our classes: its vtable is two entries into the class
    const NodeClass& Of(void* node) {
        const auto vt = reinterpret_cast<uintptr_t>(*static_cast<void* const**>(node));
        return *reinterpret_cast<const NodeClass*>(vt - 2 * sizeof(void*) - offsetof(NodeClass, vtable));
    }

    uintptr_t StateOffset(uint32_t links) { return Links + LinkSize * links; }

    // the game hands a factory only the heap, so each class has a factory of its own
    template <size_t I> void* Create(void* heap) {
        const NodeClass& c = *classes[I];
        const size_t size = StateOffset(c.def.links) + ((c.size + 7) & ~size_t(7));
        void* node = Alloc(heap, size);
        if (!node) return nullptr;
        memset(node, 0, size);
        Field<uint8_t>(node, NodeFlags) = 0xff;
        Field<void* const*>(node, 0) = &c.vtable[2];
        for (uint32_t i = 0; i < c.def.links; i++) {
            Field<void*>(Link(node, i), 0) = At<void*>(game::ActorLinkVtable);
            Field<int32_t>(Link(node, i), LinkId) = -1;
            Field<uint8_t>(Link(node, i), LinkFlag) = 1;
        }
        return node;
    }

    const char* Name(void* node) { return Of(node).name; }
    const char* Category(void* node) { return Of(node).category; }

    void Bind(void* node) {
        const NodeClass& c = Of(node);
        if (c.chainBind) reinterpret_cast<void (*)(void*)>(c.donorBind)(node);
        if (c.def.bind) c.def.bind(node, c.user);
    }

    // an action or query: the result is the return value
    void Execute(void* node, void*) {
        const NodeClass& c = Of(node);
        const bool ok = c.def.execute(node, c.user);
        if (c.kind != KC_NODE_ACTION) return;
        uint32_t& state = Field<uint32_t>(node, NodeState);
        state = ok ? Succeeded | (state & ~ResultMask) : state | Failed;
    }

    void Enter(void* node, void*) {
        const NodeClass& c = Of(node);
        Field<uint32_t>(node, NodeState) &= ~ResultMask;
        if (c.def.enter) c.def.enter(node, c.user);
    }

    void Update(void* node, void*) {
        const NodeClass& c = Of(node);
        const uint32_t r = uint32_t(c.def.update(node, c.user)) & 3;
        uint32_t& state = Field<uint32_t>(node, NodeState);
        state = (state & ~ResultMask) | r << ResultShift;
    }

    void Leave(void* node, void*) {
        const NodeClass& c = Of(node);
        if (c.def.leave) c.def.leave(node, c.user);
    }

    uint32_t ChildCount(void* node) {
        void** vt = *static_cast<void***>(node);
        void* def = reinterpret_cast<void* (*)(void*)>(vt[game::NodeDefinition / 8])(node);
        return def ? Field<uint8_t>(def, DefChildCount) : 0;
    }

    void Pick(void* node, void*) {
        const NodeClass& c = Of(node);
        const int child = c.def.select(node, c.user);
        if (child >= 0 && uint32_t(child) < ChildCount(node))
            At<void (*)(void*, uint32_t)>(game::NodeSwitch)(node, uint32_t(child));
    }

    bool Reselect(void* node, void*) {
        const NodeClass& c = Of(node);
        return c.def.reselect && c.def.reselect(node, c.user);
    }

    void LogicEnter(void* node, void*) {
        const NodeClass& c = Of(node);
        if (c.def.execute) c.def.execute(node, c.user);
    }

    void LogicUpdate(void* node, void*) {
        const NodeClass& c = Of(node);
        if (c.def.update) c.def.update(node, c.user);
    }

    // a node's links are released before the game's own destructor runs
    void ReleaseLinks(const NodeClass& c, void* node) {
        for (uint32_t i = 0; i < c.def.links; i++) At<void (*)(void*)>(game::LinkClear)(Link(node, i));
    }

    void Destroy(void* node) {
        const NodeClass& c = Of(node);
        ReleaseLinks(c, node);
        reinterpret_cast<void (*)(void*)>(c.donorDestroy)(node);
    }

    void DestroyDelete(void* node) {
        const NodeClass& c = Of(node);
        ReleaseLinks(c, node);
        reinterpret_cast<void (*)(void*)>(c.donorDelete)(node);
    }

    template <size_t... I> constexpr std::array<void* (*)(void*), sizeof...(I)> MakeFactories(std::index_sequence<I...>) {
        return {{&Create<I>...}};
    }
    constexpr auto factories = MakeFactories(std::make_index_sequence<MaxClasses>());

    void Build(size_t i) {
        NodeClass& c = *classes[i];
        const kc_node_kind kind = c.kind;
        memcpy(c.vtable, At<void* const*>(Donors[kind] - 0x10), sizeof(c.vtable));
        void** v = &c.vtable[2];
        c.donorBind = v[BindSlot / 8];
        c.donorDestroy = v[DestroyBase / 8];
        c.donorDelete = v[DestroyDeleting / 8];
        c.chainBind = kind != KC_NODE_ACTION && kind != KC_NODE_QUERY && kind != KC_NODE_SELECTOR;
        v[NameSlot / 8] = reinterpret_cast<void*>(Name);
        v[CategorySlot / 8] = reinterpret_cast<void*>(Category);
        v[BindSlot / 8] = reinterpret_cast<void*>(Bind);
        v[DestroyBase / 8] = reinterpret_cast<void*>(Destroy);
        v[DestroyDeleting / 8] = reinterpret_cast<void*>(DestroyDelete);
        switch (kind) {
        case KC_NODE_ACTION:
        case KC_NODE_QUERY:
            v[ExecuteSlot / 8] = reinterpret_cast<void*>(Execute);
            break;
        case KC_NODE_EXECUTE:
            v[EnterSlot / 8] = reinterpret_cast<void*>(Enter);
            v[UpdateSlot / 8] = reinterpret_cast<void*>(Update);
            v[LeaveSlot / 8] = reinterpret_cast<void*>(Leave);
            v[ResultSlot / 8] = At<void*>(game::NodeResult);
            v[SetupSlot / 8] = At<void*>(game::NodeSetup);
            break;
        case KC_NODE_SELECTOR:
            v[ExecuteSlot / 8] = reinterpret_cast<void*>(Pick);
            v[ReselectSlot / 8] = reinterpret_cast<void*>(Reselect);
            break;
        case KC_NODE_HOLD:
        case KC_NODE_TRIGGER:
        case KC_NODE_OPERATE:
            if (c.def.execute) v[ExecuteSlot / 8] = reinterpret_cast<void*>(LogicEnter);
            if (c.def.update) v[ReselectSlot / 8] = reinterpret_cast<void*>(LogicUpdate);
            break;
        case KC_NODE_PULSE_AND:
        case KC_NODE_PULSE_OR:
            break;
        }
        c.entry = {Hash(c.name) + Hash(c.category), factories[i], {}};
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

    constexpr size_t MaxWraps = 64, MaxWrapped = 32;
    constexpr uintptr_t MethodSlots[] = {EnterSlot, UpdateSlot, LeaveSlot, ExecuteSlot};
    static_assert(sizeof(MethodSlots) / sizeof(MethodSlots[0]) == KC_NODE_ON_EXECUTE + 1);

    struct Wrap {
        uint32_t cls;
        uintptr_t slot;
        int order;
        kc_node_method_fn fn;
        kc_node_method_fn* next;
    };

    // a class with wraps: the game's table makes its nodes through Wrapping<I> until the first node arms them
    enum : uint32_t { Waiting, Arming, Armed };
    struct Wrapped {
        uint32_t key;
        const char* category;
        const char* name;
        void* (*factory)(void*);
        std::atomic<uint32_t> state;
    };

    constinit Wrap wraps[MaxWraps];
    constinit size_t wrapCount;
    constinit Wrapped wrapped[MaxWrapped];
    constinit size_t wrappedCount;

    bool InText(uintptr_t a) {
        const exl::util::Range& text = exl::util::GetMainModuleInfo().m_Text;
        return a >= text.m_Start && a < text.GetEnd();
    }

    // the game's vtables sit in its data, which is writable; text and rodata are not
    bool Writable(const void* vt) {
        const auto& m = exl::util::GetMainModuleInfo();
        const auto a = reinterpret_cast<uintptr_t>(vt);
        return a < m.m_Text.m_Start || a >= m.m_Rodata.GetEnd();
    }

    // a class's vtable is shared by all its nodes, so the wraps go into it once, before the first node is used
    void Arm(Wrapped& w, uint32_t cls, void* node) {
        uint32_t expected = Waiting;
        if (!w.state.compare_exchange_strong(expected, Arming, std::memory_order_acquire)) {
            while (w.state.load(std::memory_order_acquire) != Armed) nn::os::YieldThread();
            return;
        }
        void** vt = *static_cast<void***>(node);
        const bool ours = ClassOf(node) != nullptr;
        for (uintptr_t slot : MethodSlots) {
            Wrap* chain[MaxWraps];
            size_t n = 0;
            for (size_t i = 0; i < wrapCount; i++)
                if (wraps[i].cls == cls && wraps[i].slot == slot) chain[n++] = &wraps[i];
            if (!n) continue;
            void* method = vt[slot / 8];
            if (!ours && (!Writable(vt) || !InText(reinterpret_cast<uintptr_t>(method)))) {
                kc_log("korokcore: node class %s has no method at %#lx to wrap", w.name, slot);
                continue;
            }
            for (size_t i = 1; i < n; i++)
                for (size_t j = i; j > 0 && chain[j - 1]->order > chain[j]->order; j--) std::swap(chain[j - 1], chain[j]);
            for (size_t i = 0; i < n; i++) *chain[i]->next = i + 1 < n ? chain[i + 1]->fn : reinterpret_cast<kc_node_method_fn>(method);
            __atomic_store_n(&vt[slot / 8], reinterpret_cast<void*>(chain[0]->fn), __ATOMIC_RELEASE);
        }
        w.state.store(Armed, std::memory_order_release);
    }

    template <size_t I> void* Wrapping(void* heap) {
        Wrapped& w = wrapped[I];
        void* node = w.factory(heap);
        if (node && w.state.load(std::memory_order_acquire) != Armed) Arm(w, I, node);
        return node;
    }

    template <size_t... I> constexpr std::array<void* (*)(void*), sizeof...(I)> MakeWrappers(std::index_sequence<I...>) {
        return {{&Wrapping<I>...}};
    }
    constexpr auto wrappers = MakeWrappers(std::make_index_sequence<MaxWrapped>());

    // the table index of a key, or the capacity when the game has no such class
    uint32_t Find(uint32_t key) {
        const uint32_t* keys = *At<uint32_t**>(game::NodeKeys);
        const uint32_t cap = *At<uint32_t*>(game::NodeCapacity);
        uint32_t i = 0;
        while (keys && i < cap && keys[i] != key) i++;
        return keys ? i : UINT32_MAX;
    }

    // after each table build: the wrapped classes' entries go through their wrappers
    void Redirect() {
        void** factories = *At<void***>(game::NodeFactories);
        const uint32_t cap = *At<uint32_t*>(game::NodeCapacity);
        for (size_t c = 0; factories && c < wrappedCount; c++) {
            Wrapped& w = wrapped[c];
            const uint32_t i = Find(w.key);
            if (i >= cap) {
                kc_log("korokcore: no node class %s/%s to wrap", w.category, w.name);
                continue;
            }
            void* wrapper = reinterpret_cast<void*>(wrappers[c]);
            if (factories[i] == wrapper) continue;
            w.factory = reinterpret_cast<void* (*)(void*)>(factories[i]);
            factories[i] = wrapper;
        }
    }

    // the classes go on the list just before the AI module builds its table from it, and only once: a link is pushed one time
    constinit bool pushed;
    uint64_t (*BuildTableNext)(void*, void*, void*, void*);
    uint64_t BuildTable(void* a, void* b, void* c, void* d) {
        void* list = At<void* (*)()>(game::NodeRegistry)();
        for (size_t i = 0; !pushed && i < classCount; i++) {
            Build(i);
            void* link = reinterpret_cast<char*>(&classes[i]->entry) + Field<int32_t>(list, ListLinkOffset);
            At<void (*)(void*, void*)>(game::NodeListPush)(list, link);
            Field<uint32_t>(list, ListCount)++;
        }
        pushed = true;
        const uint64_t r = BuildTableNext(a, b, c, d);
        kc_log("korokcore: %zu node classes in a table of %u", classCount, *At<uint32_t*>(game::NodeCapacity));
        for (size_t i = 0; i < classCount; i++) Check(*classes[i]);
        Redirect();
        return r;
    }

    constinit bool tableHooked;
    int HookTable() {
        if (tableHooked) return KC_OK;
        const int r = AddFunc(&core, game::BuildNodeTable, CoreOrder, reinterpret_cast<void*>(BuildTable), reinterpret_cast<void**>(&BuildTableNext));
        tableHooked = r == KC_OK;
        return r;
    }

    bool Valid(void* node, int slot) { return node && slot >= 0 && slot < KC_NODE_SLOTS; }

    bool Usable(kc_node_kind kind, const kc_node_def* def) {
        switch (kind) {
        case KC_NODE_ACTION:
        case KC_NODE_QUERY:
            return def->execute != nullptr;
        case KC_NODE_HOLD:
        case KC_NODE_TRIGGER:
        case KC_NODE_OPERATE:
            return true;
        case KC_NODE_EXECUTE:
            return def->update != nullptr;
        case KC_NODE_SELECTOR:
            return def->select != nullptr;
        case KC_NODE_PULSE_AND:
        case KC_NODE_PULSE_OR:
            return true;
        }
        return false;
    }

    int Register(kc_plugin* p, const char* category, const char* name, kc_node_kind kind, uint32_t state_size, const kc_node_def* def, void* user) {
        if (!p || !category || !name || !def || kind > KC_NODE_PULSE_OR || !Usable(kind, def)) return KC_EARGS;
        if (def->links > KC_NODE_SLOTS) return KC_EARGS;
        if (Closed()) return KC_ECLOSED;
        for (size_t i = 0; i < classCount; i++)
            if (!strcmp(classes[i]->name, name) && !strcmp(classes[i]->category, category)) return KC_ECONFLICT;
        if (classCount == MaxClasses) return KC_EFULL;
        if (const int r = HookTable(); r != KC_OK) return r;
        NodeClass* c = Make<NodeClass>();
        if (!c) return KC_EFULL;
        c->name = name;
        c->category = category;
        c->kind = kind;
        c->size = state_size;
        c->def = *def;
        c->user = user;
        classes[classCount++] = c;
        return KC_OK;
    }

    int AddWrap(kc_plugin* p, const char* category, const char* name, kc_node_method method, int order, kc_node_method_fn fn, kc_node_method_fn* next) {
        if (!p || !category || !name || !fn || !next || uint32_t(method) > KC_NODE_ON_EXECUTE) return KC_EARGS;
        if (Closed()) return KC_ECLOSED;
        const uint32_t key = Hash(name) + Hash(category);
        size_t c = 0;
        while (c < wrappedCount && wrapped[c].key != key) c++;
        if (wrapCount == MaxWraps || (c == wrappedCount && wrappedCount == MaxWrapped)) return KC_EFULL;
        if (const int r = HookTable(); r != KC_OK) return r;
        if (c == wrappedCount) {
            wrapped[c].key = key;
            wrapped[c].category = category;
            wrapped[c].name = name;
            wrappedCount++;
        }
        wraps[wrapCount++] = {uint32_t(c), MethodSlots[method], order, fn, next};
        return KC_OK;
    }
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

int kc_node_class(kc_plugin* p, const char* name, kc_node_kind kind, uint32_t state_size, const kc_node_ops* ops, void* user) {
    if (!ops || !ops->execute || kind > KC_NODE_QUERY) return KC_EARGS;
    const kc_node_def def = {ops->bind, ops->execute, nullptr, nullptr, nullptr, nullptr, nullptr, 0};
    return kc::Register(p, "AI", name, kind, state_size, &def, user);
}

int kc_node_class_def(kc_plugin* p, const char* category, const char* name, kc_node_kind kind, uint32_t state_size, const kc_node_def* def, void* user) {
    static constexpr kc_node_def none = {};
    if (!def && (kind == KC_NODE_PULSE_AND || kind == KC_NODE_PULSE_OR)) def = &none;
    return kc::Register(p, category, name, kind, state_size, def, user);
}

int kc_node_wrap(kc_plugin* p, const char* category, const char* name, kc_node_method method, int order, kc_node_method_fn fn, kc_node_method_fn* next) {
    return kc::AddWrap(p, category, name, method, order, fn, next);
}

bool kc_node_class_exists(const char* category, const char* name) {
    if (!category || !name) return false;
    return kc::Find(kc::Hash(name) + kc::Hash(category)) < *At<uint32_t*>(game::NodeCapacity);
}

void kc_node_input(void* node, int slot, kc_param_type type, const char* name) {
    if (!kc::Valid(node, slot) || !name || type > KC_PARAM_POINTER) return;
    if (type == KC_PARAM_POINTER) {
        At<void (*)(void*, const char**, uintptr_t*, uint32_t, uintptr_t, uint32_t)>(game::BindPointerIn)(node, &name, &kc::Slot(node, slot), 1, 0, 0);
        return;
    }
    At<void (*)(void*, const char**, uintptr_t*, uint32_t, uint32_t)>(game::BindIn[type])(node, &name, &kc::Slot(node, slot), 1, 0);
}

void kc_node_output(void* node, int slot, kc_param_type type, const char* name) {
    if (!kc::Valid(node, slot) || !name || type > KC_PARAM_POINTER) return;
    if (type == KC_PARAM_POINTER) {
        At<void (*)(void*, const char**, uintptr_t*, uint32_t, uintptr_t)>(game::BindPointerOut)(node, &name, &kc::Slot(node, slot), 1, 0);
        return;
    }
    At<void (*)(void*, const char**, uintptr_t*, uint32_t)>(game::BindOut[type])(node, &name, &kc::Slot(node, slot), 1);
}

void kc_node_immediate(void* node, int slot, kc_param_type type, const char* name) {
    if (!kc::Valid(node, slot) || !name || type > KC_PARAM_VEC3) return;
    At<void (*)(void*, const char**, uintptr_t*, uint32_t, uint32_t)>(game::BindImmediate[type])(node, &name, &kc::Slot(node, slot), 1, 0);
}

int kc_node_child(void* node, const char* name) {
    if (!node || !name) return -1;
    const uint32_t i = At<uint32_t (*)(void*, const char**, uint32_t)>(game::NodeChild)(node, &name, 1);
    return (i & 0xff) == 0xff ? -1 : int(i & 0xff);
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

void* kc_node_get_pointer(void* node, int slot) {
    void* const* v = kc::Valid(node, slot) ? kc::Value<void*>(node, slot) : nullptr;
    return v ? *v : nullptr;
}

void* kc_node_get_link(void* node, int slot) {
    void* const* v = kc::Valid(node, slot) ? kc::Value<void*>(node, slot) : nullptr;
    return v ? *v : nullptr;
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

void kc_node_set_pointer(void* node, int slot, void* value) {
    if (kc::Valid(node, slot)) At<void (*)(uintptr_t*, void*)>(game::PointerPublish)(&kc::Slot(node, slot), value);
}

void kc_node_set_actor(void* node, int slot, void* actor) {
    if (!kc::Valid(node, slot)) return;
    const kc::NodeClass* c = kc::ClassOf(node);
    if (!c || uint32_t(slot) >= c->def.links) return;
    void* link = kc::Link(node, slot);
    if (actor) At<void (*)(void*, void*, uint32_t)>(game::ActorLinkSet)(link, actor, 0);
    else At<void (*)(void*)>(game::LinkClear)(link);
    kc_node_set_pointer(node, slot, link);
}

// the node's AI context leads to its actor, as the game's own nodes read it
void* kc_node_actor(void* node) { return node ? At<void* (*)(void*)>(game::NodeActor)(node) : nullptr; }

void* kc_node_state(void* node) {
    const kc::NodeClass* c = node ? kc::ClassOf(node) : nullptr;
    return c ? static_cast<char*>(node) + kc::StateOffset(c->def.links) : nullptr;
}
