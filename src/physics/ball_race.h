#ifndef BALL_RACE_H
#define BALL_RACE_H

// Pure body-vs-ball interception solver: "when and where can each running body first meet this ball?"
// Uses the ball's one law of motion (ball_step) and the unified running acceleration (RUN_ACCEL_PER_TICK).
// Shared by the engine's chase planning (fielder_behaviours.c) and headless play analysis.

#include "field.h"
#include "world.h"

typedef struct {
    Vector3D point; // arena-clamped ground meeting point
    float ticks; // ticks until the body reaches the ball
    int met_in_flight; // 1 if reached while the ball was still moving; 0 if met where it came to rest
} BallMeeting;

typedef struct {
    Vector3D location; // body's current position (XZ)
    float speed; // body's top running speed (m/tick)
    int eligible; // 1 = active body in this race; 0 = skip (e.g. bench joker)
} BallRaceBody;

// Distance a body starting from a standstill covers in `ticks` ticks under RUN_ACCEL_PER_TICK.
float ball_race_distance_from_rest(float max_speed, float ticks);

// Fly a copy of `ball` through `arena` and find, for each eligible body in `bodies[0..count-1]`,
// the first tick and arena-clamped meeting point where it can reach the ball at or below
// `catch_top_height`. Ineligible bodies receive zeroed meetings and never extend the flight loop.
void ball_race_find_meetings(
    BallInfo ball, const ArenaGeometry* arena, float catch_top_height, float fence_inset, const BallRaceBody* bodies,
    int count, BallMeeting* out
);

#endif /* BALL_RACE_H */
