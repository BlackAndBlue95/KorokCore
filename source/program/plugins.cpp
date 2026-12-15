#include "core.hpp"

namespace kc {
const kc_plugin core = {"KorokCore"};

namespace {
    constexpr size_t MaxPlugins = 16;

    constinit kc_plugin plugins[MaxPlugins];
    constinit size_t pluginCount;
    constinit bool closed;
}

bool Closed() { return closed; }
void Close() { closed = true; }
}

kc_plugin* kc_register(const char* name, uint32_t version) {
    if (!name || version > KC_VERSION || kc::closed || kc::pluginCount == kc::MaxPlugins) return nullptr;
    kc_plugin* p = &kc::plugins[kc::pluginCount++];
    p->name = name;
    return p;
}
