#ifndef FOUNDATION_H
#define FOUNDATION_H

// The vocabulary every layer of the game speaks: the units of time and space, the team sizes, the bases, and
// who controls a team. Nothing here belongs to any one world — the physical World, the legal world, the
// controllers and the screen all name these — so it includes nothing.

// global constants
#define PI 3.14159265358979323846f
#define TAU (2.0f * PI)
#define EPSILON 0.005f
#define UPDATE_INTERVAL 20
// Match simulation pace in real milliseconds per tick (20 ms = 50 Hz). Moving this slows or speeds
// live play alone while menus, reels, and the referee's tick-counted rule windows stay unchanged.
#define MATCH_TICK_MS 20
typedef enum {
    BASE_HOME = 0,
    BASE_FIRST = 1,
    BASE_SECOND = 2,
    BASE_THIRD = 3,
    BASE_HOME_SCORED = 4, // Explicitly distinct from starting at home
    BASE_NONE = -1
} BaseID;

// counts
#define JOKER_COUNT 3
#define PLAYERS_IN_TEAM 9
#define ROSTER_SIZE (PLAYERS_IN_TEAM + JOKER_COUNT)
#define TOTAL_PLAYERS (2 * ROSTER_SIZE)
#define FIELDING_POST_BENCH (-1)
#define BASE_COUNT 4
#define MAX_HOMERUN_PAIRS 5

// simple struct to keep spatial information
typedef struct _Vector3D {
    float x;
    float y;
    float z;
} Vector3D;
typedef enum { CONTROL_PLAYER_1 = 0, CONTROL_PLAYER_2 = 1, CONTROL_AI = 2 } TeamControlMode;

// The catching side's chosen fielding formation: automatic by base occupancy, edges, or a tactical lean.
typedef enum {
    FORMATION_AUTO = 0,
    FORMATION_EDGES = 1,
    FORMATION_SHIFT_LEFT = 2,
    FORMATION_SHIFT_RIGHT = 3,
    FORMATION_SHIFT_SHORT = 4,
    FORMATION_SHIFT_DEEP = 5,
    FORMATION_COUNT
} FieldingFormation;

#endif /* FOUNDATION_H */
