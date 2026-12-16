#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Navigation calls run on the actor's update thread. The path is the one the actor's nav agent holds.
// Move to goal at speed (m/s), steering through the path. Each call sets the velocity of the character controller, which
// keeps it until set again, or of the body for an actor without one, and turns a character to face its way at turn
// degrees a second (0 keeps its facing). The actor's animation is its own: play its walk with kc_as_play. True once the
// path has ended. Returns false without an agent or a body. Starts the actor's nav agent if it is stopped, as the game's
// move nodes do.
KC_API bool kc_nav_move_to(void *actor, const float goal[3], float speed, float turn);
// stop the actor's nav agent, drop its path and zero the velocity kc_nav_move_to set; the actor's AI starts the agent
// again when it next moves
KC_API void kc_nav_stop(void *actor);
// the number of points on the actor's path, 0 without one
KC_API int32_t kc_nav_path_count(void *actor);
// path point index, in world space; false past the path
KC_API bool kc_nav_path_point(void *actor, int32_t index, float out[3]);
// the path's current goal (point 0); false without a path
KC_API bool kc_nav_goal(void *actor, float out[3]);
// path length from the actor up to limit metres; -1 without a path
KC_API float kc_nav_path_length(void *actor, float limit);
// true when the path has ended: the actor is within the agent's goal-reached distance of the goal, or the game's own
// path following ended it
KC_API bool kc_nav_path_terminated(void *actor);
// true while a path request is pending
KC_API bool kc_nav_requesting(void *actor);
// true when the agent has a path and no request is pending
KC_API bool kc_nav_reachable(void *actor);
// true when the actor's nav agent has a clear line across the navmesh from `from` to `to`, or ends within its radius
// of `to`; false without an agent
KC_API bool kc_nav_los(void *actor, const float from[3], const float to[3]);
// the closest navmesh point to pos within radius metres; false when there is none
KC_API bool kc_nav_closest(void *actor, const float pos[3], float radius, float out[3]);

// the rail for key, NULL when the actor has no such rail
KC_API void *kc_rail_get(void *actor, uint32_t key);
// the actor's rail list, NULL without one
KC_API void *kc_rail_list(void *actor);
// the point at t on a rail, in point-index units (the integer part is the point, the fraction the blend).
// tangent may be NULL. False for a NULL rail.
KC_API bool kc_rail_point(void *rail, float t, float pos[3], float tangent[3]);
// the nearest point on a rail to pos: out gets it, t (may be NULL) its point-index parameter. False for a NULL rail or
// no segments.
KC_API bool kc_rail_nearest(void *rail, const float pos[3], float out[3], float *t);

#ifdef __cplusplus
}
#endif
