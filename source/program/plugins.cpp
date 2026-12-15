#include <atomic>

#include "core.hpp"

namespace kc {
const kc_plugin core = {"KorokCore"};

namespace {
    constexpr size_t MaxPlugins = 16, MaxCallbacks = 32;

    constinit kc_plugin plugins[MaxPlugins];
    constinit size_t pluginCount;
    constinit bool closed;

    constinit Callbacks<kc_fn, MaxCallbacks> init;
    constinit Callbacks<kc_module_fn, MaxCallbacks> moduleReady;
    constinit Callbacks<kc_fn, MaxCallbacks> frame;

    constinit std::atomic<uint64_t> frames;

    template <typename List, typename Fn> int On(const kc_plugin* p, List& list, int order, Fn fn, void* user) {
        if (!p || !fn) return KC_EARGS;
        if (closed) return KC_ECLOSED;
        return list.Add(order, fn, user);
    }
}

bool Closed() { return closed; }
void Close() { closed = true; }

void RunInit() { init.Run(); }
void RunModuleReady(uint32_t index) { moduleReady.Run(index); }

void RunFrame() {
    frames.fetch_add(1, std::memory_order_relaxed);
    frame.Run();
}
}

kc_plugin* kc_register(const char* name, uint32_t version) {
    if (!name || version > KC_VERSION || kc::closed || kc::pluginCount == kc::MaxPlugins) return nullptr;
    kc_plugin* p = &kc::plugins[kc::pluginCount++];
    p->name = name;
    return p;
}

int kc_on_init(kc_plugin* p, kc_fn fn, void* user) { return kc::On(p, kc::init, 0, fn, user); }
int kc_on_module(kc_plugin* p, kc_module_fn fn, void* user) { return kc::On(p, kc::moduleReady, 0, fn, user); }
int kc_on_frame(kc_plugin* p, int order, kc_fn fn, void* user) { return kc::On(p, kc::frame, order, fn, user); }

uint64_t kc_frame(void) { return kc::frames.load(std::memory_order_relaxed); }
