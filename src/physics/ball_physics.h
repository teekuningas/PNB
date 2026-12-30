#ifndef BALL_PHYSICS_H
#define BALL_PHYSICS_H

#include <stdbool.h>
#include "field.h"
#include "world.h"

/*
    The ball's motion: one law, for the ball and for everyone who wonders where it is going.

    ball_step flies a loose ball one tick: gravity and the air's drag, then whatever it met. It is a pure function of
    the ball and the ground it flies over, and BallInfo is a plain value, so a question about the ball's future is
    never a formula: copy the ball and fly the copy. The answer holds for whatever the ball meets, and cannot disagree
    with what then happens.

    Simplified on purpose: no spin, no wind, and one drag coefficient at every speed.
*/

// What the ball met during its step. Several can be true of one tick.
typedef struct {
    bool first_ground; // the flight touched the ground for the first time
    bool bounced; // it struck the ground and rose again
    bool settled; // it struck the ground too softly to rise, and rolls from here
    bool stopped; // it came to rest
    bool struck_wall; // it bounced off the boards, a stand or a roof
    bool cleared_boards; // a fly ball went over the boards
    bool splashed; // it fell into the lake
} BallTouch;

// One tick of a loose ball. On the tick it reaches the ground it stands exactly where it touched. `dead` is a batted
// ball already out of play, which nothing need keep inside the boards. A NULL arena is open ground.
BallTouch ball_step(BallInfo* ball, const ArenaGeometry* arena, bool dead);

// The questions, each answered by flying the copy it is given.

// How many ticks until a ball in the air has come down to `height`, or to the ground if that is first.
int ball_ticks_to_fall_to(BallInfo ball, float height);
// Where the ball next touches the ground; where it is, if it is on it.
Vector3D ball_landing_point(BallInfo ball, const ArenaGeometry* arena);

// How many ticks `ball` takes under `ball_step` to enter the catch sphere of radius `radius` around
// `center` (including loft and bounces) within `max_ticks`, or INFINITY if it stops or never gets that close.
float ball_ticks_to_reach(BallInfo ball, const ArenaGeometry* arena, Vector3D center, float radius, int max_ticks);

// The velocity that throws a ball from `from` at `speed` so that it comes to `target` on the flattest arc that gets
// there, capped at rise-per-metre `max_loft` (e.g. ~0.25 for an athletic field throw that bounces when weak or deep,
// or ~0.80 for a gentle underhand toss). A throw too weak to reach within `max_loft` leaves at `max_loft` and bounces.
Vector3D ball_throw_velocity(Vector3D from, Vector3D target, float speed, float max_loft);

#endif /* BALL_PHYSICS_H */
