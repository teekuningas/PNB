#ifndef BALL_RACE_H
#define BALL_RACE_H

// When and where can each body first catch this ball? Every body runs by one law (running.h) and the ball
// flies by its own (ball_step). Shared by the engine's fielders, by whoever judges a
// play, and by headless analysis; the tick it names is the tick the engine's own catch happens on.

#include <stdbool.h>
#include "field.h"
#include "world.h"

typedef struct {
    Vector3D point; // where the ball is as it is caught, inside the fence
    float ticks; // ticks until then
    bool on_the_fly; // before the ball had touched the ground: a hit caught so is a koppi
} BallMeeting;

typedef struct {
    Vector3D location; // where he stands (XZ)
    Vector3D velocity; // how he moves now (XZ, m/tick)
    float top_speed; // how fast he can run (m/tick)
    int delay; // ticks before his feet may move or his hands may catch
    int eligible; // 0 = not in this race (a bench joker)
} BallRaceBody;

// A catch is a ball inside a sphere about the body: `radius` round a point `height` above his feet.
typedef struct {
    float height;
    float radius;
} CatchReach;

// Fly a copy of `ball` through `arena` and find each eligible body's first catch. Ineligible bodies receive zeroed
// meetings and never extend the flight.
void ball_race_find_meetings(
    BallInfo ball, const ArenaGeometry* arena, CatchReach reach, float fence_inset, const BallRaceBody* bodies,
    int count, BallMeeting* out
);

#endif /* BALL_RACE_H */
