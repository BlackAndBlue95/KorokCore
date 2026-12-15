#pragma once

#include <cstdint>

// TotK 1.2.1, main-relative
namespace kc::game {
    constexpr uintptr_t BuildModuleList = 0x11ca430;   // module config vt+0x20 (config, heap, list)
    constexpr uintptr_t BuildFrameGraph = 0xf86358;    // module config vt+0x28 (config, heap, list, graph)
    constexpr uintptr_t AddJob = 0xf86ec0;             // (graph, desc)
    constexpr uintptr_t AddJobEdge = 0xf86dec;         // (graph, before, after) by job key
    constexpr uintptr_t HeapAlloc = 0x931700;          // (heap, size, align, 0)
    constexpr uintptr_t SceneModuleSubVtable = 0x4638c80;   // GOT

    constexpr uint32_t ModuleCount = 77;
    constexpr uint8_t ActorModule = 9;
    constexpr uint8_t JobKey = 0x4f;   // graph A uses keys up to 0x4e
}
