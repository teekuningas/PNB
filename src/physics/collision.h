#ifndef COLLISION_H
#define COLLISION_H

#include "field.h"
#include "foundation.h"

typedef enum { ARENA_BALL_INSIDE = 0, ARENA_BALL_BOUNCED_WALL = 1, ARENA_BALL_LEFT_ARENA = 2 } ArenaBallBoundaryResult;

typedef enum {
    ARENA_OBSTACLE_NONE = 0,
    ARENA_OBSTACLE_BOUNCED = 1,
    ARENA_OBSTACLE_RESTING = 2,
    ARENA_OBSTACLE_STOPPED = 3
} ArenaObstacleResult;

int physics_check_ground_collision(float y_pos, float ground_level);

// Resolve a loose ball's step (prev_pos -> *position) against the arena perimeter walls.
// If `can_clear_fence` is non-zero and the ball crosses the perimeter above that wall's real height,
// leaves position/velocity untouched and returns ARENA_BALL_LEFT_ARENA. Otherwise bounces the ball
// strictly back inside the perimeter and returns ARENA_BALL_BOUNCED_WALL.
ArenaBallBoundaryResult physics_resolve_arena_ball(
    const ArenaGeometry* arena, Vector3D prev_pos, Vector3D* position, Vector3D* velocity, float ball_radius,
    float damping_factor, int can_clear_fence
);

// Resolve an over-the-fence ball's step (prev_pos -> *position) against coarse outer stadium boxes
// (grandstand tiers, canopy roof, scoreboard). Never touches interior play.
ArenaObstacleResult physics_resolve_arena_obstacles(
    const ArenaGeometry* arena, Vector3D prev_pos, Vector3D* position, Vector3D* velocity, float ball_radius,
    float wall_damping, float ground_damping_xz, float ground_damping_y, float bounce_threshold, float roll_slow_factor
);

// Keep a fielder strictly inside the arena perimeter inset by `inset`, sliding velocity cleanly
// along straight and angled corner walls. Returns 1 if constrained, 0 if already inside.
int physics_constrain_fielder_to_arena(const ArenaGeometry* arena, Vector3D* position, Vector3D* velocity, float inset);

#endif // COLLISION_H
