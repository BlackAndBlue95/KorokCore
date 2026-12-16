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
    constexpr uintptr_t ScreenUpdate = 0x11e5d68;       // vt+0x2a8 of 81 screen classes; calls the screen's own vt+0x2b0
    constexpr uintptr_t ScreenMgr = 0x471ae40;
    constexpr uintptr_t PouchAdd = 0xce0eec;            // (pouch, const char** name, x2, category, count, ...), stack arguments too
    constexpr uintptr_t Pouch = 0x46cbc98;
    constexpr uintptr_t NoAttachment = 0x42d68e8;       // the empty name the game passes for "no attachment"
    constexpr uintptr_t ItemCategory = 0x1706d80;       // (int* category, const char** name) -> bool
    constexpr uintptr_t PouchCanRemove = 0x12e39c8;     // (pouch, const char** name, count, false, true) -> bool
    constexpr uintptr_t PouchRemove = 0xcdd8f8;         // (pouch, const char** name, count, true, reason, false)
    constexpr uintptr_t PouchSell = 0x1a6b2e0;          // (pouch, const char** name, count)
    constexpr uintptr_t PouchCount = 0xb51e38;          // (pouch, const char** name, 0) -> count

    constexpr uintptr_t ActorCreator = 0x462e3f8;    // GOT, the creator is behind two pointers
    constexpr uintptr_t CreateActor = 0xab92cc;      // (creator, const char** name, info[0xa0], handle, 0 x7)
    constexpr uintptr_t HandleAlive = 0x11177e4, HandleFailed = 0x158b5b8, HandleRelease = 0xab91a8;
    constexpr uintptr_t IdentityRotation = 0x462df00, UnitScale = 0x462e3f0;   // GOT

    // Saves: gmd::SaveDataMgr runs file commands on its own thread. GameDataMgr+0xcc8 lists the save files,
    // 0x80 bytes each, the path format first; file 0 is slot_%02d/progress.sav (GameDataList MetaData.SaveDirectory).
    constexpr uintptr_t SaveDataMgr = 0x4721b88;
    constexpr uintptr_t SaveCommand = 0x123baa0;        // the thread's handler (mgr, ?, FourCC, ...)
    constexpr uintptr_t SaveFile = 0x123c128;           // (device, const SaveArg*) -> bool, from the 'writ' command
    constexpr uintptr_t SaveFiles = 0xcc8, SaveFileCount = 0xcc0;
    constexpr const char* TemporarySave = "TemporaryGame.sav";   // file 0 when the game saves outside a slot

    // AINB node classes
    constexpr uintptr_t NodeRegistry = 0x76c224;      // () -> the static list every class registers on
    constexpr uintptr_t NodeListPush = 0x750854;      // (list, link)
    constexpr uintptr_t BuildNodeTable = 0x11b6f20;   // the AI module moves the list into its lookup table
    constexpr uintptr_t NodeKeys = 0x471bc50, NodeFactories = 0x471bc58, NodeCapacity = 0x471bc64;
    constexpr uintptr_t ActionVtable = 0x44973d8;     // OneShotDeathRequestDeath
    constexpr uintptr_t QueryVtable = 0x452f6f0;      // QueryGetLife
    constexpr uintptr_t HeapRoot = 0x462deb0, ThreadHeapSlot = 0x462dee0;   // GOT
    constexpr uintptr_t ThreadData = 0x2b17ae0, AllocNoHeap = 0x74c150;
    constexpr uintptr_t NodeActor = 0xe8a138;
    constexpr uintptr_t BindIn[] = {0x7a6c48, 0x788b1c, 0x7e1170, 0x789514, 0x808218};   // (node, &name, slot, 1, 0)
    constexpr uintptr_t BindOut[] = {0x752134, 0x7c63d8, 0x7c6130, 0x7c6670, 0x78aef8};  // (node, &name, slot, 1)
    constexpr uintptr_t OutBool = 0xdfeb08, OutInt = 0xfd0ec4, OutFloat = 0x110b6d0, OutString = 0x116b6d4, OutVec3 = 0xea1284;

    // combat
    constexpr uintptr_t ShotInit = 0x133e520;           // (shot request, type, offset[3], key[12])
    constexpr uintptr_t ShotSend = 0x133e5c4;           // (shooter comp, shot request) -> bool
    constexpr uintptr_t AttackSensor = 0x6b6834;        // (sensor comp, attack request)
    constexpr uintptr_t ShotLaunch = 0x16490d0;         // (shooter comp, launch record, shot request, pos, flag, dir)
    constexpr uintptr_t BowRelease = 0x6abcfc;          // (player, const float* speed)
    constexpr uintptr_t HitAttack = 0x838418;           // (victim, attack info)
    constexpr uintptr_t HitStop = 0x1621854;            // (stop mgr, reason) -> bool
    constexpr uintptr_t HitStopMgr = 0x4725ba8;         // holds the stop manager pointer
    constexpr uintptr_t JustAvoidActor = 0xbc7610;      // (node ctx) -> actor
    constexpr uintptr_t JustAvoidRead = 0x1d67300;      // (node ctx), the perfect dodge read
    constexpr uintptr_t JustAvoidRecord = 0x6a1bb0;     // (balance client) -> record or null
    constexpr uintptr_t JustAvoidAttacker = 0x848f8c;   // (record) -> attacker link
    constexpr uintptr_t JustAvoidDispatch = 0x6ab564;   // (balance module, message {client, type})
    constexpr uintptr_t JustAvoidModule = 0x46af328;    // holds the balance module pointer
    constexpr uintptr_t TargetSet = 0xed8330;           // (target comp, slot)
    constexpr uintptr_t TargetClear = 0x160eedc;        // (target comp)
    constexpr uintptr_t TargetAssign = 0xb279c0;        // (target info entry, target)
    constexpr uintptr_t LifeRead = 0x133b3bc;           // (&life comp slot) -> s32, the current life
    constexpr uintptr_t LifeRest = 0x156c2e0;           // (&life comp slot) -> s32, life left after the record offset
    constexpr uintptr_t AiRedirectArgA = 0xd3d9e0;      // () -> static object, the argument of the first battle redirect
    constexpr uintptr_t AiRedirectArgB = 0xdd59c0;      // () -> static object, the argument of the second battle redirect
}
