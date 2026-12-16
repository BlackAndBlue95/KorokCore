#include <cstring>

#include "core.hpp"
#include <lib/util/sys/modules.hpp>

namespace kc {
namespace {
    // the build-id note: namesz 4, descsz 20, type 3 (NT_GNU_BUILD_ID), name "GNU"
    constexpr uint32_t NoteNameSize = 4, NoteDescSize = 0x14, NoteBuildId = 3;

    constinit bool armable;
    constinit uint64_t found;

    bool FindBuildId(uint8_t (&id)[NoteDescSize]) {
        const exl::util::Range& rodata = exl::util::GetMainModuleInfo().m_Rodata;
        for (uintptr_t p = rodata.m_Start; p + 16 + NoteDescSize <= rodata.GetEnd(); p += 4) {
            const uint32_t* w = reinterpret_cast<const uint32_t*>(p);
            if (w[0] != NoteNameSize || w[1] != NoteDescSize || w[2] != NoteBuildId) continue;
            if (memcmp(reinterpret_cast<const char*>(p + 12), "GNU", NoteNameSize) != 0) continue;
            memcpy(id, reinterpret_cast<const void*>(p + 16), NoteDescSize);
            return true;
        }
        return false;
    }
}

void StartVersion() {
    uint8_t id[NoteDescSize];
    if (!FindBuildId(id)) {
        kc_log("korokcore: the game's build id note was not found; nothing is armed");
        return;
    }
    memcpy(&found, id, sizeof(found));
    armable = memcmp(id, game::BuildId, sizeof(game::BuildId)) == 0;
    kc_log("korokcore: game build %02x%02x%02x%02x%02x%02x%02x%02x%s", id[0], id[1], id[2], id[3], id[4], id[5], id[6], id[7],
           armable ? "" : " (not TotK 1.2.1; nothing is armed)");
}

bool BuildOk() { return armable; }
}

uint64_t kc_game_build(void) { return kc::found; }
