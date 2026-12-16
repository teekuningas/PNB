#ifndef STADIUM_LAYOUT_H
#define STADIUM_LAYOUT_H

// Pure, GL-free spatial layout for PNB's Finnish summer stadium: single-source arena dimensions,
// obstacle bounds for the camera clear-view test, deterministic spectator seat & tree placement,
// and the client-side crowd mood spring. Never included by the simulation engine or stored in World.

#include "field.h"
#include "foundation.h"
#include "tick_outputs.h"

#define STADIUM_MAX_SEATS 320
#define STADIUM_MAX_TREES 128

// Single-precision pi/tau aliased directly to foundation.h.
#define STADIUM_PI PI
#define STADIUM_TAU TAU

// Intimate terracotta sand court trimmed cleanly around the legal pesäpallo lines.
#define STADIUM_SAND_MIN_X (-46.0f)
#define STADIUM_SAND_MAX_X (46.0f)
#define STADIUM_SAND_MIN_Z (-100.0f)
#define STADIUM_SAND_MAX_Z (11.5f)

// Shared grandstand tier geometry (locked between mesh builder and spectator placement).
#define STADIUM_TIER_COUNT 5
#define STADIUM_ROW_DEPTH (1.65f)
#define STADIUM_ROW_RISE (0.78f)
#define STADIUM_BASE_Y ARENA_STAND_KICK_HEIGHT
#define STADIUM_STAND_DEPTH ARENA_STAND_DEPTH

// Intimate horseshoe grandstand dimensions aliased directly to ArenaGeometry (field.h).
#define STADIUM_LEFT_WALL_X ARENA_LEFT_WALL_X
#define STADIUM_RIGHT_WALL_X ARENA_RIGHT_WALL_X
#define STADIUM_BACK_BOARD_Z ARENA_BACK_BOARD_Z
#define STADIUM_WING_MIN_Z ARENA_WING_MIN_Z
#define STADIUM_WING_MAX_Z ARENA_WING_MAX_Z
#define STADIUM_MAIN_MIN_X ARENA_MAIN_MIN_X
#define STADIUM_MAIN_MAX_X ARENA_MAIN_MAX_X
#define STADIUM_MAIN_FRONT_Z ARENA_MAIN_FRONT_Z
#define STADIUM_BOARD_HEIGHT ARENA_BOARD_HEIGHT
#define STADIUM_CORNER_CX (0.5f * (STADIUM_RIGHT_WALL_X + STADIUM_MAIN_MAX_X))
#define STADIUM_CORNER_CZ (0.5f * (STADIUM_WING_MAX_Z + STADIUM_MAIN_FRONT_Z))
#define STADIUM_CORNER_HALF_LEN (13.0f)

// Far-end scoreboard and single Finnish flagpole.
#define STADIUM_SCOREBOARD_X ARENA_SCOREBOARD_X
#define STADIUM_SCOREBOARD_Z ARENA_SCOREBOARD_Z
#define STADIUM_SCOREBOARD_WIDTH ARENA_SCOREBOARD_WIDTH
#define STADIUM_SCOREBOARD_BOTTOM_Y ARENA_SCOREBOARD_BOTTOM_Y
#define STADIUM_SCOREBOARD_HEIGHT ARENA_SCOREBOARD_HEIGHT
#define STADIUM_FLAGPOLE_X (-15.5f)
#define STADIUM_FLAGPOLE_Z (-123.5f)
#define STADIUM_FLAGPOLE_HEIGHT (16.8f)

// Low weathered-timber roofed team benches (vaihtoaitiot) behind home, derived from ArenaGeometry bench anchors.
#define STADIUM_BENCH_X ARENA_BENCH_X
#define STADIUM_BENCH_Z ARENA_BENCH_Z
#define STADIUM_DUGOUT_HALF_W (4.8f)
#define STADIUM_DUGOUT_FRONT_Z (STADIUM_BENCH_Z - 0.8f)
#define STADIUM_DUGOUT_BACK_Z (STADIUM_BENCH_Z + 2.8f)
#define STADIUM_DUGOUT_FRONT_Y (3.05f)
#define STADIUM_DUGOUT_BACK_Y (2.65f)
#define STADIUM_DUGOUT_OVERHANG (0.35f)

// Scenic lake footprint (aliased to ArenaGeometry) and far-shore wooden parish church.
#define STADIUM_LAKE_MIN_X ARENA_LAKE_MIN_X
#define STADIUM_LAKE_MAX_X ARENA_LAKE_MAX_X
#define STADIUM_LAKE_MIN_Z ARENA_LAKE_MIN_Z
#define STADIUM_LAKE_MAX_Z ARENA_LAKE_MAX_Z
#define STADIUM_CHURCH_X (50.0f)
#define STADIUM_CHURCH_Z (-205.0f)

typedef struct {
    float min_x;
    float max_x;
    float min_y;
    float max_y;
    float min_z;
    float max_z;
} StadiumObstacle;

typedef enum {
    STADIUM_ALLEGIANCE_NEUTRAL = 0,
    STADIUM_ALLEGIANCE_HOME = 1,
    STADIUM_ALLEGIANCE_AWAY = -1,
} StadiumAllegiance;

typedef struct {
    Vector3D position;
    float yaw_rad; // direction the spectator faces (radians around +Y, 0 = -Z)
    float seed; // deterministic [0, 1) phase & appearance seed
    StadiumAllegiance allegiance;
    int shirt_role; // 0 = casual, 1 = home primary, 2 = home accent, 3 = away primary, 4 = away accent
} StadiumSeat;

typedef struct {
    float x;
    float y;
    float z;
    float scale;
    float twist;
    int is_birch; // 0 = Nordic pine, 1 = Finnish silver birch
} StadiumTree;

// Shared Finnish pesäpallo *taputus* cadence (1.5 claps/sec = 90 BPM), locked between GPU
// spectator arm animation and client audio synthesis.
#define CROWD_TAPUTUS_HZ (1.5f)
#define CROWD_TAPUTUS_OMEGA (STADIUM_TAU * CROWD_TAPUTUS_HZ)

typedef struct {
    float excitement; // [0, 1] spring-smoothed energy
    float target_excitement; // [0, 1] current goal
    float cheer_bias; // [-1 away, +1 home]
    float taputus; // [0, 1] rhythmic clapping when a scoring threat is on base
    float hush; // [0, 1] pre-pitch quiet during lukkari windup and vertical pitch flight
    float clock_seconds; // advances only on live ticks, freezes on pause
} CrowdMood;

typedef struct {
    const TickFacts* facts;
    GameEventType announcement;
    int batting_team_slot;
    int scoring_threat; // active runner on 3rd base
    int ajolahto; // §40 bases loaded (1st, 2nd, and 3rd occupied)
    int decisive_moment; // super inning, contest, or tight final half-inning
    int pitch_hush; // lukkari windup or pitch rising/falling in air
    int runner_advanced; // a batting runner safely advanced to 1st, 2nd, or 3rd base this tick
    int free_walk_awarded; // a vapaataival (free walk) was granted this tick
    float winner_bias; // +1 while the home side's match win is celebrated, -1 the away side's, 0 otherwise
} CrowdMoodInput;

// Pure slab test: 1 if the line segment [a, b] intersects the axis-aligned box, 0 otherwise.
int stadium_segment_hits_box(Vector3D a, Vector3D b, StadiumObstacle box);

// Pure clear-view test: 1 if no stadium obstacle crosses the line from eye to target, 0 if blocked.
int stadium_layout_clear_view(Vector3D eye, Vector3D target);

// The champions' ceremony: one slow orbit round home plate at `seconds`, looking at the trophy and the ring of
// champions round it, with the stands, the far end and the countryside turning past behind them.
void stadium_layout_ceremony_view(float seconds, Vector3D* eye, Vector3D* target);

// Pure shoreline guard: 1 if (x, z) falls inside the lake footprint expanded by `margin`, 0 if dry land.
int stadium_point_in_lake(float x, float z, float margin);

// Generate deterministic seated spectator positions across the horseshoe stand (~240 seats).
// Returns the number of seats written (at most max_seats).
int stadium_layout_generate_seats(StadiumSeat* out, int max_seats);

// Generate deterministic dry-land pine & birch placements framing the ballpark and far lakeshore.
// Returns the number of trees written (at most max_trees).
int stadium_layout_generate_trees(StadiumTree* out, int max_trees);

// Pure client-side crowd mood lifecycle (derived strictly from tick facts, announcements, and situation predicates).
void crowd_mood_init(CrowdMood* mood);
void crowd_mood_after_tick(CrowdMood* mood, const CrowdMoodInput* input);

#endif /* STADIUM_LAYOUT_H */
