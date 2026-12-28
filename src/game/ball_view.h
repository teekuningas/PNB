#ifndef BALL_VIEW_H
#define BALL_VIEW_H

#include "render.h"
#include "scene_light.h"
#include "tick_outputs.h"
#include "world.h"

// The marks the ball leaves of its own flight: a trail behind it, sand thrown up where it bounces, and a soft shadow
// under it when it flies high. Client-local render memory like the camera's: nothing in the engine reads it and it is
// in no snapshot. It remembers the ball's last few ticks and the bounces the tick reported, and is derived from the
// World and the tick's facts alone; a reset cuts it, since the ball it remembers was put somewhere new.

#define BALL_TRAIL_TICKS 12
#define BALL_PUFFS 6
#define BALL_PUFF_TICKS 45

// Where the ball was after one tick, and how strongly its flight then marks the air: crisp behind a hard hit, faint
// behind a pitch, a throw or a toss, nothing while a hand holds it or it rolls. Only a batted ball flying high casts
// the soft shadow: a pitch rises as high, but its shadow sweeping the infield would be motion that tells nothing.
typedef struct {
    Vector3D location;
    float weight;
    bool batted;
    bool visible;
} BallTrailSample;

// Sand thrown up by one bounce: where, how hard the ball came down, and the ticks since.
typedef struct {
    Vector3D location;
    float strength;
    int ticks;
} BallSandPuff;

typedef struct _BallView {
    BallTrailSample trail[BALL_TRAIL_TICKS]; // newest first: trail[0] is the ball after the latest tick
    int trail_count;
    BallSandPuff puffs[BALL_PUFFS];
    int puff_count;
} BallView;

// The view's side of one tick that ran. `ball` is the ball as the tick left it, or NULL once nothing is flying any
// more (the match has ended): the marks then fade as they would behind a held ball.
void ball_view_after_tick(BallView* view, const BallInfo* ball, const TickFacts* facts);
// Strength [0, 1] of the subtle warm sunlit halo drawn around a loose ball seen from `distance` metres away: none
// close by (where the real 7 cm ball reads cleanly on its own), gently rising in the outfield so the ball never
// inflates into an unnatural sphere.
float ball_view_glow_strength(float distance);
// How strongly a ball in this state marks the air, in [0, 1].
float ball_view_flight_weight(const BallInfo* ball);
// The marks a fraction alpha of the way from the previous tick to the latest, seen from `eye` in `light`, as
// triangles: returns the number of vertices written, at most `max_vertices`.
int ball_view_build_marks(
    const BallView* view, double alpha, Vector3D eye, const SceneLight* light, RenderEffectVertex* out, int max_vertices
);

#endif /* BALL_VIEW_H */
