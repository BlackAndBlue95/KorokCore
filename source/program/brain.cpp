#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t RequestSize = 0x60;
    constexpr uint32_t QuietNaN = 0x7fc00000;

    void* Bsa(void* actor) {
        return actor ? kc_component(actor, game::BsaComponent) : nullptr;
    }
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

bool kc_brain_verb(void* actor, int32_t verb, bool force) {
    void* bsa = kc::Bsa(actor);
    if (!bsa) return false;
    At<void (*)(void*, uint32_t, bool, void*)>(game::BrainVerb)(bsa, uint32_t(verb), force, nullptr);
    return true;
}

bool kc_action_verb(void* actor, int32_t slot, int32_t verb) {
    void* bsa = kc::Bsa(actor);
    if (!bsa) return false;
    // the layout the game's own action-verb node fills (0x60 bytes); the unset words are zero
    unsigned char request[kc::RequestSize];
    memset(request, 0, sizeof(request));
    Field<uint32_t>(request, 0x0) = kc::QuietNaN;
    Field<uint32_t>(request, 0xc) = kc::QuietNaN;
    Field<uint32_t>(request, 0x18) = kc::QuietNaN;
    Field<uint32_t>(request, 0x24) = 4;
    Field<uint32_t>(request, 0x28) = 0x11c;
    Field<uint32_t>(request, 0x2c) = kc::QuietNaN;
    Field<uint32_t>(request, 0x30) = kc::QuietNaN;
    Field<uint32_t>(request, 0x34) = 0x12;
    Field<int32_t>(request, 0x48) = slot;
    Field<int32_t>(request, 0x4c) = verb;
    At<void (*)(void*, const void*, uint32_t)>(game::ActionVerb)(bsa, request, 1);
    return true;
}
