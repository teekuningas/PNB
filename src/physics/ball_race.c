#include "ball_race.h"
#include "ball_physics.h"
#include "field_layout.h"
#include "running.h"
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

// The speed he already has toward `point`.
static float speed_toward(const BallRaceBody* body, const Vector3D* point)
{
    return running_speed_toward(
        body->velocity.x, body->velocity.z, point->x - body->location.x, point->z - body->location.z
    );
}

// How far toward `point` he has run `ticks` from now.
static float ground_covered(const BallRaceBody* body, const Vector3D* point, int ticks)
{
    if (ticks <= body->delay) return 0.0f;
    return running_metres(speed_toward(body, point), body->top_speed, (float)(ticks - body->delay));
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
        met[i] = !bodies[i].eligible || bodies[i].top_speed <= 0.0f;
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
            const float way = vec3_distance_xz(&bodies[i].location, &ball.location);
            if (way > bodies[i].top_speed * (float)ticks + side) continue; // out of reach at any speed
            if (way > ground_covered(&bodies[i], &ball.location, ticks) + side) continue;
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
        const float run = running_ticks(speed_toward(&bodies[i], &ball.location), bodies[i].top_speed, way);
        const float arrives = (float)bodies[i].delay + ceilf(run);
        out[i] = (BallMeeting){.point = rest, .ticks = fmaxf(arrives, (float)ticks)};
    }
}
