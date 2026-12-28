#ifndef FIELD_H
#define FIELD_H

// The field and the physics on it, in metres (and metres per 50 Hz tick for speeds/gravity):
// dimensions, speeds, radii, thresholds, and FieldPositions (built in field_layout.c).
// Immutable for the whole program.

#include "foundation.h"

#define PLATE_WIDTH 1.7325f
#define GRAVITY 0.003465f
#define ZERO_BATTING_ANGLE (19 * PI / 16)
#define WALK_SPEED 0.0693f
#define RUN_SPEED 0.1386f
#define LEAD_STEP 0.05f
#define BATTING_TEAM_RUN_FACTOR 1.1f

// Default Finnish summer ballpark arena dimensions in metres (single source for both engine
// ArenaGeometry and client-side stadium geometry; Release 2 loads per-venue values).
#define ARENA_LEFT_WALL_X (-57.75f)
#define ARENA_RIGHT_WALL_X (57.75f)
#define ARENA_BACK_BOARD_Z (-138.6f)
#define ARENA_WING_MIN_Z (-73.92f)
#define ARENA_WING_MAX_Z (9.24f)
#define ARENA_MAIN_MIN_X (-31.185f)
#define ARENA_MAIN_MAX_X (31.185f)
#define ARENA_MAIN_FRONT_Z (23.1f)
#define ARENA_BOARD_HEIGHT (1.90575f)
#define ARENA_STAND_KICK_HEIGHT (1.21275f)
#define ARENA_STAND_DEPTH (11.781f)

#define ARENA_SCOREBOARD_X (0.0f)
#define ARENA_SCOREBOARD_Z (-142.065f)
#define ARENA_SCOREBOARD_WIDTH (17.325f)
#define ARENA_SCOREBOARD_BOTTOM_Y (3.003f)
#define ARENA_SCOREBOARD_HEIGHT (9.24f)

#define ARENA_BENCH_X (20.79f)
#define ARENA_BENCH_Z (18.48f)

#define FENCE_OFFSET 0.5775f

#define ARENA_MAX_WALLS 12
#define ARENA_MAX_OBSTACLES 24
#define ARENA_LAKE_SEGMENTS 16

// One straight segment of the convex arena perimeter on the ground plane, with unit outward normal
// (nx, nz) and signed offset d = nx * x0 + nz * z0 so that inside the arena is nx * x + nz * z <= d.
// `height` is the real physical fence or kick-wall height above ground; an unbounced batted fly ball
// crossing above `height` clears the perimeter with a simultaneous laiton, while fielders and any
// bounced, thrown, pitched, or dropped ball stay strictly inside.
typedef struct _ArenaWall {
    float x0;
    float z0;
    float x1;
    float z1;
    float nx;
    float nz;
    float d;
    float height;
} ArenaWall;

// Coarse 3D obstacle box outside the playable perimeter (grandstand tiers, canopy roof, scoreboard),
// oriented around +Y by yaw (cos_yaw = 1, sin_yaw = 0 for axis-aligned boxes). Shared by over-the-fence
// ball bounces in the engine and clear-view checks in the client stadium.
typedef struct _ArenaBox {
    float cx;
    float cz;
    float hx;
    float hz;
    float min_y;
    float max_y;
    float cos_yaw;
    float sin_yaw;
} ArenaBox;

// Water mesh bounded by two piecewise-linear shores sampled at the same X positions.
// A zero step denotes a venue without a lake.
typedef struct {
    float min_x;
    float step_x;
    float near_y;
    float far_y;
    float tip_y;
    float near_z[ARENA_LAKE_SEGMENTS + 1];
    float far_z[ARENA_LAKE_SEGMENTS + 1];
} ArenaLake;

// Pure, GL-free venue boundary description consumed by both the simulation engine and src/stadium/.
typedef struct _ArenaGeometry {
    ArenaWall walls[ARENA_MAX_WALLS];
    int wall_count;
    ArenaBox obstacles[ARENA_MAX_OBSTACLES];
    int obstacle_count;
    ArenaLake lake;
} ArenaGeometry;

#define HOME_RADIUS 6.93f
#define BASE_RADIUS 2.31f
// How close is too close to throw: a thrower already standing on the base it means to throw to has
// nothing to throw, and the engine refuses the windup. It lives here with the other distances rather
// than inside the throw because a controller walking a ball-carrier toward a base has to know where
// the engine starts refusing — walk inside this radius and the carrier is left holding the ball with
// no way to deliver it.
#define THROW_TO_BASE_DISTANCE 1.155f
#define HOME_LINE_Z -0.75075f
#define BATTING_RADIUS 4.0425f

#define BALL_HEIGHT_WITH_PLAYER 1.67475f

// The pallopoika's toss into the lukkari's glove after every reset. It leaves his raised hand, at the height of the
// junior's head, and arcs to the plate; the screen stands him just behind where it begins.
#define BALL_INIT_SPEED_X 0.1394085f
#define BALL_INIT_SPEED_Z 0.013398f
#define BALL_INIT_SPEED_Y 0.1447215f
#define BALL_INIT_LOCATION_X -9.980817f
#define BALL_INIT_LOCATION_Y 1.735272f
#define BALL_INIT_LOCATION_Z -1.124046f

#define BALL_SIZE 0.1155f

#define DISTANCE_FROM_HOME_LOCATION_THRESHOLD 2.02125f
#define TARGET_ACHIEVED_THRESHOLD                                                                                      \
    0.28875f // has to have some room here because we are calculating velocity only at the start of movement and
             // everything is approximations anyway
// relevant field positions. hardcoded in field_layout.c
typedef struct _FieldPositions {
    Vector3D pitch_plate;
    Vector3D home_run_point;
    Vector3D pitcher;
    Vector3D first_base;
    Vector3D second_base;
    Vector3D third_base;
    Vector3D first_base_run;
    Vector3D second_base_run;
    Vector3D third_base_run;
    Vector3D left_point;
    Vector3D run_left_point;
    Vector3D back_left_point;
    Vector3D back_right_point;
    Vector3D right_point;
    Vector3D bottom_right_catcher;
    Vector3D middle_left_catcher;
    Vector3D middle_right_catcher;
    Vector3D back_left_catcher;
    Vector3D back_right_catcher;
    Vector3D home_bench; // Team 0 dugout/bench anchor behind home-left
    Vector3D away_bench; // Team 1 dugout/bench anchor behind home-right
    ArenaGeometry arena;
} FieldPositions;

#endif /* FIELD_H */
