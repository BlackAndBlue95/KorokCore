#include "core.hpp"

namespace kc {
namespace {
    struct List {
        uint32_t count;
        void** items;
    };

    // SceneModuleSub
    struct GameModule {
        void* const* vtable;
        const char* name;
        void* frame;
        uint32_t skip;
    };
    static_assert(sizeof(GameModule) == 0x20);

    struct JobDesc {
        uint8_t key;
        uint8_t keyed;
        uint8_t unk_2[6];
        void* job;
        uint32_t unk_10;
        uint16_t priority;
        uint16_t unk_16;
        int32_t unk_18;
        uint8_t unk_1c;
        uint8_t core;
        uint8_t unk_1e[2];
    };
    static_assert(sizeof(JobDesc) == 0x20);

    constexpr size_t VtableSlots = 34;

    constinit void* vtable[VtableSlots];
    constinit GameModule self;
    constinit List* list;

    const char* Name(const GameModule*) { return "KorokCore"; }
    void Delete(GameModule*) {}
    void Init(GameModule*, void*) { RunInit(); }
    void Ready(GameModule*, uint32_t index, void*) { RunModuleReady(index); }
    void Calc(GameModule*, void*) { RunFrame(); }

    void (*BuildListNext)(void*, void*, List*);
    void (*BuildGraphNext)(void*, void*, List*, void*);

    // the game allocates its 77 slots only when the list is empty, so a list of 78 made here keeps the last slot for KorokCore
    void BuildList(void* config, void* heap, List* l) {
        Close();
        if (!l->items) {
            auto alloc = At<void** (*)(void*, uint64_t, uint64_t, uint32_t)>(game::HeapAlloc);
            if (void** items = alloc(heap, (game::ModuleCount + 1) * sizeof(void*), alignof(void*), 0)) {
                l->items = items;
                l->count = game::ModuleCount + 1;
            }
        }
        BuildListNext(config, heap, l);
        if (l->count != game::ModuleCount + 1) {
            kc_log("korokcore: the game built a list of %u modules; KorokCore did not join", l->count);
            return;
        }
        l->items[game::ModuleCount] = &self;
        list = l;
    }

    // graph B, which updates input, runs before graph A; in A, KorokCore's job goes before the Actor module's
    void BuildGraph(void* config, void* heap, List* l, void* graph) {
        BuildGraphNext(config, heap, l, graph);
        if (!list) return;
        JobDesc d = {};
        d.key = game::JobKey;
        d.keyed = 1;
        d.job = &self;
        d.priority = 0x80;
        d.unk_16 = 1;
        d.unk_18 = -1;
        d.core = 0xff;
        At<void (*)(void*, const JobDesc*)>(game::AddJob)(graph, &d);
        At<void (*)(void*, uint32_t, uint32_t)>(game::AddJobEdge)(graph, game::JobKey, game::ActorModule);
    }
}

void StartModule() {
    void* const* base = *At<void* const* const*>(game::SceneModuleSubVtable) + 2;
    for (size_t i = 0; i < VtableSlots; i++) vtable[i] = base[i];
    vtable[0x08 / 8] = reinterpret_cast<void*>(Delete);
    vtable[0x28 / 8] = reinterpret_cast<void*>(Init);
    vtable[0x30 / 8] = reinterpret_cast<void*>(Ready);
    vtable[0x60 / 8] = reinterpret_cast<void*>(Calc);
    vtable[0xc8 / 8] = reinterpret_cast<void*>(Name);
    vtable[0xd0 / 8] = reinterpret_cast<void*>(Name);
    self.vtable = vtable;
    AddFunc(&core, game::BuildModuleList, CoreOrder, reinterpret_cast<void*>(BuildList), reinterpret_cast<void**>(&BuildListNext));
    AddFunc(&core, game::BuildFrameGraph, CoreOrder, reinterpret_cast<void*>(BuildGraph), reinterpret_cast<void**>(&BuildGraphNext));
}

void** Modules(uint32_t* count) {
    *count = list ? list->count : 0;
    return list ? list->items : nullptr;
}
}
