#ifndef FIELD_H
#define FIELD_H

// The field and the physics on it, in metres (and metres per 50 Hz tick for speeds/gravity):
// dimensions, speeds, radii, thresholds, and FieldPositions (built in field_layout.c).
// Immutable for the whole program.

#include "foundation.h"

#define PLATE_WIDTH 0.60f
#define GRAVITY 0.003924f // 9.81 m/s^2 at 50 ticks a second
#define ZERO_BATTING_ANGLE (19 * PI / 16)
#define WALK_SPEED 0.055f
// Everybody gains speed alike, 7 m/s every second, up to a top speed of his own: 7.4 to 9.0 m/s by the speed rating.
// Together they give the 30 m test times of a league player, 4.2 to 3.6 s, with the test's flying start.
#define RUN_SPEED 0.164f
#define RUN_SPEED_ATTR_STEP 0.008f
#define RUN_ACCELERATION 0.0028f
#define LEAD_STEP 0.05f

// Default Finnish summer ballpark arena dimensions in metres around the official 42 m x 96 m men's
// field (single source for both engine ArenaGeometry and client-side stadium geometry; Release 2
// loads per-venue values). Free ground exceeds the rulebook's 10 m side/back and 17 m behind-home minima.
#define ARENA_LEFT_WALL_X (-35.0f)
#define ARENA_RIGHT_WALL_X (35.0f)
#define ARENA_BACK_BOARD_Z (-115.0f)
#define ARENA_WING_MIN_Z (-58.0f)
#define ARENA_WING_MAX_Z (6.0f)
#define ARENA_MAIN_MIN_X (-20.0f)
#define ARENA_MAIN_MAX_X (20.0f)
#define ARENA_MAIN_FRONT_Z (18.0f)
#define ARENA_BOARD_HEIGHT (1.40f)
#define ARENA_STAND_KICK_HEIGHT (1.00f)
#define ARENA_STAND_DEPTH (8.20f)

#define ARENA_SCOREBOARD_X (0.0f)
#define ARENA_SCOREBOARD_Z (-118.0f)
#define ARENA_SCOREBOARD_WIDTH (14.0f)
#define ARENA_SCOREBOARD_BOTTOM_Y (2.40f)
#define ARENA_SCOREBOARD_HEIGHT (7.40f)

#define ARENA_BENCH_X (14.0f)
#define ARENA_BENCH_Z (14.7f)

#define FENCE_OFFSET 0.50f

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

#define HOME_RADIUS 5.0f
#define HOME_SAFETY_RADIUS 7.0f
#define BASE_RADIUS 3.0f
// Half the official men's field's width (42 m across): the sidelines run along ±FIELD_HALF_WIDTH past depth 32 m.
#define FIELD_HALF_WIDTH 21.0f
// How close is too close to throw: a thrower already standing on the base it means to throw to has
// nothing to throw, and the engine refuses the windup. It lives here with the other distances rather
// than inside the throw because a controller walking a ball-carrier toward a base has to know where
// the engine starts refusing — walk inside this radius and the carrier is left holding the ball with
// no way to deliver it.
#define THROW_TO_BASE_DISTANCE 1.0f
#define HOME_LINE_Z (-1.30f)
// Diagonal front sidelines aim at a point 1.869 m behind kotiraja (0.569 m behind plate centre),
// opening 31.8 degrees from the centreline on both the men's and women's official fields.
#define SIDELINE_APEX_Z (HOME_LINE_Z + 1.869f)
// §6 / §29(1) front arc (etukaari): 2.70 m outer radius from the centre of the pitching plate.
#define ETUKAARI_RADIUS 2.70f
#define BATTING_RADIUS 2.60f

// Height above ground (y = 0) where a 1.80 m player carries the ball in hand/glove.
#define BALL_HEIGHT_WITH_PLAYER 1.23f

// The pallopoika's toss into the lukkari's glove after every reset leaves his raised hand, at the height of the
// junior's head, and is thrown gently enough to be watched.
#define BALL_INIT_LOCATION_X (-7.80f)
#define BALL_INIT_LOCATION_Y 1.32f
#define BALL_INIT_LOCATION_Z (-0.80f)
#define BALL_INIT_SPEED 0.20f
// The men's ball is 21.6 to 22.2 cm around. This is the ball that flies and bounces; how large it is drawn is the
// renderer's affair.
#define BALL_RADIUS 0.035f

#define DISTANCE_FROM_HOME_LOCATION_THRESHOLD 1.50f
#define TARGET_ACHIEVED_THRESHOLD                                                                                      \
    0.25f // has to have some room here because target following is checked in discrete ticks
// relevant field positions. hardcoded in field_layout.c
typedef struct _FieldPositions {
    Vector3D pitch_plate;
    Vector3D home_run_point;
    Vector3D pitcher;
    // A field base is its corner or centre on the line (what the drawings measure and the lines are drawn from), and
    // two places inside it: the baseman's post, where throws go, and where a runner stops.
    Vector3D first_base;
    Vector3D second_base;
    Vector3D third_base;
    Vector3D first_base_post;
    Vector3D second_base_post;
    Vector3D third_base_post;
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
