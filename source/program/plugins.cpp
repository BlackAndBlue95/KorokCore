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
    constinit Callbacks<kc_player_fn, MaxCallbacks> player;
    constinit Callbacks<kc_camera_fn, MaxCallbacks> camera;
    constinit Callbacks<kc_step_fn, MaxCallbacks> actorStep;

    constinit std::atomic<uint64_t> frames, steps;
    constinit std::atomic<double> seconds;
    constinit std::atomic<float> stepDelta;

    void PlayerStep(kc_regs* r, void*) {
        const float d = kc_delta();
        stepDelta.store(d, std::memory_order_relaxed);
        seconds.store(seconds.load(std::memory_order_relaxed) + d / 30.0, std::memory_order_relaxed);
        steps.fetch_add(1, std::memory_order_relaxed);
        const kc_player p = {reinterpret_cast<void*>(r->x[21]), reinterpret_cast<void*>(r->x[19]), reinterpret_cast<void*>(r->x[20]), reinterpret_cast<void*>(r->x[25])};
        player.Run(&p);
    }

    void CameraUpdate(kc_regs* r, void*) {
        camera.Run(reinterpret_cast<void*>(r->x[0]));
    }

    uint64_t (*ActorStepNext)(void*, void*);
    uint64_t ActorStep(void* comp, void* ctx) {
        const uint64_t r = ActorStepNext(comp, ctx);
        actorStep.Run(comp, ctx);
        return r;
    }

    template <typename List, typename Fn> int On(const kc_plugin* p, List& list, int order, Fn fn, void* user) {
        if (!p || !fn) return KC_EARGS;
        if (closed) return KC_ECLOSED;
        return list.Add(order, fn, user);
    }
}

bool Closed() { return closed; }
void Close() { closed = true; }

void StartSites() {
    AddInline(&core, game::PlayerStep, CoreOrder, PlayerStep, nullptr);
}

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
int kc_on_player(kc_plugin* p, int order, kc_player_fn fn, void* user) { return kc::On(p, kc::player, order, fn, user); }

// the camera and actor-step sites are hooked once something asks for them
int kc_on_camera(kc_plugin* p, int order, kc_camera_fn fn, void* user) {
    int r = kc::On(p, kc::camera, order, fn, user);
    if (r == KC_OK && kc::camera.count == 1 && (r = kc::AddInline(&kc::core, kc::game::CameraUpdate, kc::CoreOrder, kc::CameraUpdate, nullptr)) != KC_OK)
        kc::camera.count = 0;
    return r;
}

int kc_on_actor_step(kc_plugin* p, int order, kc_step_fn fn, void* user) {
    int r = kc::On(p, kc::actorStep, order, fn, user);
    if (r == KC_OK && kc::actorStep.count == 1 &&
        (r = kc::AddFunc(&kc::core, kc::game::ActorStep, kc::CoreOrder, reinterpret_cast<void*>(kc::ActorStep), reinterpret_cast<void**>(&kc::ActorStepNext))) != KC_OK)
        kc::actorStep.count = 0;
    return r;
}

uint64_t kc_frame(void) { return kc::frames.load(std::memory_order_relaxed); }
uint64_t kc_step(void) { return kc::steps.load(std::memory_order_relaxed); }
double kc_time(void) { return kc::seconds.load(std::memory_order_relaxed); }
float kc_step_delta(void) { return kc::stepDelta.load(std::memory_order_relaxed); }
