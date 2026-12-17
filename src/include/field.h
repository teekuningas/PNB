#ifndef FIELD_H
#define FIELD_H

// The field and the physics on it: its dimensions, the speeds bodies move at, the radii and thresholds the
// mechanics measure by, and the hardcoded positions (FieldPositions, built in field_layout.c). Immutable
// for the whole program.

#include "foundation.h"

#define PLATE_WIDTH 1.5f
#define GRAVITY 0.003f
#define ZERO_BATTING_ANGLE (19 * PI / 16)
#define WALK_SPEED 0.06f
#define RUN_SPEED 0.12f
#define LEAD_STEP 0.05f
#define BATTING_TEAM_RUN_FACTOR 1.1f

// Default Finnish summer ballpark arena dimensions (single source for both engine ArenaGeometry
// and client-side stadium geometry; Release 2 loads per-venue values into ArenaGeometry).
#define ARENA_LEFT_WALL_X (-50.0f)
#define ARENA_RIGHT_WALL_X (50.0f)
#define ARENA_BACK_BOARD_Z (-120.0f)
#define ARENA_WING_MIN_Z (-64.0f)
#define ARENA_WING_MAX_Z (8.0f)
#define ARENA_MAIN_MIN_X (-27.0f)
#define ARENA_MAIN_MAX_X (27.0f)
#define ARENA_MAIN_FRONT_Z (20.0f)
#define ARENA_BOARD_HEIGHT (1.65f)
#define ARENA_STAND_KICK_HEIGHT (1.05f)
#define ARENA_STAND_DEPTH (10.2f)

#define ARENA_SCOREBOARD_X (0.0f)
#define ARENA_SCOREBOARD_Z (-123.0f)
#define ARENA_SCOREBOARD_WIDTH (15.0f)
#define ARENA_SCOREBOARD_BOTTOM_Y (2.6f)
#define ARENA_SCOREBOARD_HEIGHT (8.0f)

#define ARENA_BENCH_X (18.0f)
#define ARENA_BENCH_Z (16.0f)

#define ARENA_LAKE_MIN_X (6.0f)
#define ARENA_LAKE_MAX_X (148.0f)
#define ARENA_LAKE_MIN_Z (-196.0f)
#define ARENA_LAKE_MAX_Z (-142.0f)

#define FENCE_OFFSET 0.5f

#define ARENA_MAX_WALLS 12
#define ARENA_MAX_OBSTACLES 24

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

// Axis-aligned water footprint outside the arena; an over-the-fence ball touching water level
// inside this rectangle disappears and publishes TickFacts.ball_splashed_lake.
typedef struct _ArenaRect {
    float min_x;
    float max_x;
    float min_z;
    float max_z;
} ArenaRect;

// Pure, GL-free venue boundary description consumed by both the simulation engine and src/stadium/.
typedef struct _ArenaGeometry {
    ArenaWall walls[ARENA_MAX_WALLS];
    int wall_count;
    ArenaBox obstacles[ARENA_MAX_OBSTACLES];
    int obstacle_count;
    ArenaRect lake;
    int has_lake;
} ArenaGeometry;

#define HOME_RADIUS 6.0f
#define BASE_RADIUS 2.0f
// How close is too close to throw: a thrower already standing on the base it means to throw to has
// nothing to throw, and the engine refuses the windup. It lives here with the other distances rather
// than inside the throw because a controller walking a ball-carrier toward a base has to know where
// the engine starts refusing — walk inside this radius and the carrier is left holding the ball with
// no way to deliver it.
#define THROW_TO_BASE_DISTANCE 1.0f
#define HOME_LINE_Z -0.65f
#define BATTING_RADIUS 3.5f

#define BALL_HEIGHT_WITH_PLAYER 1.45f

// The pallopoika's toss into the lukkari's glove after every reset. It leaves his raised hand, at the height of the
// junior's head, and arcs to the plate; the screen stands him just behind where it begins.
#define BALL_INIT_SPEED_X 0.1207f
#define BALL_INIT_SPEED_Z 0.0116f
#define BALL_INIT_SPEED_Y 0.1253f
#define BALL_INIT_LOCATION_X -8.6414f
#define BALL_INIT_LOCATION_Y 1.5024f
#define BALL_INIT_LOCATION_Z -0.9732f

#define BALL_SIZE 0.1f

#define DISTANCE_FROM_HOME_LOCATION_THRESHOLD 1.75f
#define TARGET_ACHIEVED_THRESHOLD                                                                                      \
    0.25f // has to have some room here because we are calculating velocity only at the start of movement and everything
          // approximations anyway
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
