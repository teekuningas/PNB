#ifndef COLLISION_H
#define COLLISION_H

#include <stdbool.h>
#include "field.h"
#include "foundation.h"

typedef enum { ARENA_BALL_INSIDE = 0, ARENA_BALL_BOUNCED_WALL = 1, ARENA_BALL_LEFT_ARENA = 2 } ArenaBallBoundaryResult;

typedef enum { ARENA_OBSTACLE_NONE = 0, ARENA_OBSTACLE_BOUNCED = 1, ARENA_OBSTACLE_STOPPED = 2 } ArenaObstacleResult;

// Resolve a loose ball's step (from -> *position) against the arena perimeter walls.
// If `can_clear_fence` and the ball crosses the perimeter above that wall's real height, leaves position and velocity
// untouched and returns ARENA_BALL_LEFT_ARENA. Otherwise bounces the ball strictly back inside the perimeter and
// returns ARENA_BALL_BOUNCED_WALL.
ArenaBallBoundaryResult physics_resolve_arena_ball(
    const ArenaGeometry* arena, Vector3D from, Vector3D* position, Vector3D* velocity, bool can_clear_fence
);

// Resolve an over-the-fence ball's step (from -> *position) against the coarse outer stadium boxes (grandstand tiers,
// canopy roof, scoreboard). A ball too slow to bounce on a box's top rolls there. Never touches interior play.
ArenaObstacleResult
physics_resolve_arena_obstacles(const ArenaGeometry* arena, Vector3D from, Vector3D* position, Vector3D* velocity);

// Keep a fielder strictly inside the arena perimeter inset by `inset`, sliding velocity cleanly
// along straight and angled corner walls. Returns 1 if constrained, 0 if already inside.
int physics_constrain_fielder_to_arena(const ArenaGeometry* arena, Vector3D* position, Vector3D* velocity, float inset);

#endif // COLLISION_H
