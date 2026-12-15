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

    constexpr uintptr_t PlayerStep = 0x68a00c;     // x19 graph, x20 equipment, x21 player, x25 slots
    constexpr uintptr_t CameraUpdate = 0xa6ebbc;   // entry, x0 the player camera component
    constexpr uintptr_t ActorStep = 0x63c050;      // (comp, ctx), after the actor's animation
    constexpr uintptr_t VfrStep = 0xec98cc;
    constexpr uintptr_t PadManager = 0x462ff90;   // GOT
    constexpr uintptr_t ControllerCalc = 0x2a2dda8;   // sead::Controller::calc (controller)
    constexpr uintptr_t HasTag = 0x1232db4;
    constexpr uintptr_t LinkValid = 0x9ee828, LinkLock = 0xb583e0, LinkUnlock = 0x2b17280;

    // gmd::GameDataMgr; every accessor is (mgr, value or out, hash, index) unless noted
    constexpr uintptr_t GameDataMgr = 0x4721b98;
    constexpr uintptr_t GameDataCalc = 0xee96cc;   // module calc; commits the frame's writes under the game lock
    constexpr uintptr_t GetBool = 0x126dd10, SetBool = 0x126dcb8;
    constexpr uintptr_t GetInt = 0xdb4598, SetInt = 0x18e9cfc, AddInt = 0x1901e08;
    constexpr uintptr_t GetUInt = 0x19da89c, SetUInt = 0xe5d2f8;
    constexpr uintptr_t GetFloat = 0x19d8cf4, SetFloat = 0x199c3f8, AddFloat = 0x199019c;   // set and add: (mgr, hash, index, value)
    constexpr uintptr_t GetEnum = 0x11f4d88, SetEnum = 0x199c0c0;
    constexpr uintptr_t GetString32 = 0x19d9d8c, SetString32 = 0x199ce1c;
    constexpr uintptr_t GetString64 = 0xb66380, SetString64 = 0xb66934;
    constexpr uintptr_t SetString16 = 0x199ca58;
    constexpr uintptr_t GetVec3 = 0x19db0ec, SetVec3 = 0x199daec;

    constexpr uintptr_t InitWorldSaveData = 0x19b32b0;   // (world mgr), new games only
    constexpr uintptr_t WorldOnLoad = 0x110f210;         // (world mgr), the end of every save load
    constexpr uintptr_t PackSaveSlot = 0x241469c;        // (game data mgr, slot), GameData thread

    constexpr uintptr_t ActorInit = 0x7fd750;           // (actor, heap, create arg) -> 1 when the actor is ready
    constexpr uintptr_t ActorRequestDelete = 0x83aa68;  // (actor, reason)
    constexpr uintptr_t LifeUpdate = 0xf1187c;          // Life component vt+0x50 (life, ctx)
    constexpr uintptr_t DeathRequest = 0x64cc14;        // (death component, reason hash, ptr, int)
    constexpr uintptr_t SceneLoadStart = 0x124ce64;     // SeqOneShotNotifyLoadStart execute
    constexpr uintptr_t SceneLoaded = 0x2816c34;        // SeqOneShotDoneLoadingWorldMgr execute
    constexpr uintptr_t SceneOpened = 0x281af34;        // SeqOneShotOpenScenery execute
    constexpr uintptr_t ScreenOpen = 0x2a69044;         // every screen's vt+0x28 (screen, mode)
    constexpr uintptr_t ScreenClose = 0x2a6908c;        // every screen's vt+0x30 (screen, mode)
    constexpr uintptr_t ScreenMgr = 0x471ae40;

    constexpr uintptr_t ActorCreator = 0x462e3f8;    // GOT, the creator is behind two pointers
    constexpr uintptr_t CreateActor = 0xab92cc;      // (creator, const char** name, info[0xa0], handle, 0 x7)
    constexpr uintptr_t HandleAlive = 0x11177e4, HandleFailed = 0x158b5b8, HandleRelease = 0xab91a8;
    constexpr uintptr_t IdentityRotation = 0x462df00, UnitScale = 0x462e3f0;   // GOT
}
