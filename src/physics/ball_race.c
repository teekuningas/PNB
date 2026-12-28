#include "ball_race.h"
#include "ball_physics.h"
#include "field_layout.h"
#include "vector_math.h"
#include <stdbool.h>
#include <stddef.h>

// Safety cap so a degenerate rolling ball can never spin forever in a prediction loop.
#define BALL_RACE_MAX_TICKS 1000

float ball_race_distance_from_rest(float max_speed, float ticks)
{
    if (max_speed <= 0.0f || ticks <= 0.0f) return 0.0f;
    const float starting = max_speed / RUN_ACCEL_PER_TICK;
    if (ticks < starting) return 0.5f * RUN_ACCEL_PER_TICK * ticks * ticks;
    return max_speed * (ticks - 0.5f * starting);
}

void ball_race_find_meetings(
    BallInfo ball, const ArenaGeometry* arena, float catch_top_height, float fence_inset, const BallRaceBody* bodies,
    int count, BallMeeting* out
)
{
    if (bodies == NULL || out == NULL || count <= 0) return;
    if (count > TOTAL_PLAYERS) count = TOTAL_PLAYERS;

    bool met[TOTAL_PLAYERS] = {false};
    int unmet = 0;
    for (int i = 0; i < count; i++) {
        out[i] = (BallMeeting){0};
        if (bodies[i].eligible && bodies[i].speed > 0.0f) {
            unmet++;
        } else {
            met[i] = true;
        }
    }

    int ticks = 0;
    while (ball.moving && unmet > 0 && ticks < BALL_RACE_MAX_TICKS) {
        ball_step(&ball, arena, false);
        ticks++;
        if (ball.location.y > catch_top_height) continue;
        for (int i = 0; i < count; i++) {
            if (met[i]) continue;
            const float dx = bodies[i].location.x - ball.location.x;
            const float dz = bodies[i].location.z - ball.location.z;
            const float reach = ball_race_distance_from_rest(bodies[i].speed, (float)ticks);
            if (dx * dx + dz * dz > reach * reach) continue;
            met[i] = true;
            unmet--;
            out[i] = (BallMeeting){
                .point = arena_clamp_point(arena, ball.location, fence_inset),
                .ticks = (float)ticks,
                .met_in_flight = 1,
            };
        }
    }

    if (unmet > 0) {
        const Vector3D rest_point = arena_clamp_point(arena, ball.location, fence_inset);
        for (int i = 0; i < count; i++) {
            if (met[i]) continue;
            const float way = vec3_distance_xz(&bodies[i].location, &ball.location);
            out[i] = (BallMeeting){
                .point = rest_point,
                .ticks = (float)ticks + way / bodies[i].speed,
                .met_in_flight = 0,
            };
        }
    }
}
