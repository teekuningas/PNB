#ifndef STADIUM_LAYOUT_H
#define STADIUM_LAYOUT_H

// Pure, GL-free spatial layout for PNB's Finnish summer stadium: single-source arena dimensions,
// obstacle bounds for the camera clear-view test, deterministic spectator seat & tree placement,
// and the client-side crowd mood spring. Never included by the simulation engine or stored in World.

#include "field.h"
#include "foundation.h"
#include "tick_outputs.h"

#define STADIUM_MAX_OBSTACLES 16
#define STADIUM_MAX_SEATS 320
#define STADIUM_MAX_TREES 128

// Intimate terracotta sand court trimmed cleanly around the legal pesäpallo lines.
#define STADIUM_SAND_MIN_X (-46.0f)
#define STADIUM_SAND_MAX_X (46.0f)
#define STADIUM_SAND_MIN_Z (-100.0f)
#define STADIUM_SAND_MAX_Z (11.5f)

// Shared grandstand tier geometry (locked between mesh builder and spectator placement).
#define STADIUM_TIER_COUNT 5
#define STADIUM_ROW_DEPTH (1.65f)
#define STADIUM_ROW_RISE (0.78f)
#define STADIUM_BASE_Y (1.05f)
#define STADIUM_STAND_DEPTH (10.2f)

// Intimate horseshoe grandstand hugging home plate and the infield sidelines (~13.5u behind home arc,
// ~18.5u outside the left/right sidelines), opening to low outfield boards and countryside.
#define STADIUM_LEFT_WALL_X (-50.0f)
#define STADIUM_RIGHT_WALL_X (50.0f)
#define STADIUM_BACK_BOARD_Z (-120.0f)
#define STADIUM_WING_MIN_Z (-64.0f)
#define STADIUM_WING_MAX_Z (8.0f)
#define STADIUM_MAIN_MIN_X (-27.0f)
#define STADIUM_MAIN_MAX_X (27.0f)
#define STADIUM_MAIN_FRONT_Z (20.0f)
#define STADIUM_BOARD_HEIGHT (1.65f)

// Far-end scoreboard and single Finnish flagpole.
#define STADIUM_SCOREBOARD_X (0.0f)
#define STADIUM_SCOREBOARD_Z (-123.0f)
#define STADIUM_SCOREBOARD_WIDTH (15.0f)
#define STADIUM_SCOREBOARD_BOTTOM_Y (2.6f)
#define STADIUM_SCOREBOARD_HEIGHT (8.0f)
#define STADIUM_FLAGPOLE_X (-15.5f)
#define STADIUM_FLAGPOLE_Z (-123.5f)
#define STADIUM_FLAGPOLE_HEIGHT (16.8f)

// Scenic lake footprint and far-shore wooden parish church (single source so trees never stand on water).
#define STADIUM_LAKE_MIN_X (6.0f)
#define STADIUM_LAKE_MAX_X (148.0f)
#define STADIUM_LAKE_MIN_Z (-196.0f)
#define STADIUM_LAKE_MAX_Z (-142.0f)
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

typedef struct {
    float excitement; // [0, 1] spring-smoothed energy
    float target_excitement; // [0, 1] current goal
    float cheer_bias; // [-1 away, +1 home]
    float taputus; // [0, 1] rhythmic clapping when a scoring threat is on base
    float clock_seconds; // advances only on live ticks, freezes on pause
} CrowdMood;

// Pure slab test: 1 if the line segment [a, b] intersects the axis-aligned box, 0 otherwise.
int stadium_segment_hits_box(Vector3D a, Vector3D b, StadiumObstacle box);

// Pure clear-view test: 1 if no stadium obstacle crosses the line from eye to target, 0 if blocked.
int stadium_layout_clear_view(Vector3D eye, Vector3D target);

// Pure shoreline guard: 1 if (x, z) falls inside the lake footprint expanded by `margin`, 0 if dry land.
int stadium_point_in_lake(float x, float z, float margin);

// Generate deterministic seated spectator positions across the horseshoe stand (~240 seats).
// Returns the number of seats written (at most max_seats).
int stadium_layout_generate_seats(StadiumSeat* out, int max_seats);

// Generate deterministic dry-land pine & birch placements framing the ballpark and far lakeshore.
// Returns the number of trees written (at most max_trees).
int stadium_layout_generate_trees(StadiumTree* out, int max_trees);

// Pure client-side crowd mood lifecycle (derived strictly from tick facts and announcements).
void crowd_mood_init(CrowdMood* mood);
void crowd_mood_after_tick(
    CrowdMood* mood, const TickFacts* facts, GameEventType announcement, int batting_team_slot, int scoring_threat
);

#endif /* STADIUM_LAYOUT_H */
