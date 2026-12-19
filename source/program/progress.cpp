#include <cstring>

#include "core.hpp"
#include "hash.hpp"

namespace kc {
namespace {
    // the game's reference to a BYML node or a GameData struct: entry, element index, array flag
    struct Node {
        void* entry;
        int32_t index;
        uint8_t array;
        uint8_t pad[3];
    };

    constexpr uintptr_t LightrootList = 0x1f0;   // the CheckPoint list ref inside the Lightroot owner

    // a BYML array or dictionary's element count: the 24 bits after the type byte of its header
    int32_t ContainerCount(const Node& n) {
        const uint8_t type = n.array;
        if (type != 0xc0 && type != 0xc1 && type != 0xc4 && type != 0xc8 && (type & 0xe0) != 0x20) return 0;
        const uint8_t* file = static_cast<const uint8_t*>(n.entry);
        uint32_t header;
        memcpy(&header, file + uint32_t(n.index), sizeof(header));
        if (file[0] == 'B' && file[1] == 'Y') return int32_t(__builtin_bswap32(header) & 0xffffff);
        return int32_t(header >> 8);
    }

    // the adventure list the UI manager holds, and the log entries on its screen
    constexpr game::Ver AdventureList = {0x588, 0x5d0};
    constexpr uintptr_t AdventureScreen = 0x18;
    constexpr uintptr_t AdventureCount = 0x80, AdventureEntries = 0x88;
    constexpr size_t AdventureEntrySize = 0xf8;
    constexpr uintptr_t EntryOpenCondition = 0x4;   // int32: OpenCondition
    constexpr uintptr_t EntryStem = 0x8;            // char*: the EventSetting base name
    constexpr uintptr_t EntryStemLength = 0x10;     // int32: stem length including the NUL
    constexpr uintptr_t EntryDragonHash = 0xe8;     // uint32: hash of "DragonTears%02d" for a dragon memory
    constexpr uintptr_t EntryIsDragonMemory = 0xec;
    constexpr int32_t OpenConditionSkip = 12;       // the game's got check skips entries with this OpenCondition
    constexpr int32_t TearCount = 12;
    constexpr int32_t MaxStem = 127;

    // the adventure memories' GameData struct: one Bool member per entry, named by the entry's stem
    constexpr uint32_t AdventureMemoryStruct = 0x9996d238;

    // the EventSetting base names of UI/AdventureMemorySetTable, in array order
    constexpr const char* AdventureMembers[] = {
        "Dm_OT_0015_PreRender",
        "DmT_OP_GanonWakeUp_PreRender_Memory",
        "DmT_ZE_Meet_PreRender",
        "Dm_ZE_0004_PreRender",
        "Dm_ZE_0006_PreRender",
        "DmT_ZE_Molduga_PreRender",
        "DmT_ZE_LieServant_PreRender",
        "Dm_ZE_0005_PreRender",
        "DmT_ZE_QueenDead_PreRender",
        "DmT_ZE_Birth_PreRender",
        "Dm_BZ_0005_PreRender",
        "Dm_ZE_0007_PreRender",
        "Dm_ZE_0008_PreRender",
        "Dm_ZN_0033_PreRender",
        "Dm_ZE_0010_PreRender",
        "Dm_ZN_0039_PreRender",
        "Dm_ZE_0011_PreRender",
        "Dm_SK_0003_PreRender",
    };
    constexpr int32_t AdventureMemories = sizeof AdventureMembers / sizeof *AdventureMembers;

    // the AutoBuilder struct: one Draft member, whose Content array holds a struct per slot
    constexpr uint32_t AutoBuilderStruct = Hash("AutoBuilder"), AutoBuilderDraft = Hash("Draft"), DraftSlots = Hash("Content");
    constexpr uint32_t DraftKind = 0xe5b21993;   // Draft's enum member: the draft kind
    constexpr uint32_t SlotIndex = Hash("Index"), SlotValid = Hash("IsValid"), SlotFavorite = Hash("IsFavorite");

    constexpr int32_t KindNone = -1;
    constexpr int32_t KindFavorite = 0;
    constexpr int32_t KindReadyMade = 1;
    constexpr int32_t KindLog = 2;

    // the adventure log's screen, NULL when the UI has none
    void* AdventureLog() {
        void* ui = Global(game::UiMgr);
        void* list = ui ? Field<void*>(ui, AdventureList) : nullptr;
        return list ? Field<void*>(list, AdventureScreen) : nullptr;
    }

    // the name the game hashes for an entry: the stem, cut at the byte before its stored length
    bool EntryHash(void* entry, uint32_t* hash) {
        const char* stem = Field<const char*>(entry, EntryStem);
        const int32_t length = Field<int32_t>(entry, EntryStemLength);
        if (!stem || length < 1 || length > MaxStem + 1) return false;
        char name[MaxStem + 1] = {};
        for (int32_t i = 0; i < length - 1 && stem[i]; i++) name[i] = stem[i];
        *hash = Hash(name);
        return true;
    }

    // the tear index whose "DragonTears%02d" name hashes to hash, 0 when none does
    int32_t TearIndex(uint32_t hash) {
        for (int32_t index = 1; index <= TearCount; index++) {
            char name[] = "DragonTears00";
            name[11] = char('0' + index / 10);
            name[12] = char('0' + index % 10);
            if (Hash(name) == hash) return index;
        }
        return 0;
    }

    // the draft's kind: the Enum member's value (Favorite, ReadyMadeDraft or Log), KindNone for any other value
    int32_t DraftKindOf(void* mgr, Node* draft) {
        uint32_t value = 0;
        if (!(At<uint32_t (*)(void*, uint32_t*, Node*, uint32_t)>(game::StructGetEnumElem)(mgr, &value, draft, DraftKind) & 1)) return KindNone;
        switch (value) {
        case Hash("Favorite"): return KindFavorite;
        case Hash("ReadyMadeDraft"): return KindReadyMade;
        case Hash("Log"): return KindLog;
        }
        return KindNone;
    }
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

bool kc_lightroot_count(int32_t* opened, int32_t* total) {
    if (!opened || !total) return false;
    char* owner = static_cast<char*>(kc::Global(game::LightrootOwner));
    if (!owner) return false;
    const int32_t open = At<int32_t (*)()>(game::LightrootCount)();
    if (open < 0) return false;
    kc::Node list = {};
    if (!(At<uint32_t (*)(void*, kc::Node*, const char*)>(game::BymlChild)(owner + kc::LightrootList, &list, "CheckPoint") & 1)) return false;
    *opened = open;
    *total = kc::ContainerCount(list);
    return true;
}

bool kc_tear_count(int32_t* count) {
    if (!count) return false;
    void* gd = kc::Global(game::GameDataMgr);
    void* log = kc::AdventureLog();
    if (!gd || !log) return false;
    kc::Node ref = {};
    if (!(At<uint32_t (*)(void*, kc::Node*, uint32_t)>(game::StructFind)(gd, &ref, kc::AdventureMemoryStruct) & 1)) return false;

    const int32_t n = Field<int32_t>(log, kc::AdventureCount);
    char* entries = Field<char*>(log, kc::AdventureEntries);
    uint32_t have = 0;
    for (int32_t i = 0; i < n; i++) {
        void* entry = entries + size_t(i) * kc::AdventureEntrySize;
        if (Field<int32_t>(entry, kc::EntryOpenCondition) == kc::OpenConditionSkip) continue;
        if (!Field<bool>(entry, kc::EntryIsDragonMemory)) continue;
        const int32_t index = kc::TearIndex(Field<uint32_t>(entry, kc::EntryDragonHash));
        if (!index) continue;
        uint32_t hash = 0;
        if (!kc::EntryHash(entry, &hash)) return false;
        bool got = false;
        const bool found = At<uint32_t (*)(void*, bool*, kc::Node*, uint32_t)>(game::StructGetBoolRef)(gd, &got, &ref, hash) & 1;
        if (found && got) have |= 1u << (index - 1);
    }
    *count = __builtin_popcount(have);
    return true;
}

bool kc_korok_counts(uint32_t* hidden, uint32_t* carried) {
    if (!hidden || !carried) return false;
    // 1.4.3 adds two optional outputs and a kind filter, -1 for all
    if (game::build == game::Build::V143)
        return At<uint32_t (*)(uint32_t*, uint32_t*, void*, void*, int32_t)>(game::KorokCounts)(hidden, carried, nullptr, nullptr, -1) & 1;
    return At<uint32_t (*)(uint32_t*, uint32_t*)>(game::KorokCounts)(hidden, carried) & 1;
}

bool kc_adventure_unlock(int32_t index) {
    if (index < 0 || index >= kc::AdventureMemories) return false;
    if (!kc_flag_struct_set_bool(kc::AdventureMemoryStruct, kc_flag_hash(kc::AdventureMembers[index]), true)) return false;
    if (void* screen = kc::AdventureLog()) At<void (*)(void*, int32_t, uint32_t)>(game::AdventureRefresh)(screen, index, 0);
    return true;
}

bool kc_autobuild_drafts(kc_autobuild_fn fn, void* user) {
    void* mgr = kc::Global(game::GameDataMgr);
    if (!fn || !mgr) return false;
    kc::Node autobuild = {}, draft = {};
    if (!(At<uint32_t (*)(void*, kc::Node*, uint32_t)>(game::StructFind)(mgr, &autobuild, kc::AutoBuilderStruct) & 1)) return false;
    if (!(At<uint32_t (*)(void*, kc::Node*, kc::Node*, uint32_t)>(game::StructChild)(mgr, &draft, &autobuild, kc::AutoBuilderDraft) & 1)) return false;
    int32_t slots = 0;
    if (!(At<uint32_t (*)(void*, int32_t*, kc::Node*, uint32_t)>(game::StructMemberCount)(mgr, &slots, &draft, kc::DraftSlots) & 1)) return false;

    const int32_t kind = kc::DraftKindOf(mgr, &draft);
    for (int32_t i = 0; i < slots; i++) {
        kc::Node slot = {};
        if (!(At<uint32_t (*)(void*, kc::Node*, kc::Node*, uint32_t, int32_t)>(game::StructElement)(mgr, &slot, &draft, kc::DraftSlots, i) & 1)) continue;
        int32_t index = -1;
        if (!(At<uint32_t (*)(void*, int32_t*, kc::Node*, uint32_t)>(game::StructGetInt)(mgr, &index, &slot, kc::SlotIndex) & 1) || index < 0) continue;
        bool valid = false;
        if (!(At<uint32_t (*)(void*, bool*, kc::Node*, uint32_t)>(game::StructGetBoolElem)(mgr, &valid, &slot, kc::SlotValid) & 1) || !valid) continue;
        bool favorite = false;
        At<uint32_t (*)(void*, bool*, kc::Node*, uint32_t)>(game::StructGetBoolElem)(mgr, &favorite, &slot, kc::SlotFavorite);
        fn(i, index, favorite, kind, user);
    }
    return true;
}
