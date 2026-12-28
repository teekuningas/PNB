#include "ball_race.h"
#include "ball_physics.h"
#include "field_layout.h"
#include "vector_math.h"
#include <math.h>
#include <stdbool.h>
#include <stddef.h>

// Safety cap so a degenerate rolling ball can never spin forever in a prediction loop.
#define BALL_RACE_MAX_TICKS 1000

// How far to the side a ball at this height may pass and still be caught: the sphere's width there, negative above or
// below it.
static float side_reach(CatchReach reach, float ball_height)
{
    const float above = ball_height - reach.height;
    const float left = reach.radius * reach.radius - above * above;
    return (left < 0.0f) ? -1.0f : sqrtf(left);
}

// How far he has run `ticks` from now.
static float ground_covered(const BallRaceBody* body, int ticks)
{
    return (ticks > body->delay) ? body->speed * (float)(ticks - body->delay) : 0.0f;
}

void ball_race_find_meetings(
    BallInfo ball, const ArenaGeometry* arena, CatchReach reach, float fence_inset, const BallRaceBody* bodies,
    int count, BallMeeting* out
)
{
    if (bodies == NULL || out == NULL || count <= 0) return;
    if (count > TOTAL_PLAYERS) count = TOTAL_PLAYERS;

    bool met[TOTAL_PLAYERS] = {false};
    int unmet = 0;
    for (int i = 0; i < count; i++) {
        out[i] = (BallMeeting){0};
        met[i] = !bodies[i].eligible || bodies[i].speed <= 0.0f;
        if (!met[i]) unmet++;
    }

    int ticks = 0;
    while (ball.moving && unmet > 0 && ticks < BALL_RACE_MAX_TICKS) {
        ball_step(&ball, arena, false);
        ticks++;
        const float side = side_reach(reach, ball.location.y);
        if (side < 0.0f) continue;
        for (int i = 0; i < count; i++) {
            if (met[i] || ticks <= bodies[i].delay) continue;
            if (vec3_distance_xz(&bodies[i].location, &ball.location) > ground_covered(&bodies[i], ticks) + side) {
                continue;
            }
            met[i] = true;
            unmet--;
            out[i] = (BallMeeting){
                .point = arena_clamp_point(arena, ball.location, fence_inset),
                .ticks = (float)ticks,
                .on_the_fly = !ball.flight_has_hit_ground,
            };
        }
    }

    const Vector3D rest = arena_clamp_point(arena, ball.location, fence_inset);
    const float side = fmaxf(0.0f, side_reach(reach, ball.location.y));
    for (int i = 0; i < count; i++) {
        if (met[i]) continue;
        const float way = vec3_distance_xz(&bodies[i].location, &ball.location) - side;
        const float arrives = (float)bodies[i].delay + ceilf(fmaxf(0.0f, way) / bodies[i].speed);
        out[i] = (BallMeeting){.point = rest, .ticks = fmaxf(arrives, (float)ticks)};
    }
}
