#pragma once

#include <cstdint>

// TotK 1.2.1 and 1.4.3, main-relative
namespace kc::game {
    enum class Build : uint8_t { V121, V143 };
    inline constinit Build build = Build::V121;   // set once by StartVersion, before anything reads a Ver

    // a value for each supported build; 0 where that build has no such thing
    struct Ver {
        uintptr_t v121, v143;
        constexpr Ver(uintptr_t both) : v121(both), v143(both) {}
        constexpr Ver(uintptr_t a, uintptr_t b) : v121(a), v143(b) {}
        operator uintptr_t() const { return build == Build::V143 ? v143 : v121; }
    };

    constexpr Ver BuildModuleList = {0x11ca430, 0xd0009c};   // module config vt+0x20 (config, heap, list)
    constexpr Ver BuildFrameGraph = {0xf86358, 0xb0ab0c};    // module config vt+0x28 (config, heap, list, graph)
    constexpr Ver AddJob = {0xf86ec0, 0x92c37c};             // (graph, desc)
    constexpr Ver AddJobEdge = {0xf86dec, 0xb0b5a0};         // (graph, before, after) by job key
    constexpr Ver HeapAlloc = {0x931700, 0x64db0};          // (heap, size, align, 0)
    constexpr Ver MountContent = {0xe7c8a4, 0xbdd6dc};       // (loader, heap): mounts the game's files as content:
    constexpr Ver SceneModuleSubVtable = {0x4638c80, 0x3969cc0};   // GOT

    constexpr uint32_t ModuleCount = 77;
    constexpr uint8_t ActorModule = 9;
    constexpr uint8_t JobKey = 0x4f;   // graph A uses keys up to 0x4e

    constexpr Ver PlayerStep = {0x68a00c, 0x4cf628};     // x19 graph, x20 equipment, x21 player, x25 slots
    constexpr Ver CameraUpdate = {0xa6ebbc, 0x718974};   // entry, x0 the player camera component
    constexpr Ver ActorStep = {0x63c050, 0x434fb0};      // (comp, ctx), after the actor's animation
    constexpr Ver VfrStep = {0xec98cc, 0x1b0834};
    constexpr Ver PadManager = {0x462ff90, 0x3960150};   // GOT
    constexpr Ver ControllerCalc = {0x2a2dda8, 0x27d341c};   // sead::Controller::calc (controller)
    constexpr Ver ControllerMgrCalc = {0, 0x479c20};   // sead::ControllerMgr::calc (manager); 1.4.3 inlines each controller's calc in it
    // the player's button mapper (0x1d30cbc) reads player 1's controller (x20): ldr w8,[x20,#8] / ldr w9,[x20,#0x114] / ldr w8,[x20,#0xc]
    constexpr Ver MapPressed = {0x1d30d78, 0}, MapHeld = {0x1d30db4, 0}, MapReleased = {0x1d30dec, 0};
    constexpr Ver MapReads = {0, 0xf23e44};       // 1.4.3 reads all three at once (x10, x9, x8), gated on w0 bit 0
    constexpr Ver HasTag = {0x1232db4, 0x2af55c0};
    constexpr Ver LinkValid = {0x9ee828, 0x1b2f20}, LinkLock = {0xb583e0, 0x45efd4};
    constexpr Ver MutexLock = {0x2b17270, 0x2bb7a60}, MutexUnlock = {0x2b17280, 0x2bb7a70};

    // gmd::GameDataMgr; every accessor is (mgr, value or out, hash, index) unless noted
    constexpr Ver GameDataMgr = {0x4721b98, 0x3ad66b0};
    constexpr Ver GameDataCalc = {0xee96cc, 0xa72abc};   // module calc; commits the frame's writes under the game lock
    constexpr Ver GetBool = {0x126dd10, 0xc8dd1c}, SetBool = {0x126dcb8, 0x2a9b0c4};
    constexpr Ver GetInt = {0xdb4598, 0x874828}, SetInt = {0x18e9cfc, 0x2a9ecd8}, AddInt = {0x1901e08, 0x2a9f624};
    constexpr Ver GetUInt = {0x19da89c, 0x2ab1e5c}, SetUInt = {0xe5d2f8, 0x3d39c8};
    constexpr Ver GetFloat = {0x19d8cf4, 0x2aa0df0}, SetFloat = {0x199c3f8, 0x2aa1fc0}, AddFloat = {0x199019c, 0x2aa289c};   // set and add: (mgr, hash, index, value)
    constexpr Ver GetEnum = {0x11f4d88, 0x2aa4268}, SetEnum = {0x199c0c0, 0x2aa5304};
    constexpr Ver GetString32 = {0x19d9d8c, 0x2aacdac}, SetString32 = {0x199ce1c, 0x2aad7f4};
    constexpr Ver GetString64 = {0xb66380, 0x3eecb8}, SetString64 = {0xb66934, 0x2aaf430};
    constexpr Ver SetString16 = {0x199ca58, 0x2aabe40};
    constexpr Ver GetVec2 = {0x19dac88, 0x2aa716c}, SetVec2 = {0x199d728, 0x2aa7b44};
    constexpr Ver GetVec3 = {0x19db0ec, 0x2aa8b00}, SetVec3 = {0x199daec, 0x2aa9ad4};

    // GameData structs: a ref is {entry, u32 index, u8 valid}; members are reached through their parent's ref
    constexpr Ver StructFind = {0xddbb04, 0x3cffe8};          // (mgr, ref out, hash) -> bool
    constexpr Ver StructChild = {0x80e6c4, 0x16fac0};         // (mgr, ref out, const ref*, hash) -> bool
    constexpr Ver StructGetInt = {0x882864, 0x19f9d4};        // (mgr, int32* out, ref, hash) -> bool
    constexpr Ver StructSetInt = {0x80eb0c, 0x16fdcc};        // (mgr, value, ref, hash)
    constexpr Ver StructAddInt = {0x15d6930, 0x2a9f6f8};       // (mgr, delta, ref, hash)
    constexpr Ver StructSetBool = {0x7ab63c, 0x923d20};       // (mgr, value, ref, hash)
    constexpr Ver StructSetFloat = {0x80f584, 0x170490};      // (mgr, ref, hash, float value)
    constexpr Ver StructSetEnum = {0x80f2f0, 0x170210};       // (mgr, value hash, ref, hash)
    constexpr Ver StructGetBool = {0xba7238, 0x545ff4};       // (mgr, bool* out, ref, hash) -> bool
    constexpr Ver StructGetFloat = {0xa5dc84, 0x6e044c};      // (mgr, float* out, ref, hash) -> bool
    constexpr Ver StructGetEnum = {0xbad788, 0x735698};       // (mgr, u32* out, ref, hash) -> bool
    constexpr Ver StructGetVec3 = {0xbdf940, 0x5462c0};       // (mgr, float out[3], ref, hash) -> bool
    constexpr Ver StructMemberCount = {0x11eaf24, 0x9ef600};  // (mgr, int32* count, parent ref, hash) -> bool; elements of an array member
    constexpr Ver StructElement = {0x942fe8, 0x282ed8};       // (mgr, ref out, parent ref, hash, index) -> bool; one element of an array member
    constexpr Ver StructGetIntElem = {0x92ff20, 0x710a20};    // (mgr, int32* out, element ref, hash) -> bool
    constexpr Ver StructGetStringElem = {0xd44600, 0x6e8e88}; // (mgr, const char** out, element ref, hash) -> bool

    constexpr Ver InitWorldSaveData = {0x19b32b0, 0x21cd5c0};   // (world mgr), new games only
    constexpr Ver WorldOnLoad = {0x110f210, 0xb6b9c0};         // (world mgr), the end of every save load
    constexpr Ver PackSaveSlot = {0x241469c, 0xd66e40};        // (game data mgr, slot), GameData thread

    constexpr Ver ActorInit = {0x7fd750, 0x3d4210};           // (actor, heap, create arg) -> 1 when the actor is ready
    constexpr Ver ActorRequestDelete = {0x83aa68, 0x63baa8};  // (actor, reason)
    constexpr Ver LifeUpdate = {0xf1187c, 0xae4484};          // Life component vt+0x50 (life, ctx)
    constexpr Ver DeathRequest = {0x64cc14, 0x1b4b738};        // (death component, reason hash, ptr, int)
    constexpr Ver PutAway = {0x842d3c, 0x3313d4};             // (actor, reason 0..5) -> bool; keeps the reason at bit 11 + reason of +0x28
    constexpr Ver Wake = {0xaedc50, 0x9d5414};                // (actor, mask of +0x28's low 11 bits, transform request) -> bool
    constexpr Ver SceneLoadStart = {0x124ce64, 0x1ff0d28};     // SeqOneShotNotifyLoadStart execute
    constexpr Ver SceneLoaded = {0x2816c34, 0x1febe8c};        // SeqOneShotDoneLoadingWorldMgr execute
    constexpr Ver SceneOpened = {0x281af34, 0x1ff1ec0};        // SeqOneShotOpenScenery execute
    constexpr Ver ScreenOpen = {0x2a69044, 0xb0cca8};         // every screen's vt+0x28 (screen, mode)
    constexpr Ver ScreenClose = {0x2a6908c, 0xaab0};        // every screen's vt+0x30 (screen, mode)
    constexpr Ver ScreenUpdate = {0x11e5d68, 0x217b838};       // vt+0x2a8 of 81 screen classes; calls the screen's own vt+0x2b0
    constexpr Ver ScreenUpdateCall = {0x2b00bd4, 0x2b79930};   // vt+0x128 of the same classes, calls vt+0x2a8; 1.4.3 inlines ScreenUpdate there
    constexpr Ver ScreenStep = {0xad13e8, 0x1fb4c0};           // vt+0x88 of 82 screen classes: takes the request at +0x16d, moves the state at +0x16e
    constexpr Ver LoadingScreenVtable = {0x43e1d40, 0x372aa08};   // UILoadingFadeScreen, the LoadingFade_00 screen
    constexpr Ver ScreenMgr = {0x471ae40, 0x3acf960};
    constexpr Ver PouchAdd = {0xce0eec, 0x20986b0};            // (pouch, const char** name, x2, category, count, ...) -> taken; stack arguments too
    constexpr Ver Pouch = {0x46cbc98, 0x3a81678};
    constexpr Ver EmptyName = {0x42d68e8, 0x361e068};          // global: the empty name the game passes for no attachment or start point
    constexpr Ver ItemCategory = {0x1706d80, 0x2195a40};       // (int* category, const char** name) -> bool
    constexpr Ver PouchCanRemove = {0x12e39c8, 0xd62b58};     // (pouch, const char** name, count, false, true) -> bool
    constexpr Ver PouchRemove = {0xcdd8f8, 0x209b754};         // (pouch, const char** name, count, true, reason, false)
    constexpr Ver PouchSell = {0x1a6b2e0, 0x20aba44};          // (pouch, const char** name, count)
    constexpr Ver PouchCount = {0xb51e38, 0x6e8368};          // (pouch, const char** name, 0) -> count

    constexpr Ver ActorCreator = {0x462e3f8, 0x395e008};    // GOT, the creator is behind two pointers
    constexpr Ver CreateActor = {0xab92cc, 0x599670};      // (creator, const char** name, info[0xa0], handle, 0 x7)
    // a spawn handle's request: its u16 state is 1 or 2 while busy, 3 when made and waiting to be taken, 5 or 6 when
    // failed and 9 when done
    constexpr Ver HandleFinished = {0x11177e4, 0x2ae4cfc}, HandleFailed = {0x158b5b8, 0x2ae4cd4}, HandleRelease = {0xab91a8, 0x97df04};
    constexpr Ver HandleBusy = {0x1240744, 0x2ae4c78}, HandleReady = {0xfc128c, 0x2ae4ca0};
    constexpr Ver SpawnLinkVt = {0x42e55e0, 0x362cd08};     // vtable of the actor link a spawn handle keeps at +8 (class data 0x42e55d0)
    constexpr Ver HandleTake = {0xec9c2c, 0x190b0c4};       // (handle, ActorLink*, wake, link flags) -> bool; fills the link from a ready request and ends it
    constexpr Ver IdentityRotation = {0x462df00, 0x395d988}, UnitScale = {0x462e3f0, 0x395dfc8};   // GOT

    // Saves: gmd::SaveDataMgr runs file commands on its own thread. GameDataMgr+0xcc8 lists the save files,
    // 0x80 bytes each, the path format first; file 0 is slot_%02d/progress.sav (GameDataList MetaData.SaveDirectory).
    constexpr Ver SaveDataMgr = {0x4721b88, 0x3ad66a0};
    constexpr Ver SaveCommand = {0x123baa0, 0xd968b0};        // the thread's handler (mgr, ?, FourCC, ...)
    constexpr Ver SaveFile = {0x123c128, 0};           // (device, const SaveArg*) -> bool, from the 'writ' command
    constexpr Ver SaveWritten = {0, 0xd96ee0};         // 1.4.3 inlines SaveFile: tbnz w0 on its result
    constexpr uintptr_t SaveFiles = 0xcc8, SaveFileCount = 0xcc0;
    constexpr const char* TemporarySave = "TemporaryGame.sav";   // file 0 when the game saves outside a slot

    // AINB node classes
    constexpr Ver NodeRegistry = {0x76c224, 0x21b40};      // () -> the static list every class registers on
    constexpr Ver NodeListPush = {0x750854, 0xac64};      // (list, link)
    constexpr Ver BuildNodeTable = {0x11b6f20, 0xcf95b4};   // the AI module moves the list into its lookup table
    constexpr Ver NodeKeys = {0x471bc50, 0x3ad0768}, NodeFactories = {0x471bc58, 0x3ad0770}, NodeCapacity = {0x471bc64, 0x3ad077c};
    constexpr Ver ActionVtable = {0x44973d8, 0x37e0260};     // OneShotDeathRequestDeath
    constexpr Ver QueryVtable = {0x452f6f0, 0x38788c0};      // QueryGetLife
    constexpr Ver HeapRoot = {0x462deb0, 0x395da80}, ThreadHeapSlot = {0x462dee0, 0x396f7a8};   // GOT
    constexpr Ver ThreadData = {0x2b17ae0, 0x2bb74c0}, AllocNoHeap = {0x74c150, 0x1510};
    constexpr Ver NodeActor = {0xe8a138, 0xb58158};
    constexpr Ver BindIn[] = {{0x7a6c48, 0x28fe0}, {0x788b1c, 0x1cc244}, {0x7e1170, 0x15a20}, {0x789514, 0x23ea64}, {0x808218, 0x1fa7d0}};   // (node, &name, slot, 1, 0)
    constexpr Ver BindOut[] = {{0x752134, 0x130b0}, {0x7c63d8, 0x19f448}, {0x7c6130, 0x2d420}, {0x7c6670, 0x545650}, {0x78aef8, 0x2d100}};  // (node, &name, slot, 1)
    constexpr Ver OutBool = {0xdfeb08, 0xaecd98}, OutInt = {0xfd0ec4, 0xb5239c}, OutFloat = {0x110b6d0, 0xb9b818}, OutString = {0x116b6d4, 0xca9714}, OutVec3 = {0xea1284, 0xaece30};

    // combat
    constexpr Ver ShotInit = {0x133e520, 0};           // (shot request, type, offset[3], key[12])
    constexpr Ver ShotCtor = {0, 0x1b809ec}, ShotVtable = {0, 0x361e9a8};   // 1.4.3 inlines ShotInit: the default request, then the shot's vtable
    constexpr Ver ShotSend = {0x133e5c4, 0x1bfbaa4};           // (shooter comp, shot request) -> bool
    constexpr Ver ShotReserve = {0x85b2ac, 0x1bf8df4};         // (shooter comp, reserve request) -> s32, below 0 until one is ready
    constexpr Ver ReserveInit = {0x133e434, 0};                // (reserve request) the default request; 1.4.3 inlines it
    constexpr Ver ReserveDefault = {0, 0x2d027d8}, ReserveRotation = {0, 0x2d02770};   // 1.4.3: what its inlined default copies in
    // a value on the reserve request's list; 1.2.1 (list, index, const char** name, const T*), 1.4.3 drops the index and adds at the count
    constexpr Ver ReserveVec3 = {0xf5637c, 0x1b213e4}, ReserveFloat = {0x133e6b4, 0x186ff28};
    constexpr Ver AttackSensor = {0x6b6834, 0x1bf20cc};        // (sensor comp, attack request)
    constexpr Ver ShotLaunch = {0x16490d0, 0x1bfbc44};         // (shooter comp, launch record, shot request, pos, flag, dir)
    constexpr Ver BowRelease = {0x6abcfc, 0x1b6f068};          // (equipment user, const float* speed)
    constexpr Ver HitAttack = {0x838418, 0x2fb9b0};           // (victim, attack info)
    constexpr uintptr_t HitAttackInlined[2] = {0x2f1e2c, 0x2f3418};   // 1.4.3 runs HitAttack inline behind its slot compare here
    constexpr Ver HitStop = {0x1621854, 0x2b3c730};            // (stop mgr, reason) -> bool
    constexpr Ver HitStopMgr = {0x4725ba8, 0x3ada838};         // holds the stop manager pointer
    constexpr Ver JustAvoidActor = {0xbc7610, 0x6bc918};      // (node ctx) -> actor
    constexpr Ver JustAvoidRead = {0x1d67300, 0x23f29a0};      // (node ctx), the perfect dodge read; 1.4.3 past its early-out (+0x27 set)
    constexpr Ver JustAvoidRecord = {0x6a1bb0, 0x1b86918};     // (balance client) -> record or null
    constexpr Ver JustAvoidAttacker = {0x848f8c, 0x4640c4};   // (record) -> attacker link
    constexpr Ver JustAvoidDispatch = {0x6ab564, 0x4f1a84};   // (balance module, message {client, type})
    constexpr Ver BalanceModule = {0x46af328, 0x3a64670};      // global: the game balance module; its view for the in-view test is at +0x42d8
    constexpr Ver TargetReset = {0xed8330, 0x83be9c};         // (target comp, slot)
    constexpr Ver TargetClear = {0x160eedc, 0x1c1e818};        // (target comp), resets slots 0 to 17
    constexpr Ver LifeRead = {0x133b3bc, 0x1b0b3e0};           // (&life comp slot) -> s32, the current life
    constexpr Ver LifeRest = {0x156c2e0, 0x1b0b4d0};           // (&life comp slot) -> s32, life left after the record offset
    constexpr Ver AiRedirectArgA = {0xd3d9e0, 0x18775d8};      // () -> static object, the argument of the first battle redirect
    constexpr Ver AiRedirectArgB = {0xdd59c0, 0x1877638};      // () -> static object, the argument of the second battle redirect

    // equipment
    constexpr Ver EquipSlot = {0x15d22e0, 0x1c93c60};          // (slot value) -> internal slot, 0 when not a slot
    constexpr Ver EquipOccupied = {0xcaf228, 0};       // (equip comp, slot) -> bool
    constexpr Ver EquipCreate = {0xd40ea4, 0xaf100c};         // (equip comp, slot, &name, state, -1, -1, &attach, 1, effType, effValue, 0, -1)
    constexpr Ver NameBase = {0x7af0b4, 0x511d40};            // (name buffer, const char** source), base name
    constexpr Ver WeaponType = {0x102a018, 0x1b0fdc4};         // (&weapon comp) -> weapon type
    constexpr Ver ArmorSeriesIndex = {0xb7cec8, 0x49d690};    // (&armor comp) -> series index
    constexpr Ver ArmorSeriesNames = {0x4311390, 0x3658870};   // const char* table indexed by armor series (0 None .. 45 ThunderHelm)
    constexpr Ver EquipDrop = {0x1342dac, 0x1b738e4};          // (equip comp, DropRequest*, slot, 0, weapon flag, 0)
    constexpr Ver DropVectors = {0x16ce490, 0x1c95530};        // (equip comp, slot, float* velocity, float* angular), scales both by 0.3 for kind 3 equipment
    constexpr Ver DropMemoryUnlink = {0x1709ec0, 0x1ce23c0};   // (actor, slot), releases the memory equipment for slots 0, 3, 4
    constexpr Ver DropRateRoot = {0x471dcb0, 0x3ad27c8};       // its +0xc8 +0xc0 +0x70 float is the drop rate
    constexpr Ver DropSlowScale = {0x3811cd0, 0x2d016cc};      // float 0.6, the drop scale when the rate is below 1
    constexpr Ver DropSpinScale = {0x3812720, 0x2d02104};      // float -0.5236, the spin factor of a drop
    constexpr Ver DurabilityNotify = {0xf13628, 0xae5f80};    // (life comp), stores a new durability

    // items
    constexpr Ver GameFlagS32 = {0xf39b90, 0xce5d18};         // (mgr, int32* out, hash) -> bool
    constexpr Ver PouchCategory = {0xd4499c, 0xd61a80};       // (pouch mgr, category) -> 16-byte category ref
    constexpr Ver PouchActive = {0x1a7a010, 0x20c0750};        // (pouch mgr, int32* category, int32* index)
    constexpr Ver ShopComp = {0x1b1d748, 0x194f75c};           // (actor) -> shop comp
    constexpr Ver ShopGoodName = {0xe89efc, 0xb35970};        // (good, const char** name) -> bool; NUL-terminates the good's name
    constexpr Ver ShopPrice = {0x156f510, 0x1bfe790};          // (good) -> s32 price

    // npcs
    constexpr Ver EventEndBranch = {0xcfefc4, 0x753cbc};      // inline in the event-finished branch; x19 = the event sequence
    constexpr Ver BsaPush = {0xc6f540, 0x504518};             // (bsa comp, const uint32* message), ring push
    constexpr Ver BsaStates = {0x1568f60, 0};          // (bsa comp*) -> its state record: the five current states at +0x84, flag masks at +0x4e0
    constexpr Ver BsaFlag = {0x132f960, 0x1b083e8};            // (bsa comp*, bit) -> bool; any current state has the flag bit
    constexpr Ver SageParam = {0x1011428, 0xaed150};          // (actor) -> sage common param comp
    constexpr Ver SageParamItem = {0x113b3bc, 0xb9ef80};      // (sage param comp) -> the u32 sage type; 1.4.3: a pointer to it
    constexpr Ver RiderComp = {0x1152394, 0xd3c7e8};          // (actor) -> rider comp (comp 107)
    constexpr Ver ActorLinkVt = {0x42d6468, 0x361dbe8};        // ActorLink class data; its vtable is this + 0x10
    constexpr Ver ActorLinkSet = {0x809ecc, 0x155ec};        // (link, actor, u32 flag) -> bool; fills the link from the actor, flag 0 registers nothing
    constexpr Ver ActorLinkRelease = {0x76eb88, 0xdb8584};    // (link), ends the link's hold on its actor
    constexpr Ver Mount = {0x80a274, 0x502e60};               // (rider comp, ActorLink*, u32 kind, u32 seat) -> bool; kind 0 does nothing
    constexpr Ver Dismount = {0x8096a8, 0xc448c8};            // (rider comp, u64 mode, bool flag) -> bool; mode is used as u32
    constexpr Ver AffiliationComp = {0xfa8004, 0x194f834};     // (actor) -> affiliation comp (comp 7); its s32 at +0x28 is the type
    constexpr Ver SystemItem = {0x11dc374, 0};         // (*SystemScene, index) -> system item; item 22 is the sage manager
    constexpr Ver SageWarp = {0x1965ef0, 0x1fa0b50};           // (sage mgr, float x, float z), warps the sages
    constexpr Ver SageWarpSoul = {0x19655d4, 0x1fa01f0};       // (sage mgr, float x, float z), warps the soul
    constexpr Ver SageFormationStep = {0x1964228, 0x1f9eb80};  // (sage mgr), one step for each of the five sage entries
    constexpr Ver SageBrakeAway = {0x1f0622c, 0x1f98a4c};      // (sage mgr, u32 type)
    constexpr Ver ItemNames = {0x4633c98, 0x39644d8};   // the item name table's object; names from ItemNamesAt
    constexpr Ver ItemNamesAt = {0x1d0, 0x1e8};
    constexpr Ver ItemNameCount = {31, 33};
    constexpr Ver SageSoulHashes = {0x3828fb0, 0x2d18d38};     // u32[20]: the GameData member hash of item index - 6
    constexpr Ver TalkedOwnerComp = {0x686048, 0xbcfde4};     // (actor) -> the comp at actor+0x228 +0x88, the talked write's target
    constexpr Ver TalkedBusy = {0x10abb24, 0xd46804};         // (comp, u64 0) -> bool; true while the comp is busy
    constexpr Ver TalkedWrite = {0x1579334, 0x2a9ba18};        // (mgr, bool talked, ref, u32 actor id), writes the HaveTalked bool
    constexpr Ver HorseOfItem = {0x15becd0, 0};        // (system item 21) -> the horse comp
    constexpr Ver HorseRegister = {0x197ff00, 0x1fc0998};      // (horse comp, ActorLink* or null, u32 flag)
    constexpr Ver HorseRegistered = {0x1995a54, 0x1fc0d8c};    // (horse comp, ActorLink*) -> bool; the link is the registered horse
    constexpr Ver HorseFamiliarity = {0x197ec54, 0x1fbf680};   // (horse comp) -> float familiarity, -1 when unknown
    constexpr Ver SeatRiderState = {0xb5e46c, 0x954e30};      // (ridable comp, s32 seat) -> the seat's rider state, 0 when empty
    constexpr Ver RiderRiding = {0xa0ef00, 0x619514};         // (rider comp) -> bool; state 1 and the ridden actor's link resolves
    constexpr Ver RiderOrder = {0x10eee0c, 0xc29848};         // (rider comp): sends the order bits of +0xf8, target +0x10c and gear +0x118
    constexpr Ver HorseGearSpeed = {0xd07944, 0x26c7bc};      // (horse comp, gear) -> m/s from HorseGearSpeeds row +0x34; gear 0 gives 0
    // the rider update's RiderParam tests, w8 the flag and x19 the rider comp; taken when the flag is set
    constexpr Ver RideTieTest = {0x6717f8, 0x468600}, RideTieSet = {0x671d30, 0x468fbc};         // IsConstraintsBreakable
    constexpr Ver RideTieRidden = {0x28, 0x38};                                                 // below fp: the actor being ridden
    constexpr Ver RideMessageTest = {0x67126c, 0x468000}, RideMessageSet = {0x671c8c, 0x4689d8}; // IsAutoGetOffByRidableMessage
    // ExecutePlayerManipulate update, x20 the player: the stick ride fails when the tilt s0 passes the limit s1
    constexpr Ver StickTiltTest = {0x1d6a370, 0x23f594c}, StickTiltKeep = {0x1d6a37c, 0x23f5958};

    // resources
    constexpr Ver ResourceRequest = {0x7b7070, 0x850b60};     // (mgr, req, const char** name, info) -> u32 status; name is the built request
    constexpr Ver ResourceName = {0x8af58c, 0x159be0};        // (req) name builder: name at req+0x2d8, flags at req+4 (bit 1 .szs, bit 2 .zs, bit 3 .mc)
    constexpr Ver ContentOpen = {0x2a26df4, 0x575760};        // content device vt+0x68 (device, FileObj*, const char** name, mode) -> device or 0
    constexpr Ver ContentClose = {0x2a26fa4, 0x575aa0};       // vt+0x70 (device, FileObj*) -> bool
    constexpr Ver ContentFlush = {0x2a27004, 0x27bb390};       // vt+0x78 (device, FileObj*) -> bool
    constexpr Ver ContentRead = {0x2a270d4, 0x147664};        // vt+0x90 (device, u64* count, FileObj*, buf, u32 size) -> bool
    constexpr Ver ContentSize = {0x2a2735c, 0x575a50};        // vt+0xb8 (device, u32* size, FileObj*) -> bool
    // 1.4.3 runs the content device's open, close, read and size inline in sead's file calls when the device's slot
    // holds them: each pair is the branch on that compare and where a mismatch goes, the call through the slot
    constexpr uintptr_t ContentInlined[][2] = {
        {0x1660b0, 0x166304}, {0x16b008, 0x16b00c}, {0x5f58c4, 0x5f58c8},     // open
        {0x165d54, 0x165da0}, {0x16b0b8, 0x16b0bc}, {0x5f5afc, 0x5f5b00},     // close
        {0x1656a8, 0x1656ac}, {0x165e70, 0x165f70}, {0x1046e44, 0x1046e48},   // read
        {0x165730, 0x165c54},                                                 // size
    };
    // a resource handle is 0x28 bytes its owner keeps, zeroed while empty. A file with no size table entry is sized
    // from the file itself
    constexpr Ver ResourceLoad = {0x7b6f38, 0x215360};        // (handle, const char** name, load args, u32* status or NULL) -> bool
    constexpr Ver LoadArgsVtable = {0x42dced0, 0x3624630};     // load args start with it; with no args a .bntx is not a texture
    constexpr Ver ResourceUnload = {0x76fd90, 0x52b904};      // (handle): lets go of the resource and empties the handle
    constexpr Ver ResourceFailed = {0xb1c1e8, 0x1ecbc8};      // (handle) -> bool
    constexpr Ver ResourceLoaded = {0x10a0668, 0x288efec};     // (handle) -> bool
    constexpr Ver ResourceReady = {0x9905c0, 0x217134};       // (handle, 0) -> bool: set up for use; the UI asks once a frame until it is
    constexpr Ver ResourceOf = {0xb51804, 0xa30e24};          // (handle) -> the resource, or NULL
    constexpr Ver AsTexture = {0xb518a0, 0};           // (resource) -> the resource if it is a texture, else NULL
    constexpr Ver TextureInfoOf = {0xb517e0, 0x71154c};       // (texture resource) -> its nn::ui2d TextureInfo

    // filters
    constexpr Ver ActorSlotCreate = {0xabab98, 0x59c870};     // (mgr, kind, const char** name, ctx, u32* out, flag) -> slot item or 0
    constexpr Ver PlacementWalk = {0xb85d98, 0x4b680};       // the Banc placement walk, calls PlacementEntry per Actors entry
    constexpr Ver PlacementEntry = {0xb8a134, 0x505e8};      // (entry out, BYML node) -> placement entry filled in
    constexpr Ver WalkCreateTest = {0xb863d4, 0x4bc5c};      // the walk's test of the entry's name flag; one side runs ActorSlotCreate inline
    constexpr Ver WalkCreateBlock = {0xb87974, 0x4dac4};     // the test's target: argument setup for the walk's call
    constexpr Ver WalkCreateCall = {0xb87994, 0x4db1c};      // the walk's bl ActorSlotCreate
    constexpr Ver PathBaseName = {0x7af0b4, 0x511d40};       // ({char*, s32 size} out, const char** path) copies what follows the last '\'
    constexpr Ver DropCreate = {0x16b3af0, 0x1c78060};         // (x0..x4) drop item creation; x1 is the dropping actor
    constexpr Ver EquipmentUserCreate = {0x12a8b44, 0xa1bc30};  // equipment user creation (EquipmentUser_*)
    constexpr Ver AttachmentCreate = {0x12b13dc, 0xaae1f8};   // attachment creation (Attachment_*)
    constexpr Ver ConnectedCreate = {0x117f4a4, 0xc4bf78};    // create and connect (from sub_117ac64)
    constexpr Ver ConnectedCreateSync = {0x140cb58, 0x195b114};  // create and connect, synchronous (from sub_140cae0)
    constexpr Ver DamageTotal = {0x64b490, 0x4403a0};         // str w9 in the Life apply (life x19): w9 = calc counters +0x1a8 and +0x1230, stored to life+0x18e8
    constexpr Ver AsRequest = {0x6b4fd0, 0x4dc628};           // (request, flag) -> bool: +0 actor, +8 command, +0x10 slot, +0x14 rate
    constexpr Ver CookAdd = {0x1a5f684, 0x20a0144};            // (pouch, dish) adds a cooked dish; dish fields as in kc_dish
    constexpr Ver CookNames = {0x4307bb0, 0x364efb0};          // 8-byte pointers to the dish actor names, one per cooking kind
    constexpr uint32_t CookKinds = 0x48;

    // version
    // typed lookups 1.4.3 inlines (see kc::Typed): the untyped scene system getter and the types' key getters
    constexpr Ver SceneSystemAt = {0, 0x89f9b0};       // (scene, index)
    constexpr Ver WeakTarget = {0, 0x7ee644};          // (weak link) -> its object while the link holds
    constexpr Ver SageMgrKey = {0, 0xc1e2e8};
    constexpr Ver HorseKey = {0, 0xc1eb70};
    constexpr Ver BsaKey = {0, 0xc345c4};
    constexpr Ver EnergyKey = {0, 0xc1ee50};
    constexpr Ver IntegratorKey = {0, 0x1918a40};
    constexpr Ver SaveSystemKey = {0, 0xc1e348};
    constexpr Ver LocationUiKey = {0, 0xc1e3a8};
    constexpr Ver CameraParamKey = {0, 0xb281c4};
    constexpr Ver EntryKey = {0, 0x89fe90};
    constexpr Ver TextureKey = {0, 0x20da82c};

    // main's build ids, first 8 of 20 bytes
    constexpr uint8_t BuildId121[8] = {0x9b, 0x4e, 0x43, 0x65, 0x05, 0x01, 0xa4, 0xd4};
    constexpr uint8_t BuildId143[8] = {0x27, 0x71, 0x78, 0xb7, 0xdb, 0xa1, 0xb6, 0xd4};

    // effects
    constexpr Ver EffectHolder = {0x1066da0, 0x2af5338};      // (actor) -> [actor+0x228] + 0x68, 0 if none
    constexpr Ver EffectEmit = {0x9ffe64, 0x340980};         // (XLink user, const char* key, handle*, 0); user+0x19 & 0x8 picks the Effect manager
    constexpr Ver EffectMove = {0x1daf314, 0x24382c4};        // (handle*, vec3 pos, vec3 scale)
    constexpr Ver EffectMatrix = {0x13b1bd0, 0x18fd7bc};      // (handle*, mat34*, vec3 scale)
    constexpr Ver EffectFade = {0xb94c7c, 0x6e34e8};         // (handle*, int frames)
    constexpr Ver EffectFadeByKey = {0xaf78bc, 0xab5b6c};    // (handle*, int frames)
    constexpr Ver EffectKill = {0xbbccac, 0xc89fb4};         // (handle*)
    constexpr Ver EffectProperty = {0x698a0c, 0x2b7b1f0};     // (holder, u32 property hash, s32 value)
    constexpr Ver FxPools = {0x462f290, 0x395f388}, FxSizes = {0x462f298, 0x395f390};   // GOT: per handle type, the instance array and the instance size

    // sound
    constexpr Ver AudioObject = {0x463a368, 0x396b508};       // GOT: holds the address of the audio object variable (0x47198c8)
    constexpr Ver AudioVolume = {0xf300ec, 0x9be880};        // (audio, float 0..128, int bus 0..2)
    constexpr Ver BgmOwnerFn = {0x1c950dc, 0x29121b8};        // () -> the BGM owner; its +0x38 is the BGM module
    constexpr Ver BgmStart = {0x1c95104, 0x290c234};          // (BGM module, const char** name, sret handle)
    constexpr Ver BgmStop = {0x19fb958, 0x2904864};           // (handle*): the object in handle+0 is stopped
    constexpr Ver BgmStopByName = {0x1a23d94, 0x2053c98};     // (BGM player, const char** name, int fade)
    constexpr Ver BgmPlayerFn = {0xd9ec98, 0xcfde2c};         // () -> the BGM player module that stop-by-name takes
    constexpr Ver BgmSceneOff = {0x1ec2c2c, 0x28c6d9c};       // ()
    constexpr Ver BgmTableOwner = {0x1017a44, 0xb6d180};     // () -> owner of the BGM table at +0x38
    constexpr Ver BgmFind = {0x101765c, 0xbc3138};           // (table, void** entry, u32 hash) -> bool
    constexpr Ver BgmSetS32 = {0x1138d48, 0xc900e0};         // (void** entry, u32 property hash, s32 value)
    constexpr Ver HolderPlay = {0xbbc7c0, 0x6d24a4};         // (holder, const char** key, handle pair*, mode): 0 effect, 1 sound, 2 both; queues the link's calc
    constexpr Ver HoldFind = {0xa3aa78, 0x4db2c0};           // (XLink user, const char* key, handle*, hold kind, 0): starts key unless the handle still plays it
    constexpr Ver HoldMark = {0xa3a970, 0x4d9fb0};           // (handle*): queues the instance's calc for this frame
    constexpr Ver HoldKind = {0x46356e8, 0x3966060};          // GOT: the kind the game's hold call passes
    constexpr uintptr_t ScreenSoundVt = 0x278;         // screen vtable slot: (screen, const char* sound key)
    constexpr Ver VoiceManager = {0xfa853c, 0x1a30334};       // () -> the first live entry of the manager list at 0x46a4100 (0 if none)
    constexpr Ver VoiceStart = {0x1a1b2d0, 0x2049288};        // (voices, evtm name, cue, u32 0, const char* "", u32 0); the return value is not used
    constexpr Ver EmptyString = {0x462e1b8, 0x395db78};       // GOT: holds the address of the game's empty string
    constexpr Ver EventMgr = {0x47258c8, 0x3ada558};          // global: the event manager
    constexpr uintptr_t EventMetaCount = 0xeb0, EventMetaEntries = 0xeb8, EventMetaList = 0x58;   // list object +0x58 of the event manager: entry count, entry array
    constexpr Ver MetaLoaderGot = {0x462fe48, 0x395f900};     // GOT: holds the address of the loader variable (0x46ba270); its object +0x38 is the metadata manager
    constexpr uintptr_t MetaLoaderField = 0x38;
    constexpr Ver MetaLoad = {0x1033270, 0xb12f9c};          // (metadata manager, sead string*) -> the loaded resource, NULL until it is ready
    constexpr Ver MessageSystem = {0x1dd8204, 0x245fec4};     // () -> the message system (once-initialised getter)
    constexpr uintptr_t MetaStartSlot = 0x78;          // metadata entry vtable: start after the bind (vt+0 takes the message system)

    // screens
    constexpr Ver UiMgr = {0x46cd480, 0x3a82e70};             // global: the UI manager
    constexpr Ver ScreenLoad = {0xec8714, 0xd37ff0};         // (UI manager, u32 hash) -> screen
    constexpr Ver ScreenUnload = {0x1145f8c, 0xc68f9c};      // (UI manager, u32 hash)
    constexpr Ver CtrlGuideScreen = {0x11eb06c, 0xd65dd8};   // (registry, u32 hash) -> screen
    constexpr Ver ScreenWindow = {0x194f448, 0x1f8899c};      // (registry, u32 hash) -> screen
    constexpr Ver ActionGuideSetType = {0x1ad5084, 0x212e1c4}; // (screen, int type)
    constexpr Ver DoCommandScreen = {0x19a4aec, 0x1fe537c};   // (registry, u32 hash) -> screen
    constexpr Ver PaneText = {0xb519b0, 0xba1730};           // (layout, const char* pane, text*, bool, 0)
    constexpr Ver LayoutLoaderGot = {0x46399c0, 0x396aa10};   // GOT: holds the address of a variable (0x4728b00) that holds the loader object
    constexpr uintptr_t LayoutLoaderField = 0x190;     // loader object field, the archive call's second argument
    constexpr Ver LayoutArchiveLoad = {0x11e03a8, 0xd3ec9c}; // (registry+0x3f0, loader field, 0x460e2c8, const char** category, 1, *GOT)
    constexpr Ver LayoutArchiveTag = {0x460e2c8, 0x3956188};  // the third argument: an address, not a GOT slot
    constexpr Ver LayoutArchiveGot = {0x462e0f0, 0x395db70};  // GOT: the sixth argument
    constexpr Ver LayoutArchiveDone = {0x1033e94, 0xb9ba44}; // (registry+0x3f0) -> bool
    constexpr uintptr_t LayoutLoaderSlot = 0x3f0;      // registry field the archive loader is kept in

    // rumble
    constexpr Ver RumbleModuleVar = {0x462ee90, 0x395ec30};   // GOT: holds the address of the rumble module variable (0x4727978)
    constexpr Ver RumblePlay = {0x1374e3c, 0x2b6bb6c};        // (module, const char** name, 0, -1, 1, float seconds, float gain)

    // settings: the Options screen (UISystemOptionScreen) and its rows
    constexpr Ver OptionsVtable = {0x43e9d70, 0x3732970};
    constexpr Ver OptionsDestroy = {0x1b274f8, 0x218ba60};       // vt+0x0 (screen): the destructor, also called by the deleting one
    constexpr Ver OptionsBuild = {0x1b27584, 0x218bb10};         // vt+0x2a0 (screen, heap): a row for each shown table entry
    constexpr Ver OptionsLayout = {0x1b27d34, 0x218c2c4};        // (screen): adds each listed row's stacked offset to its y; scroll to 0
    constexpr Ver OptionsSetup = {0x1b280d0, 0x218c5c0};         // vt+0x2c0 (screen): rows read their values; the amiibo button takes focus
    constexpr Ver OptionsUpdate = {0x1b283f8, 0x218c8ec};        // vt+0x2b0 (screen)
    constexpr Ver OptionsFocus = {0x1b28ba4, 0x218d0cc};         // vt+0x168 (screen, button): the cursor moved to button
    constexpr Ver OptionsCaption = {0x1b28258, 0x218c748};       // (screen, id): the caption box shows message "%04d" of id
    constexpr Ver FocusButton = {0x12338b0, 0xd3e47c};          // (screen, button) -> bool: puts the screen's cursor on button
    constexpr Ver AmiiboButton = {0x1ad2bd4, 0x212bb64};         // (amiibo row) -> its button
    constexpr Ver ToggleInit = {0x1ad36f0, 0x212c6ac};           // (row, table entry): label, then the state from the entry's flag
    constexpr Ver ToggleDecide = {0x1ad382c, 0x212c818};         // (row, button): a press flipped button; writes its state to the flag
    constexpr Ver ToggleButton = {0x1ad37f0, 0x212c7ac};         // (row) -> its button
    constexpr Ver ToggleShow = {0x1ad2ba4, 0x28f8850};           // (button, bool): sets the button's state and look
    constexpr Ver ChoiceInit = {0x1ad2f20, 0x212bf04};           // (row, table entry): label, index from the flag, arrows, value text
    constexpr Ver ChoiceStep = {0x1ad3430, 0x212c3e0};           // (row, bool back): one option along, written to the flag
    constexpr Ver ChoiceDecide = {0x1ad3230, 0x212c1e0};         // (row, button): A on button; the next option, wrapping, to the flag
    constexpr Ver ChoiceButton = {0x1ad3224, 0x212c1d0};         // (row) -> its button
    constexpr Ver ChoiceText = {0x1ad3168, 0x212c0e8};           // (row): value text, message "10%02d_%02d" of id and index
    constexpr Ver ChoiceArrow = {0x1ad3148, 0x21071fc};          // (arrow, bool hide): the row's right arrow at +0x30, left at +0x38
    constexpr Ver OptionsShownCount = {0x1a50f68, 0x2089c14};    // (table) -> entries whose show flag is set
    constexpr Ver OptionsShownAt = {0x1a50ff4, 0x2089cb4};       // (table, i) -> the i-th of those
    constexpr Ver PartFind = {0x70156c, 0x406acc};              // (layout, name) -> the part of that name, or NULL
    constexpr Ver PartClone = {0x6fef9c, 0x402848};             // (part, template part, name, 0): the rows' clones of a template
    constexpr Ver PaneAppend = {0x700480, 0x406094};            // (parent pane, pane)
    constexpr Ver HeapNew = {0x7fa8f0, 0x6a920};               // (size, heap, align): operator new

    // physics
    constexpr Ver CctBody = {0x1346e94, 0x2b49040};             // (actor) -> the character body, NULL when it has none
    constexpr Ver CctController = {0xc6d118, 0x502b54};        // (actor) -> the controller wrapper: entities at +0xe0, controller at +8
    constexpr Ver BodySetMatrix = {0x748c30, 0x25a450};        // (body, const float m[12]) under the body lock; NaN refused
    constexpr Ver BodySetVelocity = {0xacc874, 0x567750};      // (body, const float vel[3]); a NaN vel is refused
    constexpr Ver BodySetAngularVelocity = {0xacc65c, 0x25a1f0};   // (body, const float vel[3])
    constexpr Ver CctSetVelocity = {0x160bba4, 0x298cf64};      // (controller wrapper, const Vec3*) the move velocity it keeps until set again
    constexpr Ver ControllerVelocity = {0x1321ad4, 0x298ce1c};  // (controller wrapper, Vec3* out)
    constexpr Ver EntityImpulse = {0x1c7aae8, 0x29925b4};       // (entity, const float impulse[3])
    constexpr Ver EntityMass = {0x2320df0, 0x298f65c};          // (mass holder: [entity+0x10]+8) -> float
    constexpr Ver BodyImpulse = {0xcf600c, 0x44be18};          // (body, const float impulse[3]) velocity += impulse / mass, under the body lock
    constexpr Ver BodyMotion = {0xe8be30, 0xae4300};           // (body, mode 1 or 2)
    constexpr Ver BodyLayerSet = {0x102a068, 0x29adc08};        // (body, layer 0..25)
    constexpr Ver BodyMaskSet = {0xed9a98, 0xb1fdc0};          // (body, layer mask)
    constexpr Ver BodyMaskIndexSet = {0x10823c8, 0x8a3bec};    // (body, layer index); the mask comes from the table
    constexpr Ver LayerMaskGlobal = {0x462e038, 0x395dac0};     // GOT slot; **slot is the mask table's owner
    constexpr Ver BodyMassSet = {0x6ba934, 0x1b8ac9c};          // (physics object, alias, priority, scale)
    constexpr Ver PhysicsObject = {0x683504, 0xceec64};        // (actor) -> the physics object at actor+0x228 +0x288
    constexpr Ver GravityScaleSet = {0x15fc838, 0x298d004};     // (controller wrapper, float scale)
    constexpr Ver QueryBuild = {0xa77cc4, 0};           // (query, int, layer, sub layer, flag, x5, float distance)
    constexpr Ver DistanceQuery = {0, 0x3623980};       // 1.4.3's inlined QueryBuild: class data, vtable at +0x10
    constexpr Ver DistanceInit = {0, 0x193bfc};         // (query + 0xec0, float distance)
    constexpr Ver Cast = {0x85c300, 0x2bc610};                 // (from, to, query or NULL, const group*, filter index, float radius) -> bool
    constexpr Ver CollisionGroup = {0x161e990, 0xb694d0};      // (actor) -> {u32 group, u8 flag} through x8
    constexpr Ver QueryFree = {0xa779c0, 0x2bd020};            // (query)
    constexpr Ver ShapeInit = {0xf53900, 0xb3ac84};            // (query, shape*, float radius bits, layer, sub, u32, u32 flag) builds a custom-shape query
    constexpr Ver WaterOf = {0xe3d7fc, 0x298d060};              // (controller wrapper) -> [wrapper+8]+0x30, the water object
    constexpr Ver RagdollOf = {0x134b358, 0x194f618};           // (actor) -> the ragdoll component at actor+0x228 +0x3e8
    constexpr Ver RagdollStart = {0x134c348, 0x1bddcb0};        // (ragdoll, request 0x40 bytes)
    constexpr Ver RagdollEnd = {0x134b3fc, 0x1bdf2b4};          // (ragdoll)
    constexpr Ver RagdollSetState = {0x134b900, 0x1bdc9a0};     // (ragdoll, state)
    constexpr Ver RailMove = {0xdfba10, 0x25fd6c};             // (body, const float next[12]); 1.4.3: (body, vel out, ang out, next)
    constexpr Ver RailMoveApply = {0, 0x40e490};        // (body, const float vel[3], const float ang[3], 0)
    constexpr Ver PhysicsComponent = {0xda744c, 0xc3c734};     // (actor) -> the physics component, actor+0x228 +0x50 +0x20
    constexpr Ver ContactCursorInit = {0xacc4a0, 0x525574};    // (body) -> 0x48-byte cursor through x8, at the first entry
    constexpr Ver ContactOwner = {0x9f9c38, 0x297ebdc};         // (entry {Body*, u8 flags}) -> the other body's owner
    constexpr Ver LinkTarget = {0x74ad6c, 0xb14718};           // (link {holder, id}) -> entity, NULL when none or of an excluded kind

    // navigation
    constexpr Ver PathComponent = {0xea10c8, 0xaf5440};        // (actor) -> the path component
    constexpr Ver PathRequest = {0x1340090, 0xcb360c};         // (agent, const Vec3* goal); sets agent+0x1f8, +0x200 and pending +0x2b8
    constexpr Ver AgentPost = {0xe438f8, 0xabfe4c};            // (agent, queue, set, clear) message bits: 0 start, 1 stop, 2 update
    constexpr Ver AgentQueues = {0x4721488, 0x3ad5fa0};         // global: [+0x10] + 0x28 is the agents' message queue
    constexpr Ver PathGoal = {0x1024428, 0x2a3fe28};            // (agent) -> Vec3 through x8; point 0, NaN x when none
    constexpr Ver PathCount = {0x1024490, 0xc15488};           // (path) -> int
    constexpr Ver PathPoint = {0x1024498, 0xc15490};           // (path, index, Vec3* out)
    constexpr Ver PathLength = {0x23acabc, 0x2a3fecc};          // (agent, float limit) -> float, -1 without a path
    constexpr Ver LineOfSight = {0xc7120c, 0x651ac0};          // (nav agent, from, to, const float* optional or NaN, result or NULL) -> bool
    constexpr Ver ClosestNavPoint = {0x1103ff4, 0x2a40204};     // (agent, pos, out, 0, uint16* flags, bool, float radius) -> bool
    constexpr Ver RailOf = {0x14c93d0, 0x1a34fd0};              // (actor, key) -> rail, NULL when empty
    constexpr Ver RailFind = {0x1057824, 0x2b045a8};            // (actor+0x370 object, key) -> the rail RailOf tries first
    constexpr Ver RailList = {0xaddc48, 0x1952cc8};             // (actor) -> the rail list
    constexpr Ver RailTangent = {0xa1b260, 0x5f01c0};          // (rail, float t, Vec3* pos, Vec3* tangent or NULL, 0)
    constexpr Ver RailElement = {0x1110844, 0xd2f57c};         // (rail, index) -> element
    constexpr Ver RailProject = {0x24924cc, 0x2b4ad10};         // (Vec3* out, float* t, elemA, elemB, Vec3* pos) -> squared distance

    // perception
    constexpr Ver ReceiverOf = {0xfa7f68, 0x4f8d90};           // (actor) -> the perception receiver, actor+0x228 +0x380
    constexpr Ver EmitterOf = {0xfc12cc, 0xd0b840};            // (actor) -> the perception emitter, actor+0x228 +0x378
    constexpr Ver SenseFilter = {0x7df414, 0x4bfd60};          // (sense list, entry) -> true to skip the entry, as the list iterator 0x7df384 does
    constexpr Ver SenseScaleSet = {0x1c49c30, 0x1bc6cfc};       // (receiver, sense type < 6, float scale)
    constexpr Ver EmitEnable = {0x648150, 0x43abbc};           // (emitter+0x20, const uint32* key, bool)
    constexpr Ver EmitterKey = {0x3828044, 0x2d17ef4};          // rodata: the key the game passes to EmitEnable
    constexpr Ver EmitNoise = {0x69987c, 0x4cac5c};            // (emitter+0x20, noise desc)
    constexpr Ver EmitTerror = {0x6a1c08, 0x1f40d34};           // (emitter+0x20, terror desc)
    constexpr Ver TargetRefOf = {0xfa7f20, 0xb146e4};          // (actor) -> the target ref, actor+0x228 +0x4b0
    constexpr Ver TargetSlotOf = {0xfa8038, 0xb146fc};         // (target ref, index < 0x12, else 0) -> slot
    constexpr Ver TargetSetInfo = {0x6d9d44, 0xa70a1c};        // (slot, ActorLink*, opt {u16 0x100, u8 param at +2, u32 sense at +4})
    constexpr Ver AttentionDoAction = {0xe90058, 0x4e603c};    // (sender, user, do-action type, flag: 0 valid, 1 invalid)
    constexpr Ver AttentionReserve = {0x158513c, 0x1b27328};    // (receiver, do-action type, sender link)
    constexpr Ver PromptAccept = {0x161f350, 0x1d00ac0};        // (player actor, flag: 1 sends, 0 does not)
    constexpr Ver EqsFleeBuild = {0x1fedc0c, 0x262f5d4};        // (flee query node: holders +0x20 base, +0x30 target, +0x38 radius, +0x40 valid, +0x48 result; node+8 = AI context)

    // actors
    constexpr Ver ActorRegistry = {0x462ded8, 0x395da68};     // GOT: **GOT is the registry, its tree root at +0x38
    constexpr Ver EntryValid = {0x14c40fc, 0x877728}, EntryActor = {0x140d310, 0};         // (registry entry) -> bool, actor
    constexpr Ver LinkToActor = {0x753530, 0x1afbe4};        // (link) -> ActorRef, returned through x8
    constexpr Ver ActorRefRelease = {0xf85448, 0xc7b9ec};    // (ActorRef)
    constexpr Ver NameOf = {0xfc12b0, 0x2ae6b18};             // (&actor) -> actor+0x18, where the name pointer is kept
    constexpr Ver InstanceNameOf = {0xbaea48, 0x2af54d4};     // (actor) -> instance name
    constexpr Ver SetTransform = {0x6ba86c, 0x45ce70};       // (actor, float m[12], 0 = warp, 1 = move)
    constexpr Ver SetScale = {0xe4d1f4, 0x2af599c};           // (actor, float s[3])
    constexpr Ver AttachmentOf = {0x67b6b0, 0x9fb7e4};       // (actor) -> the attachment component
    constexpr Ver DetachAttachment = {0x1582eec, 0x1b23a78};  // (attachment), state +0x420 == 4 only
    constexpr Ver HolderOf = {0x13e4e78, 0xc3c7f8};          // (actor) -> the actor holder
    constexpr Ver HolderConnect = {0x1573280, 0x1b11b0c};     // (holder, const char** key, link) -> bool
    constexpr Ver LodOf = {0x842aa4, 0x9a89d4};              // (actor) -> the LOD component
    constexpr Ver LodHoldSet = {0x6858a4, 0x4e6a4c};         // (LOD, k) sets bit k+3 of +0x90 atomically
    constexpr Ver InfoTable = {0x462e3c8, 0x395dfe8};         // GOT: the ActorInfo table singleton
    constexpr Ver InfoFind = {0x14dc7bc, 0xa2e240};          // (table, u32 hash) -> record, name at +0x54
    constexpr Ver PauseMaskPush = {0x8aa77c, 0x2e90e0};      // (actor, mask id, flags)
    constexpr Ver PauseMaskErase = {0x7fc9e0, 0x672540};     // (actor, mask id) -> bool

    // anim
    constexpr Ver AnimStepEnd = {0x639f14, 0x34b260};        // actor step, after the animation call returns (step in AnimStepReg)
    constexpr Ver AnimStepReg = {19, 8};
    constexpr Ver AnimStepInlined = {0, 0x423338};     // the same step inlined into another caller (x19)
    constexpr Ver AsOf = {0x1082400, 0xba8ed0};              // (actor) -> the AS object
    constexpr Ver AsSlotCommand = {0xd2881c, 0x2ad40c};      // (AS, slot) -> name of the command playing on slot
    constexpr Ver AsFrame = {0x1345e1c, 0x2934a74};           // (AS, slot) -> float
    constexpr Ver AsLength = {0x6b604c, 0x29345b0};           // (AS, slot) -> float
    constexpr Ver AsSetFrame = {0x1122d78, 0xc74e44};        // (actor, slot, float frame, all slots)
    constexpr Ver AsSetRate = {0x6c9d7c, 0x2934950};          // (AS, slot, float rate)
    constexpr Ver AsSlotRecord = {0x10dc754, 0x29359d8};      // (AS, slot) -> event record
    constexpr Ver HoldType = {0x1320010, 0x293b0b0};          // (record, hold entry) -> event type
    constexpr Ver TriggerType = {0x1420be4, 0x293b090};       // (record, trigger entry) -> event type
    constexpr Ver ModelOf = {0xbade58, 0xba8854};            // (actor) -> the model
    constexpr Ver BoneIndex = {0x1115664, 0x1bab10};         // (model, const char**) -> bone << 16 | unit, 0xffff = missing
    constexpr Ver LookActivate = {0x101ee28, 0x1bae4ac};      // (look IK arbiter, request)
    constexpr Ver LookDeactivate = {0x11b257c, 0x9694f8};    // (look IK arbiter, {controller, 1, mode})
    constexpr Ver LookUpdate = {0x1320db4, 0x1bae540};        // (look IK arbiter, request): moves the target of an active look
    constexpr Ver LookIkRunning = {0x69dae4, 0x29609e4};      // (look IK controller) -> bool
    constexpr Ver LookIkOn = {0x6a171c, 0x4e74cc};           // (look IK controller, 1)
    constexpr Ver LookIkTarget = {0x69d8b4, 0x2960938};       // (look IK controller, const float target[3]), kept at +0x20

    // actor messages
    constexpr Ver DeliverNormal = {0x12c1454, 0x2b774a8};     // Transceiver calc: receiver->vt+0x20 call, x0 receiver, x1 message
    constexpr Ver DeliverReply = {0x12c1510, 0x2b77950};      // Transceiver calc: receiver->vt+0x28 call, x0 receiver, x1 message
    constexpr Ver MessageSend = {0xba7464, 0x2b76c34};        // (transceiver, key {to, type, reply}, payload) -> serial, -1 for to -1
    constexpr Ver TransceiverHeap = {0x13247f8, 0x2b76da8};   // () -> the Transceiver module's frame heap (module+0x68); the argument is ignored
    constexpr Ver BlockAlloc = {0x9972b0, 0x3e1f70};         // (size, heap, unused) -> block from heap->vt+0x30 with align 8

    // nodes
    constexpr Ver NodeChild = {0x759d70, 0x283c0};            // (node, const char** name, required) -> child index, 0xff if none
    constexpr Ver NodeSwitch = {0x93d098, 0xcc4a30};           // (node, child index): leaves the current child, enters this one
    constexpr Ver NodeSwitchInlined = {0, 0xcc4a70};   // 1.4.3: the same switch inlined into NodeSwitch, past its checks
    constexpr Ver NodeSwitchTo = {0x93d138, 0x244be0};         // (node, child index, flag) the switch itself; the player's selectors call it directly
    constexpr uintptr_t NodeDefinition = 0x98;           // vt offset: (node) -> definition, child count byte at +0x94
    constexpr Ver NodeResult = {0x27e37f4, 0x22e84};          // (node) -> state >> 30, the default result (+0x78)
    constexpr Ver NodeSetup = {0x75b608, 0x2e0728};           // the default setup (+0xe8)
    constexpr Ver ExecuteVtable = {0x4427800, 0x3770628};       // ExecuteGenericDummyAction
    constexpr Ver SelectorVtable = {0x45b46b8, 0x38fdae8};      // SelectorU32
    constexpr Ver HoldVtable = {0x4381a08, 0x36c91b8};          // NodeBaseHold
    constexpr Ver TriggerVtable = {0x4381c70, 0x36c9420};       // NodeBaseTrigger
    constexpr Ver OperateVtable = {0x4381b40, 0x36c92f0};       // NodeBaseOperate
    constexpr Ver PulseAndVtable = {0x4382290, 0x36c9a40};      // OperateANDPulse
    constexpr Ver PulseOrVtable = {0x4382fb8, 0x36ca768};       // OperateORPulse
    constexpr Ver BindPointerIn = {0x801b18, 0x1bde1c};        // (node, &name, slot, 1, 0, 0)
    constexpr Ver BindPointerOut = {0x78aca8, 0x2ce50};       // (node, &name, slot, 1, 0)
    constexpr Ver BindImmediate[] = {{0x76e110, 0x27ee0}, {0x76dd60, 0xbebc}, {0x805190, 0x22900}, {0x7bbff8, 0x225e4}, {0xf69420, 0xae0010}};   // (node, &name, slot, 1, 0): bool, int, float, string, vec3 (def +0x20/+0x24)
    constexpr Ver ActorLinkVtable = {0x42d6478, 0x361dbf8};     // the 0x48-byte ActorLink of an output
    constexpr Ver LinkClear = {0x9de880, 0x1aff9c};            // (link)
    constexpr Ver PointerPublish = {0x129aa24, 0x224c05c};      // (&slot, value): writes the output's target

    // brain
    constexpr Ver BrainVerb = {0xfa6b78, 0xad9844};            // (bsa, verb, force, unused)
    constexpr Ver ActionVerb = {0xa29340, 0x50ad74};           // (bsa, request[0x60], 1)
    constexpr uint32_t BsaComponent = 20;                // kc_component index of BSARef (0x158)

    // blackboard
    // (queue, index, const value*); the queue is board+0x990 and writes need board+0x980 bit 2
    constexpr Ver BbBoolIndex = {0x1206f38, 0xb9f3dc}, BbBoolPush = {0x157ac24, 0x1b1b670};
    constexpr Ver BbS32Index = {0x1742740, 0xce0858}, BbS32Push = {0x18e211c, 0x1f1a3c0};
    constexpr Ver BbF32Index = {0x1334668, 0xd66b24}, BbF32Push = {0x1bc1834, 0x223b40c};
    constexpr Ver BbStringIndex = {0x14c2b8c, 0xd34164}, BbStringPush = {0x1bc23f8, 0x223bacc};
    constexpr Ver BbVec3Index = {0x106391c, 0xd228d8}, BbVec3Push = {0x1bc3304, 0x223c8b8};

    // logic
    constexpr Ver LogicBoolValue = {0x1193760, 0};     // (board, key) -> const bool* in the board's bool section, or NULL
    constexpr Ver LogicBoolIndex = {0x106ac08, 0x1992564};     // (board, key, 1, 0) -> index of the key in the board's bool section, or -1
    constexpr Ver LogicBoolSet = {0x16a06bc, 0};       // (board, key, const bool*): queues the write while the board is writable
    constexpr Ver LogicBoolQueue = {0x157ac24, 0x1b1b670};   // ([board+0x990], index, const bool*): LogicBoolSet's tail, 1.4.3 inlines the rest
    constexpr Ver LogicRunActor = {0x83ae08, 0x1951200};       // actor logic update, x0 = actor
    constexpr Ver LogicRunActorUpdate = {0x9dc7a8, 0x194fd7c}; // actor update, x0 = actor
    constexpr uintptr_t ActorUpdateInlined[2] = {0x2f9ae4, 0x2fb0ac};   // 1.4.3 runs the actor update (vt+0x198) inline behind its slot compare here

    // world
    constexpr Ver WorldMgr = {0x46cdf78, 0x3a83968};             // WorldMgr global (its value is the manager)
    constexpr Ver WorldRoot = {0x4728850, 0x3add550};     // terrain world global (value); the terrain manager is world+0x70
    constexpr Ver FieldRoot = {0x46b5f80, 0x3a6b2c0};            // global; +0x128 holds the field state: the locational light, the map field mask
    constexpr Ver MainFieldName = {0x373f3dd, 0x2cb07ba};        // "MainField"
    constexpr Ver SetClock = {0x110f958, 0xb6bff8};             // (request, immediate, day, seconds); request = WM+0x98
    constexpr Ver SetWeather = {0x1e0d604, 0x21d0798};           // (wm, weather, now)
    constexpr Ver WeatherQuery = {0x1f9f078, 0x1c2fd1c};         // (world info) -> weather
    constexpr Ver WmReady = {0x1333114, 0x21cd370};              // (wm) -> bool
    constexpr Ver BloodyMoonStart = {0x1f41774, 0x21cd650};      // (wm)
    constexpr Ver SetWind = {0x18fafc0, 0x21ce908};              // (wm, azimuth, elevation, speed), under the WM lock
    constexpr Ver LayerAt = {0xd23780, 0x401ad0};               // (pos, 1) -> 0 surface, 1 sky, 2 depths
    constexpr Ver FieldScene = {0x1669ed4, 0x2b7332c};           // (world, pos, 1, 0, 300.0f) -> scene
    constexpr Ver SceneGround = {0x7fe7c0, 0x5db4c0};           // (float* out, xz, scene, -1, 0, 1, 0) -> status
    constexpr Ver SceneCell = {0x7ff2a8, 0x1f7a80};             // (u32* cell, xz, scene, -1) -> status
    constexpr Ver TerrainLayerIndex = {0x1334ea8, 0x2ac87d0};    // (u32* out, scene, layer) -> bool
    constexpr Ver NamedScene = {0x1334bac, 0x2b7325c};           // (unused, const char* const* name) -> scene
    constexpr Ver SceneWater = {0xce8c94, 0x67ff00};            // (float out[2], xz, scene, -1, 0) -> status
    constexpr Ver GloomLevel = {0x17282b0, 0x1b3e32c};           // (condition component) -> level
    constexpr Ver ChemIgnite = {0xa070f4, 0x1b34a44};            // (chemical, kind, index)
    constexpr Ver ChemExtinguish = {0x9f64c0, 0xb2b804};        // (chemical, kind, index)
    constexpr Ver ChemDetonate = {0x158b304, 0x1b34b0c};         // (chemical, reason, -1, const float* nan)
    constexpr Ver ChemDry = {0x14c9d24, 0x1b35038};              // (chemical)
    constexpr Ver ChemStrike = {0x15694ec, 0x1b2f944};           // (chemical, 2, 0)
    constexpr Ver LightRequest = {0x189eb98, 0x1ed52d4};         // (light object, &request)
    constexpr Ver MiasmaCheck = {0x1565bf0, 0xe183f8};          // (condition word) -> byte pointer
    constexpr Ver MiasmaLevel = {0xadea54, 0x1c3060c};           // (world info) -> level
    constexpr Ver ReleaseRef = {0x8f323c, 0x2133b8};            // (&holder)
    constexpr Ver EnvPalette = {0x18f9fc0, 0x21ce3e0};           // (wm, palette, time table, speed, apply, priority)
    constexpr Ver LocationBanner = {0x159291c, 0x1fb77b4};       // (ui, name, needOpen, overrideCave, distSq)
    constexpr uintptr_t ActorComponent = 0x228;           // actor -> component
    constexpr uintptr_t ActorCondition = 0x1a8;           // component -> condition (gloom)
    constexpr uintptr_t ActorChemical = 0x180;            // component -> chemical
    constexpr uintptr_t ActorWorldInfo = 0x518;           // component -> world info
    constexpr uintptr_t WmClock = 0xd0;                   // WM+0xd0: clock object; vt+0x38 returns seconds of day
    constexpr uintptr_t ClockSecondsSlot = 0x38;          // clock vtable slot (HoldWmGetDateTime)
    constexpr uintptr_t WmClockRequest = 0x98;            // WM+0x98: clock request (SetClock, immediate, day, seconds)
    constexpr uintptr_t WmTimeScale = 0x2c04;             // WM+0x2c04: multiplier on the frame delta that drives the clock (1.0)

    // world places
    constexpr Ver SystemScene = {0x4728538, 0x3add238};       // global (value): the scene that holds the system array
    constexpr Ver SceneSystems = {0xcdc904, 0xaebdb4};       // (scene) -> the system array at +0x1e8, by thread
    constexpr uint32_t LocationSystem = 7;             // array index of the location manager (count >= 8)
    constexpr Ver LocationUi = {0x194d2b0, 0};        // (array entry) -> the location UI, dyncast or null
    constexpr Ver LocationName = {0x172f6b8, 0x1fb7758};      // (location UI) -> name record; the first word is the char*

    // render layers
    constexpr Ver Fog = {0x11e5cb0, 0x21cf028};                  // (wm, speed, density, y density, near, far)
    constexpr Ver LayerGlobal = {0x4726148, 0x3adade8};          // global (value); (value)+0x28 is the layer manager
    constexpr Ver LayerLookup = {0x7853a0, 0x2b3ede8};           // (manager, layer tag) -> layer object or null, takes manager+0x120
    constexpr Ver LayerTags = {0x4698f08, 0x3a4e380};            // layer tag table: u32 count at +0, u32 array pointer at +8
    constexpr Ver LayerTagsReady = {0x4698f18, 0x3a4e390};       // byte, acquire-loaded before the table is read

    // player
    constexpr Ver MainChooser = {0x217c41c, 0x32570};      // player AI chooser; x0 = the selector node it runs for
    constexpr Ver MainSelectorVtable = {0x45aa4b8, 0x38f3908};   // SelectorPlayerSchedulerMain
    constexpr Ver SpecialPowerVtable = {0x45ae918, 0x38f7d68};   // SelectorPlayerSpecialPower
    constexpr Ver StaminaAdd = {0x1202684, 0x1bd10f0};       // (player comp, float delta)
    constexpr Ver StaminaSet = {0x1f1fe58, 0x1cd9afc};       // (player comp + StaminaBlock, message)
    constexpr Ver WeaponComp = {0x13ab39c, 0x1951648};       // (actor) -> weapon component, holder + 0x508
    constexpr Ver BuffList = {0x6cb510, 0x5fe3b0};          // (weapon + 0x20, sret result)
    constexpr Ver BuffBit = {0x132c190, 0x1b0861c};          // (&object, bit) -> bool
    constexpr Ver BuffRef = {0x1d86a80, 0x194f7d4};          // (actor) -> buff ref, holder + 0x160
    constexpr Ver PlayerWarp = {0x14d5880, 0x1a45eb0};       // (actor, float m[12])
    constexpr Ver FlurryStart = {0x1d66cb4, 0x23f25e0};      // ExecutePlayerJustAvoidAttack enter (node)
    constexpr Ver FlurryEnd = {0x1d67774, 0x23f2d8c};        // ExecutePlayerJustAvoidAttack leave (node)
    constexpr Ver SlowMotion = {0x1725044, 0x1bd0ec0};       // (player comp, u32* reason, float scale, flag)
    constexpr Ver SlowMotionEnd = {0x1d2d91c, 0x1bd0ef0};    // (player comp)
    constexpr Ver SlowMotionIs = {0x1721abc, 0x1bd0044};     // (player comp, u32* reason) -> bool; the reason now running, once a start is taken up
    constexpr Ver RestartPos = {0x156d948, 0x1b0cb90};       // (&player slot) -> float[3]
    constexpr Ver RestartYaw = {0x156d97c, 0x1b0cbec};       // (&player slot) -> float yaw
    constexpr Ver Temperature = {0x6de6e4, 0x4f8d60};       // (actor) -> world info, holder + 0x518

    // abilities
    constexpr Ver Receiver = {0x11e5534, 0x194f69c};         // (actor) -> special power receiver, holder + 0x480
    constexpr Ver ReceiverGrabbed = {0xda69c0, 0xe19630};   // (&receiver slot) -> bool
    constexpr Ver ReceiverManipulated = {0x15e8a60, 0xe196c4};   // (&receiver slot) -> bool
    constexpr Ver ReceiverRewinding = {0x16f6210, 0x1b0ef0c};     // (&receiver slot) -> bool
    constexpr Ver ReceiverRewound = {0x635460, 0x42c054};   // (receiver) -> bool
    constexpr Ver BondCreate = {0x165175c, 0x1c05a98};       // (receiver, self id, other comp, float[12] matrix, param)
    constexpr Ver BondRemoveAll = {0x6670d4, 0x455e10};     // (receiver, 0, 0)
    constexpr Ver BondOtherOwner = {0x13c4628, 0x2af548c};   // (other actor) -> bond owner, same code as PhysicsComponent
    constexpr Ver BondSelfSlot = {0x656be0, 0x44bba4};      // (owner, id) -> slot
    constexpr Ver BondOtherSlot = {0x667454, 0x456d70};     // (owner, id) -> slot
    constexpr Ver BondCheck = {0xccb4d4, 0xa14d78};         // (slot, float* out)
    constexpr Ver BondMatrix = {0x3812d1c, 0x2d02858};       // 3x4 float matrix copied for each bond
    constexpr Ver AttachOn = {0x15d093c, 0x1b6f608};         // (equipment user, bool*, slot)
    constexpr Ver AttachOff = {0x6a9e30, 0x1b6f674};         // (equipment user, slot)
    constexpr Ver AttachStored = {0x6dfb60, 0x4fd20c};      // after the attach state 4 store (x19 attach comp, x20 actor)
    constexpr Ver CombinedSelf = {0x1411738, 0x1963454};     // (&actor ref) -> actor != 0 && combined self (0x6a5230)
    constexpr Ver ManipulatedWithFlag = {0x11b462c, 0x1c02990};   // (receiver) -> manipulation test, query flag set
    constexpr Ver ManipulatedNoFlag = {0x140942c, 0x1c02914};     // (receiver) -> manipulation test, query flag clear
    constexpr Ver AscendEnter = {0x1c560f0, 0x22ddac4};      // ExecuteEventPlayerCeilingClipper Calc enter (node)
    constexpr Ver AscendLeave = {0x1c56ecc, 0x22de728};      // the same node's leave (node)
    constexpr Ver IntegratorOf = {0x1cb88ac, 0};     // (holder + 0x328 of the linked actor) -> integrator
    constexpr Ver IntegratorFire = {0x1ecc29c, 0x1917724};   // (integrator)
    constexpr Ver IntegratorIgnore = {0x1ecc76c, 0x19177e8}; // (integrator)
    constexpr Ver SpecialPowerUser = {0x105495c, 0x1b9ce0}; // (actor) -> holder + 0x280 component
    constexpr Ver SetSpecialPowerUser = {0x1f2460c, 0x1b87b98};   // (component, bool)

    constexpr Ver EnergyOf = {0x13c2ab0, 0};         // (system manager) -> energy
    constexpr Ver EnergySet = {0x16fb454, 0x1cce82c};        // (energy + 0x18, message)
    constexpr Ver EnergyFill = {0x10abc18, 0x1fa4fec};       // (energy, kind)
    constexpr uintptr_t EnergyCapacity = 0xafd01d68;  // GameData float: battery capacity

    // story
    constexpr Ver EventRequestInit = {0x10229b0, 0xce1108};   // (request buffer), >= 0x1b00 bytes
    constexpr Ver EventQueue = {0x11f0700, 0xcac4cc};         // (event mgr, request) -> bool
    constexpr Ver EventMemberRequest = {0x1582448, 0x2b23940}; // (event member comp, request) -> bool, the member's own request
    constexpr Ver EventPlaying = {0xf14cdc, 0xd779e4};        // (event mgr, 1) -> bool while an event plays; (event mgr, 0) -> bool alive
    constexpr Ver EventSkipMark = {0x1081da0, 0xc0b9d4};      // (event, 1): accept the skip
    constexpr Ver EventLinkSet = {0xb7cb84, 0x14f334};        // (request link, actor, 0)
    constexpr Ver EventArgSet = {0xcdd1f8, 0xaf2648};         // (request, const char** name, const char** value): text argument, cursor +0x10
    constexpr Ver EventArgVec3Set = {0x158b520, 0x224d94};    // (request, index, const char** name, const float v[3]); 1.4.3 takes no index, using the cursor
    constexpr Ver CameraLinkTable = {0xd17aec, 0x5b7f50};     // (camera owner, id) -> link of camera id 0..31
    constexpr Ver CameraLinkOwner = {0x4722be0, 0x3ad7710};    // global: the camera link owner
    constexpr Ver CameraMgr = {0x4698b88, 0x3a4dfc0};          // global: the camera manager
    constexpr Ver ScreenFind = {0x1277804, 0xc9aac4};         // (screen mgr, hash) -> screen, NULL unless it is of the lookup's kind
    constexpr Ver ListPush = {0xd40300, 0x4f0eb0};            // (screen + 0xb0 list, entry) queue a screen entry
    constexpr Ver TitleWindow = {0x1e9662c, 0x2510900};        // (screen mgr, title hash) -> the title logo window or NULL
    constexpr Ver TitleShow = {0x1edca50, 0x214c4c4};          // (window, const TitleParams*)
    constexpr Ver TitleHide = {0x1e96694, 0x214c514};          // (window, const TitleParams*)
    constexpr Ver FadeSet = {0x11ba544, 0xc9ac00};            // (fade, int value, type, flag) sets the fade colour and amount
    constexpr Ver FadeFrame = {0x11ba4cc, 0xc9ab88};          // (fade, float frame) sets the fade animation's frame
    constexpr Ver TextMgr = {0x471acc8, 0x3acf7e8};            // global: the message manager
    constexpr Ver TextLookup = {0xd7af44, 0xb3e3c0};          // (msg mgr, result, const char** file, const char** label) -> 0 when found
    constexpr Ver TextLanguage = {0x1063f20, 0xce7114};       // () -> language id
    constexpr Ver DialogMgr = {0x46cc0e8, 0x3a81ae8};          // global: the message dialog manager
    constexpr Ver DialogEndOption = {0x1e4376c, 0x20d3148};    // (IsEndDialogOptionAuto, EndDialogOption) -> dialog end code
    constexpr Ver DialogOpen = {0x1a85d84, 0x20d1dc4};         // (dialog mgr, &file, &label, actor, end, choices, 0, speaker, 0, 0)
    constexpr Ver DialogChoice = {0x1a86b80, 0x20d26f0};       // (dialog mgr) -> last choice number
    constexpr Ver DialogPreviousChoice = {0x1a86f24, 0x20d2a80}; // (dialog mgr) -> the pick QueryPreviousMessageDialogChoiceNo reads
    constexpr Ver DialogScreen = {0x1a85cbc, 0x20d1c00};       // (screen mgr) -> the message dialog screen, NULL until loaded
    constexpr Ver DialogClosed = {0x1148c70, 0xcd3a2c};       // () -> bool, the dialog screen has closed
    constexpr Ver DialogClose = {0x13e3b9c, 0x20d2a2c};        // (dialog mgr) closes the dialog screen
    constexpr Ver TipsOpen = {0x11b83d4, 0x207ea50};           // (UI mgr + 0x5b0, type) -> bool
    constexpr Ver SimpleInfoOpen = {0xa13db0, 0x20c7e10};      // (UI mgr + 0x5c8, type, const char**, const char**)
    constexpr Ver BalloonInit = {0x1cf8d24, 0x206fd20};        // (record) the balloon record's constructor
    constexpr Ver BalloonSet = {0x1a3e1ac, 0x2070170};         // (record, actor, text result, flag, flag, flag, float display frame)
    constexpr Ver GetWindow = {0x1d03940, 0x2392ffc};          // (window list owner, index) window open
    constexpr Ver PauseTable = {0x4728688, 0x3add388};         // global: the pause table
    constexpr Ver PauseAdd = {0x102361c, 0x9a8a7c};           // (hash) -> bool, first holder
    constexpr Ver PauseRelease = {0xf48498, 0x10a9184};        // (hash)
    constexpr Ver ChallengeMgr = {0x46a4848, 0x3a59c40};       // global: the quest manager
    constexpr Ver QuestFind = {0x6c020c, 0xd7405c};           // (mgr, Challenge** out, name hash) -> bool
    constexpr Ver QuestSetStep = {0x14d3c24, 0x1a43d9c};       // (mgr, quest hash, step hash, ignore, 1, 0)
    constexpr Ver QuestStepFind = {0x14d3128, 0x1a42f9c};      // (quest entry + 0x18, step hash) -> the step, NULL if the quest has none
    constexpr Ver QuestStepWrite = {0x14d2fe8, 0x1a432d4};     // (entry, complete, step hash, ignore, 1)
    constexpr Ver DeathGate = {0x1202780, 0xbb0290};          // (player actor) state gate before the game-over request
    constexpr Ver SceneName = {0x1435a40, 0x1995210};          // (sead string) -> bool
    constexpr Ver ShrineNameQuery = {0x1f96e90, 0x25e1620};    // (node: +0x20 sead string, +0x28 capacity) writes the small dungeon name
    constexpr Ver BancSwitch = {0x116b864, 0xc85828};         // the banc change entry

    // save calls
    constexpr Ver SaveMgr = {0x46cbcf8, 0x3a816d8};            // global: the save manager
    constexpr Ver SaveSlot = {0x173028c, 0x20c5254};           // (save mgr) -> latest slot, -1 none
    constexpr Ver SaveTo = {0x172f358, 0x1f8ee48};             // (autosave system, slot)
    constexpr Ver SystemAt = {0x1139bc0, 0};           // (system scene, index) -> system object
    constexpr uintptr_t AutoSaveSystem = 0xa;           // the AutoSaveMgr's system index
    constexpr Ver AutoSave = {0x103e84c, 0x1f8ed24};           // (AutoSaveMgr, kind)
    constexpr uintptr_t GameDataResetPending = 0xcb8;   // GameDataMgr field: reset type bits

    // map
    constexpr Ver MapScreenFind = {0x1085a18, 0xcde80c};      // (screen mgr, hash) -> screen, NULL unless it is of the map screen's kind
    constexpr Ver MapShow = {0x1afc5ec, 0x215c8a0};            // (map screen, const float center[3], zoom, icon, navi, challenge)
    constexpr Ver MapIconInit = {0x1da5540, 0x2086610};        // (record at icon + 0x20) the map icon record's init
    constexpr Ver MapRevealDepths = {0x1f0363c, 0x1ee3984};    // (field mask) sets the depths bit at +0x3680
    constexpr Ver MapRevealClear = {0x103de88, 0xb54c14};     // (field mask) clears the flag at +0x353c
    constexpr Ver MapRevealRest = {0x103dea4, 0xb54c30};      // (field mask) the rest of the reveal-all step

    // progress
    constexpr Ver LightrootOwner = {0x469d380, 0x3a52798};     // global: the object holding the CheckPoint list ref at +0x1f0
    constexpr Ver LightrootCount = {0xe5c320, 0x3d06d0};      // () -> open count over the CheckPoint list, -1 when the data is missing
    constexpr Ver BymlChild = {0x75aa4c, 0x5111a0};           // (node ref, child ref*, name) -> bool, named child of a BYML node
    constexpr Ver StructGetBoolRef = {0x92a3e4, 0x1b02f8};    // (mgr, bool* out, ref, hash) -> bool; the adventure log's got read
    constexpr Ver StructGetBoolElem = {0x6fe6b4, 0x9eee70};   // (mgr, bool* out, ref, hash) -> bool; a bool member or an array element of it
    constexpr Ver StructGetEnumElem = {0xf4bf20, 0x980288};   // (mgr, u32* out, ref, hash) -> bool; the enum member's value hash
    constexpr Ver KorokCounts = {0x1af8760, 0x3d1950};        // (out hidden, out carried) -> bool
    constexpr Ver AdventureRefresh = {0x1a3fe90, 0x2072f04};   // (adventure list screen, index, mode 0) refresh after an unlock

    // camera
    constexpr Ver CameraCopy = {0xa6ce94, 0x715d90};          // camera manager calc, before its copy to the render camera (x19 = manager component)
    constexpr Ver CameraModeStore = {0x1237024, 0xd85e74};    // switcher, after its mode store (x19 = node, w9 = mode)
    constexpr Ver ShakeRequest = {0x12eca68, 0x18b290c};       // (camera mgr, request) -> handle or -1
    constexpr Ver ShakeStop = {0x1ccd8b4, 0x18b2c30};          // (camera mgr, handle, fade)
    constexpr Ver InView = {0xa2cc0c, 0};              // (view, pos, radius) -> bool
    constexpr Ver CameraSetTarget = {0x1bd5ab8, 0x224c91c};    // ExecuteCameraSetTarget body (node)
    constexpr Ver CameraNearFar = {0x289ef18, 0x224d2c0};      // SetTargetNearFar update (node)
    constexpr Ver CameraDof = {0x1bd5214, 0x224c4b0};          // SetDof update (node)
    constexpr Ver CameraCoCDof = {0x1bd4e44, 0x224c2fc};       // SetCoCDof update (node)
    constexpr Ver CameraMoveToTarget = {0x1bd3e30, 0x224b2c0}; // MoveToTargetPos update (node)
    constexpr Ver CameraProjNode = {0x125281c, 0xb43f20};     // default projection update (GameCamera), reads the block
    constexpr Ver CameraProjGate = {0x4633830, 0x3964028};     // GOT: the guard byte of the projection block's gate (0x46a6078)
    constexpr Ver CameraProjKey = {0x4633838, 0x3964020};      // GOT: the gate key (0x46a6070)
    constexpr Ver DegreesToRadians = {0x3811e28, 0x2d02604};   // float pi / 180
    constexpr Ver CameraParams = {0x10b6c20, 0};       // (camera parameter object) -> its Params map
    constexpr Ver CameraParamFind = {0x6d5c30, 0x51d250};     // (Params map, const char** name) -> entry, NULL when missing
    constexpr Ver CameraParamBlock = {0xe718b8, 0x189b4e8};    // (chase entry) -> its own block or the one it inherits; Fovy (degrees) first
    constexpr Ver UiWorldToScreen = {0xd3b0e0, 0x6dfbc0};     // lock-on marker projection (out[2], pos[3], out depth or NULL) -> bool, layout units
}
