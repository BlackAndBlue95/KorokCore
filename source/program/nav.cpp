#include <cmath>
#include <cstring>

#include "core.hpp"

namespace kc {
namespace {
    constexpr uint32_t PendingOffset = 0x2b8;
    constexpr uint32_t FlagsOffset = 0x304;
    constexpr uint32_t TerminatedBit = 1u << 5;
    constexpr uint32_t GoalOffset = 0x1f8;
    constexpr uint32_t GoalZOffset = 0x200;
    constexpr float Arrived = 1e-4f;

    // the path agent: [[actor+0x228]+0x370]+0x20
    void* Agent(void* actor) {
        void* comp = actor ? At<void* (*)(void*)>(game::PathComponent)(actor) : nullptr;
        return comp ? Field<void*>(comp, 0x20) : nullptr;
    }

    // the agent's path object, whose point count the game reads at +0x28
    void* Path(void* agent) { return agent ? Field<void*>(agent, 8) : nullptr; }

    // the path object only exists while the agent runs; the game's move nodes start it before a request
    bool Started(void* agent) { return Path(agent) != nullptr; }

    constexpr uint32_t StartBit = 1u << 0, StopBit = 1u << 1;

    void Post(void* agent, uint32_t set, uint32_t clear) {
        void* queues = Global(game::AgentQueues);
        char* queue = queues ? Field<char*>(queues, 0x10) : nullptr;
        if (queue) At<void (*)(void*, void*, uint32_t, uint32_t)>(game::AgentPost)(agent, queue + 0x28, set, clear);
    }

    bool Terminated(void* agent) { return Field<uint32_t>(agent, FlagsOffset) & TerminatedBit; }

    // within the distance the agent counts as reached, as ExecutePathfindingSetGoalReachedDistance passes it on (its own
    // setting, else the agent's default); the game's follower only ends a path it steers itself
    constexpr uint32_t ReachedSet = 0x158, ReachedDefault = 0x2bc;
    bool AtGoal(void* agent, const float pos[3]) {
        const float set = Field<float>(agent, ReachedSet);
        const float reach = set > 0.0f ? set : Field<float>(agent, ReachedDefault);
        const float dx = Field<float>(agent, GoalOffset) - pos[0], dz = Field<float>(agent, GoalZOffset) - pos[2];
        return reach > 0.0f && dx * dx + dz * dz <= reach * reach;
    }

    bool Ended(void* agent, const float pos[3]) { return Terminated(agent) || (Path(agent) && AtGoal(agent, pos)); }
    bool Pending(void* agent) { return Field<uint8_t>(agent, PendingOffset) != 0; }

    // the goal the agent last took; a request is only made when it changes
    bool SameGoal(void* agent, const float goal[3]) {
        return memcmp(static_cast<char*>(agent) + GoalOffset, goal, 2 * sizeof(float)) == 0 &&
               memcmp(static_cast<char*>(agent) + GoalZOffset, goal + 2, sizeof(float)) == 0;
    }

    // a character moves at its controller's velocity, as ExecuteCctSetVelocityToMove sets it; anything else by its body
    void SetVelocity(void* actor, const float v[3]) {
        void* c = At<void* (*)(void*)>(game::CctController)(actor);
        if (c && Field<void*>(c, 8)) At<void (*)(void*, const float*)>(game::CctSetVelocity)(c, v);
        else kc_body_velocity_set(actor, v);
    }

    // the game returns the goal through x8; the padding keeps it past 16 bytes so the compiler does the same
    struct Point {
        float v[3];
        uint8_t pad[8];
    };
    static_assert(sizeof(Point) > 16);

    void Goal(void* agent, float out[3]) {
        const Point p = At<Point (*)(void*)>(game::PathGoal)(agent);
        memcpy(out, p.v, sizeof p.v);
    }
}
}

using kc::At;
using kc::Field;
namespace game = kc::game;

bool kc_nav_move_to(void* actor, const float goal[3], float speed, float turn) {
    void* agent = kc::Agent(actor);
    float pos[3];
    if (!agent || !goal || !(speed >= 0.0f) || !(turn >= 0.0f) || !kc_actor_pos(actor, pos)) return false;
    if (!kc_body(actor)) return false;
    const bool started = kc::Started(agent);
    if (!started) kc::Post(agent, kc::StartBit, kc::StopBit);
    if (!started || !kc::SameGoal(agent, goal)) At<void (*)(void*, const float*)>(game::PathRequest)(agent, goal);
    if (kc::Ended(agent, pos)) {
        const float zero[3] = {};
        kc::SetVelocity(actor, zero);
        return true;
    }
    float target[3];
    kc::Goal(agent, target);
    if (std::isnan(target[0])) memcpy(target, goal, sizeof target);
    float d[3] = {target[0] - pos[0], target[1] - pos[1], target[2] - pos[2]};
    const float length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (length < kc::Arrived) {
        const float zero[3] = {};
        kc::SetVelocity(actor, zero);
        return false;
    }
    const float scale = speed / length;
    const float v[3] = {d[0] * scale, d[1] * scale, d[2] * scale};
    kc::SetVelocity(actor, v);
    if (turn > 0.0f) kc_controller_turn_to(actor, target, turn);
    return false;
}

void kc_nav_stop(void* actor) {
    void* agent = kc::Agent(actor);
    if (!agent || !kc::Started(agent)) return;
    kc::Post(agent, kc::StopBit, kc::StartBit);
    const float zero[3] = {};
    kc::SetVelocity(actor, zero);
}

int32_t kc_nav_path_count(void* actor) {
    void* path = kc::Path(kc::Agent(actor));
    return path ? At<int32_t (*)(void*)>(game::PathCount)(path) : 0;
}

bool kc_nav_path_point(void* actor, int32_t index, float out[3]) {
    void* path = kc::Path(kc::Agent(actor));
    if (!path || !out || index < 0 || index >= At<int32_t (*)(void*)>(game::PathCount)(path)) return false;
    At<void (*)(void*, int32_t, float*)>(game::PathPoint)(path, index, out);
    return true;
}

bool kc_nav_goal(void* actor, float out[3]) {
    void* agent = kc::Agent(actor);
    if (!agent || !out) return false;
    kc::Goal(agent, out);
    return !std::isnan(out[0]);
}

float kc_nav_path_length(void* actor, float limit) {
    void* agent = kc::Agent(actor);
    return agent ? At<float (*)(void*, float)>(game::PathLength)(agent, limit) : -1.0f;
}

bool kc_nav_path_terminated(void* actor) {
    void* agent = kc::Agent(actor);
    float pos[3];
    return agent && kc_actor_pos(actor, pos) && kc::Ended(agent, pos);
}

bool kc_nav_requesting(void* actor) {
    void* agent = kc::Agent(actor);
    return agent && kc::Pending(agent);
}

bool kc_nav_reachable(void* actor) {
    void* agent = kc::Agent(actor);
    return agent && !kc::Pending(agent) && kc_nav_path_count(actor) >= 1;
}

bool kc_nav_los(void* actor, const float from[3], const float to[3]) {
    void* agent = kc::Agent(actor);
    if (!agent || !from || !to) return false;
    // NaN leaves the game's optional value unset, and a NULL result makes it use its own (main+0xf687d8 passes the same)
    const float unset = __builtin_nanf("");
    return At<bool (*)(void*, const float*, const float*, const float*, void*)>(game::LineOfSight)(agent, from, to, &unset, nullptr);
}

bool kc_nav_closest(void* actor, const float pos[3], float radius, float out[3]) {
    void* agent = kc::Agent(actor);
    if (!agent || !pos || !out) return false;
    uint16_t flags = 0;
    const uint32_t found = At<uint32_t (*)(void*, const float*, float*, uintptr_t, uint16_t*, bool, float)>(game::ClosestNavPoint)(
        agent, pos, out, 0, &flags, false, radius);
    return (found & 1) != 0;
}

void* kc_rail_get(void* actor, uint32_t key) {
    if (!actor) return nullptr;
    // when the first lookup finds nothing the game goes on to the actor's links, and faults on an actor without them
    void* comps = Field<void*>(actor, 0x228);
    if (!comps || !Field<void*>(comps, 0)) {
        void* own = Field<void*>(actor, 0x370);
        if (!own || !At<void* (*)(void*, uint32_t)>(game::RailFind)(own, key)) return nullptr;
    }
    return At<void* (*)(void*, uint32_t)>(game::RailOf)(actor, key);
}

void* kc_rail_list(void* actor) { return actor ? At<void* (*)(void*)>(game::RailList)(actor) : nullptr; }

bool kc_rail_nearest(void* rail, const float pos[3], float out[3], float* t) {
    if (!rail || !pos || !out) return false;
    const int32_t count = Field<int32_t>(rail, 0x10);
    const int32_t total = count + Field<int8_t>(rail, 0x40);
    if (count < 1 || total < 2) return false;
    float best = __builtin_inff();
    float best_t = 0.0f;
    for (int32_t i = 1; i < total; ++i) {
        void* a = At<void* (*)(void*, int32_t)>(game::RailElement)(rail, i - 1);
        void* b = At<void* (*)(void*, int32_t)>(game::RailElement)(rail, i % count);
        float p[3];
        float local_t = 0.0f;
        const float dist = At<float (*)(float*, float*, void*, void*, const float*)>(game::RailProject)(p, &local_t, a, b, pos);
        if (dist < best) {
            best = dist;
            out[0] = p[0];
            out[1] = p[1];
            out[2] = p[2];
            best_t = static_cast<float>(i - 1) + local_t;
        }
    }
    if (t) *t = best_t;
    return true;
}

bool kc_rail_point(void* rail, float t, float pos[3], float tangent[3]) {
    if (!rail || !pos) return false;
    At<void (*)(void*, float, float*, float*, uintptr_t)>(game::RailTangent)(rail, t, pos, tangent, 0);
    return true;
}
