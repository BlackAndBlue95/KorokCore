#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    // the camera manager component's view, which its calc writes and then copies to the render camera
    constexpr game::Ver ManagerEye = {0x820, 0x868}, ManagerAt = {0x82c, 0x874}, ManagerUp = {0x838, 0x880}, ManagerFovy = {0x844, 0x88c};
    constexpr uintptr_t ManagerRender = 0x38;
    // the render camera: eye and at doubles, up floats, fovy float (radians)
    constexpr uintptr_t RenderEye = 0x70, RenderAt = 0x98, RenderUp = 0xb0, RenderFovy = 0xc4;

    constexpr uintptr_t ModeField = 0x24;          // switcher node -> mode
    constexpr uintptr_t PlayerCameraComponent = 0x270;
    // the balance module's view, as the in-view test takes it; 1.4.3 tests inline: four planes, then the view matrix
    // (column vectors) at ViewMatrix and near and far at ViewNear
    constexpr game::Ver View = {0x42d8, 0x42e0};
    constexpr uintptr_t ViewMatrix = 0x100, ViewNear = 0x1c0;
    // the camera component of the actor that owns the camera nodes, and its parameter object, as the nodes' init finds
    // them (sub_10b6b50)
    constexpr uintptr_t NodeCameraComponent = 0x3b0;
    constexpr game::Ver CameraParamObject = {0xc40, 0xc88};
    // 1.4.3 inlines CameraParams: up the parents (weak link at ParamParent) to one that has its own map
    constexpr uintptr_t ParamOwn = 0xb0, ParamParent = 0x10, ParamMap = 0x38;

    // a stand-in node: the updates read their inputs through pointers from +0x20 on and reach the actor through two
    // links
    constexpr uintptr_t NodeStatus = 0x18, NodeInputs = 0x20, NodeLink = 0x8, OwnerActor = 0x1f8;
    constexpr uint32_t Failed = 0xc0000000;        // status bits the updates set on failure

    // the default projection block
    constexpr uintptr_t ProjOwner = 0x20, ProjBlock = 0x150;
    constexpr uintptr_t ProjFar = 0x34, ProjFovy = 0x38, ProjNear = 0x3c, ProjNearOn = 0x52, ProjFarOn = 0x53, ProjFovyOn = 0x54;

    // the field state's camera parameter manager, which the depth of field nodes write
    constexpr uintptr_t FieldState = 0x128, DofManagerField = 0x9d8;

    // the player's GameCamera component, or null
    void* PlayerCamera() {
        void* actor = kc_player_actor();
        void* comp = actor ? Field<void*>(actor, game::ActorComponent) : nullptr;
        return comp ? Field<void*>(comp, PlayerCameraComponent) : nullptr;
    }

    void* DofManager() {
        void* root = Global(game::FieldRoot);
        void* state = root ? Field<void*>(root, FieldState) : nullptr;
        return state ? Field<void*>(state, DofManagerField) : nullptr;
    }

    float Radians(float degrees) { return degrees * *At<float*>(game::DegreesToRadians); }
    float Degrees(float radians) { return radians / *At<float*>(game::DegreesToRadians); }

    struct Stand {
        alignas(8) char node[0x60];
        alignas(8) char link[0x20];
        alignas(8) char owner[0x200];
    };

    bool Stage(Stand& s) {
        void* actor = kc_player_actor();
        if (!actor) return false;
        memset(&s, 0, sizeof s);
        Field<void*>(s.node, NodeLink) = s.link;
        Field<void*>(s.link, NodeLink) = s.owner;
        Field<void*>(s.owner, OwnerActor) = actor;
        return true;
    }

    void Input(Stand& s, int i, const void* value) { Field<const void*>(s.node, NodeInputs + 8 * i) = value; }

    struct Vec {
        float v[3];
    };

    Vec Sub(const float a[3], const float b[3]) { return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}}; }
    float Dot(const Vec& a, const Vec& b) { return a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2]; }
    Vec Cross(const Vec& a, const Vec& b) {
        return {{a.v[1] * b.v[2] - a.v[2] * b.v[1], a.v[2] * b.v[0] - a.v[0] * b.v[2], a.v[0] * b.v[1] - a.v[1] * b.v[0]}};
    }
    Vec Normalize(const Vec& a) {
        const float n = std::sqrt(Dot(a, a));
        return n > 0 ? Vec{{a.v[0] / n, a.v[1] / n, a.v[2] / n}} : a;
    }

    // the pose a plugin holds; fovy in radians, as the game stores it
    struct Pose {
        bool on;
        float eye[3], target[3], up[3], fovy;
    };
    constinit Pose pose;

    // the camera manager component the render copy last ran on (x19 at the copy)
    constinit std::atomic<void*> manager{nullptr};

    // the manager's calc has written its view fields; a held pose replaces them before the copy to the render camera
    void ManagerCopy(kc_regs* r, void*) {
        void* comp = reinterpret_cast<void*>(r->x[19]);
        manager.store(comp, std::memory_order_relaxed);
        if (!pose.on) return;
        memcpy(&Field<float>(comp, ManagerEye), pose.eye, sizeof pose.eye);
        memcpy(&Field<float>(comp, ManagerAt), pose.target, sizeof pose.target);
        memcpy(&Field<float>(comp, ManagerUp), pose.up, sizeof pose.up);
        Field<float>(comp, ManagerFovy) = pose.fovy;
    }

    // the mode a plugin holds, and the frame it was last set on
    constinit std::atomic<int32_t> modeHeld{-1};
    constinit std::atomic<uint64_t> modeFrame{0};

    void ModeStore(kc_regs* r, void*) {
        const int32_t mode = modeHeld.load(std::memory_order_relaxed);
        if (mode < 0 || modeFrame.load(std::memory_order_relaxed) + 1 < kc_frame()) return;
        Field<int32_t>(reinterpret_cast<void*>(r->x[19]), ModeField) = mode;
        r->x[9] = static_cast<uint32_t>(mode);
    }

    constinit Callbacks<kc_camera_param_fn> moveParam;
    static_assert(offsetof(kc_camera_move, status) == 0x18 && offsetof(kc_camera_move, cache_a) == 0x24 && offsetof(kc_camera_move, cache_c) == 0x40);
    static_assert(offsetof(kc_camera_move, pos_vector_set_type) == 0x4c && offsetof(kc_camera_move, at_vector_set_type) == 0x50);
    static_assert(offsetof(kc_camera_move, at) == 0xf4 && offsetof(kc_camera_move, pos) == 0x100 && offsetof(kc_camera_move, cached_ref) == 0x10c);
    static_assert(offsetof(kc_camera_move, flag) == 0x130 && offsetof(kc_camera_move, actor1_name) == 0x138);
    static_assert(offsetof(kc_camera_move, ignore_pos_vector_ref_rot_port) == 0x180 && offsetof(kc_camera_move, at_vector_port) == 0x1b0);
    static_assert(offsetof(kc_camera_move, at_target_actor_out_port) == 0x1f8 && sizeof(kc_camera_move) == 0x200);

    uint64_t (*MoveNext)(void*);
    uint64_t MoveToTarget(void* node) {
        moveParam.Run(static_cast<kc_camera_move*>(node), 0);
        const uint64_t r = MoveNext(node);
        moveParam.Run(static_cast<kc_camera_move*>(node), 1);
        return r;
    }

    // the eye, target, up and fovy (radians) of the render camera the manager last copied, or false before it has run
    bool Frame(float eye[3], float target[3], float up[3], float* fovy) {
        void* comp = manager.load(std::memory_order_relaxed);
        void* render = comp ? Field<void*>(comp, ManagerRender) : nullptr;
        if (!render) return false;
        for (int i = 0; i < 3; i++) {
            eye[i] = static_cast<float>(Field<double>(render, RenderEye + 8 * i));
            target[i] = static_cast<float>(Field<double>(render, RenderAt + 8 * i));
            up[i] = Field<float>(render, RenderUp + 4 * i);
        }
        *fovy = Field<float>(render, RenderFovy);
        return true;
    }

    void* ParamsOf(void* object) {
        if (game::build != game::Build::V143) return At<void* (*)(void*)>(game::CameraParams)(object);
        while (!(Field<uint8_t>(object, ParamOwn) & 1)) {
            void* parent = Typed(At<void* (*)(void*)>(game::WeakTarget)(static_cast<char*>(object) + ParamParent), game::CameraParamKey);
            if (!parent) break;
            object = parent;
        }
        return static_cast<char*>(object) + ParamMap;
    }

    bool InView(const char* view, const float pos[3], float radius) {
        if (game::build != game::Build::V143) return At<uint32_t (*)(const void*, const float*, float)>(game::InView)(view, pos, radius) & 1;
        const float* m = reinterpret_cast<const float*>(view + ViewMatrix);
        float p[3];
        for (int i = 0; i < 3; i++) p[i] = fmaf(m[8 + i], pos[2], fmaf(m[4 + i], pos[1], m[i] * pos[0])) + m[12 + i];
        const float depth = -p[2];
        const float* range = reinterpret_cast<const float*>(view + ViewNear);
        if (range[0] - radius > depth || range[1] < depth - radius) return false;
        const float* plane = reinterpret_cast<const float*>(view);
        for (int i = 0; i < 4; i++, plane += 4)
            if (!(fmaf(plane[2], p[2], fmaf(plane[1], p[1], plane[0] * p[0])) - plane[3] < radius)) return false;
        return true;
    }
}

void StartCamera() {
    AddInline(&core, game::CameraCopy, CoreOrder, ManagerCopy, nullptr);
    AddInline(&core, game::CameraModeStore, CoreOrder, ModeStore, nullptr);
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

void* kc_camera_param(void* owner, const char* name) {
    void* comps = owner && name ? Field<void*>(owner, game::ActorComponent) : nullptr;
    void* camera = comps ? Field<void*>(comps, kc::NodeCameraComponent) : nullptr;
    void* object = camera ? Field<void*>(camera, kc::CameraParamObject) : nullptr;
    void* map = object ? kc::ParamsOf(object) : nullptr;
    return map ? At<void* (*)(void*, const char**)>(game::CameraParamFind)(map, &name) : nullptr;
}

float kc_camera_param_fovy(void* entry) {
    const float* block = entry ? At<const float* (*)(void*)>(game::CameraParamBlock)(entry) : nullptr;
    return block ? block[0] : 0.0f;
}

bool kc_camera(float eye[3], float target[3], float up[3], float* fovy) {
    float radians;
    if (!eye || !target || !up || !fovy || !kc::Frame(eye, target, up, &radians)) return false;
    *fovy = kc::Degrees(radians);
    return true;
}

bool kc_in_view(const float pos[3], float radius) {
    char* state = static_cast<char*>(kc::Global(game::BalanceModule));
    return state && pos && kc::InView(state + kc::View, pos, radius);
}

bool kc_world_to_ndc(const float pos[3], float aspect, float out[3]) {
    float eye[3], target[3], up[3], fovy;
    if (!pos || !out || !(aspect > 0) || !kc::Frame(eye, target, up, &fovy)) return false;
    const kc::Vec forward = kc::Normalize(kc::Sub(target, eye));
    const kc::Vec side = kc::Normalize(kc::Cross(forward, {{up[0], up[1], up[2]}}));
    const kc::Vec top = kc::Cross(side, forward);
    const kc::Vec d = kc::Sub(pos, eye);
    const float depth = kc::Dot(d, forward);
    if (!(depth > 0)) return false;
    const float tanHalf = std::tan(fovy * 0.5f);
    out[0] = kc::Dot(d, side) / (depth * tanHalf * aspect);
    out[1] = kc::Dot(d, top) / (depth * tanHalf);
    out[2] = depth;
    return true;
}

bool kc_world_to_screen(const float pos[3], float out[2]) {
    return pos && out && At<bool (*)(float*, const float*, float*)>(game::UiWorldToScreen)(out, pos, nullptr);
}

bool kc_camera_set(const float eye[3], const float target[3], const float up[3], float fovy) {
    if (!eye || !target || !up || !(fovy > 0)) return false;
    memcpy(kc::pose.eye, eye, sizeof kc::pose.eye);
    memcpy(kc::pose.target, target, sizeof kc::pose.target);
    memcpy(kc::pose.up, up, sizeof kc::pose.up);
    kc::pose.fovy = kc::Radians(fovy);
    kc::pose.on = true;
    return true;
}

void kc_camera_release(void) { kc::pose.on = false; }

bool kc_camera_mode(int32_t mode) {
    if (mode < 0) return false;
    kc::modeHeld.store(mode, std::memory_order_relaxed);
    kc::modeFrame.store(kc_frame(), std::memory_order_relaxed);
    return true;
}

int32_t kc_camera_shake(const kc_camera_shake_request* req) {
    void* manager = kc::Global(game::CameraMgr);
    if (!manager || !req) return -1;
    kc_camera_shake_request copy = *req;
    return At<int32_t (*)(void*, const kc_camera_shake_request*)>(game::ShakeRequest)(manager, &copy);
}

bool kc_camera_shake_stop(int32_t handle, float fade) {
    void* manager = kc::Global(game::CameraMgr);
    if (!manager || handle == -1) return false;
    At<void (*)(void*, int32_t, float)>(game::ShakeStop)(manager, handle, fade);
    return true;
}

bool kc_camera_target(const float eye[3], const float target[3], const float up[3], float fovy) {
    kc::Stand s;
    if (!eye || !target || !(fovy > 0) || !kc::Stage(s) || !kc::PlayerCamera()) return false;
    const float radians = kc::Radians(fovy);
    const uint8_t derive = up ? 0 : 1;
    kc::Input(s, 0, eye);
    kc::Input(s, 1, target);
    kc::Input(s, 2, up ? up : target);
    kc::Input(s, 3, &radians);
    kc::Input(s, 4, &derive);
    At<void (*)(void*)>(game::CameraSetTarget)(s.node);
    return true;
}

bool kc_camera_near_far(int32_t near_on, float near_dist, int32_t far_on, float far_dist) {
    kc::Stand s;
    if (!kc::Stage(s) || !kc::PlayerCamera()) return false;
    const uint8_t nearFlag = near_on != 0, farFlag = far_on != 0;
    kc::Input(s, 0, &nearFlag);
    kc::Input(s, 1, &near_dist);
    kc::Input(s, 2, &farFlag);
    kc::Input(s, 3, &far_dist);
    At<void (*)(void*)>(game::CameraNearFar)(s.node);
    return (Field<uint32_t>(s.node, kc::NodeStatus) & kc::Failed) == 0;
}

bool kc_camera_dof(const kc_camera_dof_params* p) {
    kc::Stand s;
    if (!p || !kc::Stage(s) || !kc::DofManager()) return false;
    const uint8_t nearFlag = p->near, finalFlag = p->final_blur, primaryFlag = p->primary_apply;
    kc::Input(s, 0, &p->distance);
    kc::Input(s, 1, &p->f_number);
    kc::Input(s, 2, &p->blur);
    kc::Input(s, 3, &p->requester);
    kc::Input(s, 4, &nearFlag);
    kc::Input(s, 5, &finalFlag);
    kc::Input(s, 6, &primaryFlag);
    At<void (*)(void*)>(game::CameraDof)(s.node);
    return true;
}

bool kc_camera_cocdof(const float params[5], uint32_t requester) {
    kc::Stand s;
    if (!params || !kc::Stage(s) || !kc::DofManager()) return false;
    for (int i = 0; i < 5; i++) kc::Input(s, i, &params[i]);
    kc::Input(s, 5, &requester);
    At<void (*)(void*)>(game::CameraCoCDof)(s.node);
    return true;
}

bool kc_default_projection(const kc_projection* p) {
    if (!p || !(p->fovy > 0)) return false;
    void* cam = kc::PlayerCamera();
    void* owner = cam ? Field<void*>(cam, kc::ProjOwner) : nullptr;
    void* block = owner ? Field<void*>(owner, kc::ProjBlock) : nullptr;
    if (!block || (__atomic_load_n(*At<uint8_t**>(game::CameraProjGate), __ATOMIC_ACQUIRE) & 1) == 0) return false;
    if (!kc::Virtual<uint64_t (*)(void*, void*)>(block, 0)(block, *At<void**>(game::CameraProjKey))) return false;

    const float savedNear = Field<float>(block, kc::ProjNear), savedFar = Field<float>(block, kc::ProjFar), savedFovy = Field<float>(block, kc::ProjFovy);
    const uint8_t savedNearOn = Field<uint8_t>(block, kc::ProjNearOn), savedFarOn = Field<uint8_t>(block, kc::ProjFarOn),
                  savedFovyOn = Field<uint8_t>(block, kc::ProjFovyOn);
    Field<float>(block, kc::ProjNear) = p->near_dist;
    Field<float>(block, kc::ProjFar) = p->far_dist;
    Field<float>(block, kc::ProjFovy) = p->fovy;
    Field<uint8_t>(block, kc::ProjNearOn) = Field<uint8_t>(block, kc::ProjFarOn) = Field<uint8_t>(block, kc::ProjFovyOn) = 1;
    At<void (*)(void*)>(game::CameraProjNode)(cam);
    Field<float>(block, kc::ProjNear) = savedNear;
    Field<float>(block, kc::ProjFar) = savedFar;
    Field<float>(block, kc::ProjFovy) = savedFovy;
    Field<uint8_t>(block, kc::ProjNearOn) = savedNearOn;
    Field<uint8_t>(block, kc::ProjFarOn) = savedFarOn;
    Field<uint8_t>(block, kc::ProjFovyOn) = savedFovyOn;
    return true;
}

int kc_on_camera_param(kc_plugin* p, int order, kc_camera_param_fn fn, void* user) {
    return kc::On(p, kc::moveParam, order, fn, user, game::CameraMoveToTarget, kc::Fn(kc::MoveToTarget), kc::Next(&kc::MoveNext));
}
