#include <atomic>

#include "core.hpp"
#include "lib/util/sys/modules.hpp"

namespace kc {
const kc_plugin core = {"KorokCore"};

namespace {
    constinit kc_plugin plugins[MaxPlugins];
    constinit size_t pluginCount;
    constinit bool closed;
    constinit const char* starting;

    constinit Callbacks<kc_fn> init;
    constinit Callbacks<kc_module_fn> moduleReady;
    constinit Callbacks<kc_fn> frame;
    constinit Callbacks<kc_player_fn> player;
    constinit Callbacks<kc_camera_fn> camera;
    constinit Callbacks<kc_step_fn> actorStep;

    constinit std::atomic<uint64_t> frames, steps;
    constinit std::atomic<double> seconds;
    constinit std::atomic<float> stepDelta;

    void PlayerStep(kc_regs* r, void*) {
        const float d = kc_delta();
        stepDelta.store(d, std::memory_order_relaxed);
        seconds.store(seconds.load(std::memory_order_relaxed) + d / 30.0, std::memory_order_relaxed);
        steps.fetch_add(1, std::memory_order_relaxed);
        const kc_player p = {reinterpret_cast<void*>(r->x[21]), reinterpret_cast<void*>(r->x[19]), reinterpret_cast<void*>(r->x[20]), reinterpret_cast<void*>(r->x[25])};
        SeenPlayer(p.actor);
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
}

bool Closed() { return closed; }
void Close() {
    if (closed) return;
    closed = true;
    CloseSettings();
    kc_log("korokcore %d: %zu plugin%s", KC_VERSION, pluginCount, pluginCount == 1 ? "" : "s");
    for (size_t i = 0; i < pluginCount; i++) {
        size_t n[3];
        CountHooks(&plugins[i], n);
        kc_log("korokcore: %s, %zu function, %zu inline and %zu branch hooks", plugins[i].name, n[0], n[1], n[2]);
    }
    size_t n[3], of[3];
    CountSites(n, of);
    kc_log("korokcore: hooked sites %zu/%zu function, %zu/%zu inline, %zu/%zu branch", n[0], of[0], n[1], of[1], n[2], of[2]);
    size_t bytes, blocks;
    CountKept(bytes, blocks);
    kc_log("korokcore: %zu KB of code and data, %zu bytes of registrations in %zu block%s", exl::util::GetSelfModuleInfo().m_Total.m_Size >> 10,
           bytes, blocks, blocks == 1 ? "" : "s");
}

void StartSites() {
    AddInline(&core, game::PlayerStep, CoreOrder, PlayerStep, nullptr);
}

void RunInit() { init.Run(); }
void RunModuleReady(uint32_t index) { moduleReady.Run(index); }

void PluginsFrom(const char* file) { starting = file; }

void RunFrame() {
    frames.fetch_add(1, std::memory_order_relaxed);
    TickWorldFlags();
    RunTasks();
    frame.Run();
}
}

kc_plugin* kc_register(const char* name, uint32_t version) {
    if (!name || version > KC_VERSION || kc::closed || kc::pluginCount == kc::MaxPlugins) return nullptr;
    kc_plugin* p = &kc::plugins[kc::pluginCount];
    *p = {name, static_cast<uint32_t>(kc::pluginCount++), kc::starting};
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
    return kc::On(p, kc::actorStep, order, fn, user, kc::game::ActorStep, reinterpret_cast<void*>(kc::ActorStep), reinterpret_cast<void**>(&kc::ActorStepNext));
}

uint64_t kc_frame(void) { return kc::frames.load(std::memory_order_relaxed); }
uint64_t kc_step(void) { return kc::steps.load(std::memory_order_relaxed); }
double kc_time(void) { return kc::seconds.load(std::memory_order_relaxed); }
float kc_step_delta(void) { return kc::stepDelta.load(std::memory_order_relaxed); }
