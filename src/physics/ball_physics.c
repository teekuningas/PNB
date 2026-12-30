#include "ball_physics.h"
#include <math.h>
#include <stddef.h>
#include "collision.h"
#include "field_layout.h"
#include "surface.h"
#include "vector_math.h"

// The air's drag per metre flown, 1/2 * rho * Cd * A / m for a 162 g ball 7 cm across.
#define BALL_DRAG 0.0058f

static const Vector3D UP = {0.0f, 1.0f, 0.0f};

// One tick of free flight. Moving at the tick's mean velocity puts a ball under gravity exactly on its parabola.
static void fly(Vector3D* location, Vector3D* velocity)
{
    const Vector3D v = *velocity;
    const float kept = 1.0f - BALL_DRAG * sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    vec3_set_xyz(velocity, v.x * kept, v.y * kept - GRAVITY, v.z * kept);
    location->x += 0.5f * (v.x + velocity->x);
    location->y += 0.5f * (v.y + velocity->y);
    location->z += 0.5f * (v.z + velocity->z);
}

static void stop_ball(BallInfo* ball, BallTouch* touch)
{
    touch->stopped = true;
    ball->moving = 0;
    vec3_set_xyz(&ball->velocity, 0.0f, 0.0f, 0.0f);
}

// The step ended below the ground: the ball goes back to the point where it touched, and bounces or settles there.
static void meet_the_ground(BallInfo* ball, BallTouch* touch)
{
    const Vector3D from = ball->previous_location;
    const float fall = from.y - ball->location.y;
    const float t = fall > 0.0f ? fmaxf(0.0f, (from.y - BALL_RADIUS) / fall) : 1.0f;
    ball->location.x = from.x + t * (ball->location.x - from.x);
    ball->location.y = BALL_RADIUS;
    ball->location.z = from.z + t * (ball->location.z - from.z);

    if (ball->flight_has_hit_ground == 0) {
        ball->flight_has_hit_ground = 1;
        touch->first_ground = true;
    }
    surface_bounce(&ball->velocity, UP);
    if (ball->velocity.y >= BALL_SETTLE_SPEED) {
        touch->bounced = true;
    } else {
        ball->velocity.y = 0.0f;
        ball->on_ground = 1;
        touch->settled = true;
    }
}

BallTouch ball_step(BallInfo* ball, const ArenaGeometry* arena, bool dead)
{
    BallTouch touch = {0};

    ball->previous_location = ball->location;
    fly(&ball->location, &ball->velocity);
    if (ball->on_ground == 1) {
        ball->location.y = BALL_RADIUS;
        if (surface_roll(&ball->velocity)) {
            stop_ball(ball, &touch);
            return touch;
        }
    }

    // The boards keep every live ball in play, except a fly ball high enough to clear them. A foul being walked
    // back from flies wherever it was going, bounced or not.
    if (ball->left_arena == 0) {
        const bool live_fly = ball->batted_in_flight == 1 && ball->flight_has_hit_ground == 0;
        const bool dead_batted = ball->batted_in_flight == 1 && dead;
        const ArenaBallBoundaryResult boundary = physics_resolve_arena_ball(
            arena, ball->previous_location, &ball->location, &ball->velocity, live_fly || dead_batted
        );
        if (boundary == ARENA_BALL_BOUNCED_WALL) {
            touch.struck_wall = true;
        } else if (boundary == ARENA_BALL_LEFT_ARENA) {
            ball->left_arena = 1;
            touch.cleared_boards = true;
        }
    }

    // Beyond the boards it meets the stands, the roof and the scoreboard, and then the lake.
    if (ball->left_arena == 1) {
        const ArenaObstacleResult obstacle =
            physics_resolve_arena_obstacles(arena, ball->previous_location, &ball->location, &ball->velocity);
        if (obstacle == ARENA_OBSTACLE_BOUNCED) touch.struck_wall = true;
        if (obstacle == ARENA_OBSTACLE_STOPPED) {
            stop_ball(ball, &touch);
            return touch;
        }

        float water_y;
        if (arena != NULL && arena_lake_surface_height(&arena->lake, ball->location.x, ball->location.z, &water_y) &&
            ball->location.y <= water_y + BALL_RADIUS) {
            ball->location.y = water_y + BALL_RADIUS;
            ball->visible = 0;
            ball->on_ground = 1;
            ball->flight_has_hit_ground = 1;
            stop_ball(ball, &touch);
            touch.splashed = true;
            return touch;
        }
    }

    if (ball->on_ground == 0 && ball->location.y < BALL_RADIUS) meet_the_ground(ball, &touch);
    return touch;
}

int ball_ticks_to_fall_to(BallInfo ball, float height)
{
    int ticks = 0;
    while (ball.moving && !ball.on_ground && !(ball.velocity.y < 0.0f && ball.location.y <= height)) {
        ticks++;
        const BallTouch touch = ball_step(&ball, NULL, false);
        if (touch.bounced || touch.settled) break;
    }
    return ticks;
}

Vector3D ball_landing_point(BallInfo ball, const ArenaGeometry* arena)
{
    while (ball.moving && !ball.on_ground) {
        const BallTouch touch = ball_step(&ball, arena, false);
        if (touch.bounced || touch.settled) break;
    }
    return ball.location;
}

// Fly a throw in the 2D launch plane to `distance` metres and return its height there (or -1 if it hits ground short).
static float throw_height_at(float from_height, float distance, float speed, float loft)
{
    const float forward = speed / sqrtf(1.0f + loft * loft);
    Vector3D location = {0.0f, from_height, 0.0f};
    Vector3D velocity = {forward, forward * loft, 0.0f};
    while (location.x < distance && location.y > 0.0f)
        fly(&location, &velocity);
    if (location.x < distance) return -1.0f;
    return location.y;
}

float ball_ticks_to_reach(BallInfo ball, const ArenaGeometry* arena, Vector3D center, float radius, int max_ticks)
{
    const float r_sq = radius * radius;
    for (int tick = 0; tick <= max_ticks; tick++) {
        const float dx = ball.location.x - center.x;
        const float dy = ball.location.y - center.y;
        const float dz = ball.location.z - center.z;
        if (dx * dx + dy * dy + dz * dz <= r_sq) return (float)tick;
        if (!ball.moving) break;
        ball_step(&ball, arena, false);
    }
    return INFINITY;
}

Vector3D ball_throw_velocity(Vector3D from, Vector3D target, float speed, float max_loft)
{
    const float dx = target.x - from.x;
    const float dz = target.z - from.z;
    const float distance = sqrtf(dx * dx + dz * dz);
    if (distance < EPSILON) return (Vector3D){0.0f, 0.0f, 0.0f};
    if (max_loft < 0.0f) max_loft = 0.0f;

    // Closed-form gravity+drag estimate of the required loft, refined against `fly` in 1-2 passes.
    const float drag_avg = fmaxf(1.0f - 0.5f * BALL_DRAG * distance, 0.35f);
    const float vx_est = fmaxf(speed * drag_avg, EPSILON);
    float loft = (target.y - from.y) / distance + 0.5f * GRAVITY * distance / (vx_est * vx_est);
    if (loft > max_loft) loft = max_loft;
    if (loft < -max_loft) loft = -max_loft;

    for (int i = 0; i < 3; i++) {
        const float y = throw_height_at(from.y, distance, speed, loft);
        if (y < 0.0f) {
            if (loft >= max_loft - 1e-4f) break; // too weak to carry: cap at max_loft for a bounce throw
            loft = 0.5f * (loft + max_loft);
            continue;
        }
        const float err = target.y - y;
        if (fabsf(err) < 0.04f) break;
        if (err > 0.0f && loft >= max_loft - 1e-4f) break;
        loft += err / distance;
        if (loft > max_loft) loft = max_loft;
        if (loft < -max_loft) loft = -max_loft;
    }
    const float forward = speed / sqrtf(1.0f + loft * loft);
    return (Vector3D){forward * dx / distance, forward * loft, forward * dz / distance};
}
