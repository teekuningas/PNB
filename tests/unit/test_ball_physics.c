#include "test_helpers.h"
#include "all_unit.h"
#include <math.h>
#include "ball_catch.h"
#include "ball_physics.h"
#include "field.h"
#include "field_layout.h"
#include "surface.h"

#define METRES_PER_SECOND(v) ((v) / 50.0f)

static BallInfo loose_ball(Vector3D location, Vector3D velocity)
{
    return (BallInfo){.location = location, .velocity = velocity, .moving = 1, .visible = 1, .holder = -1};
}

static float speed_of(Vector3D v)
{
    return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
}

// The air, against flights worked out outside the game for a 162 g ball: how far a struck ball carries.
int test_ball_carries_as_far_as_a_real_one(void)
{
    const struct {
        float speed, degrees, carry;
    } flights[] = {{43.4f, 15.0f, 73.8f}, {43.4f, 25.0f, 97.3f}};

    for (int i = 0; i < 2; i++) {
        const float loft = flights[i].degrees * (float)PI / 180.0f;
        const float v = METRES_PER_SECOND(flights[i].speed);
        const Vector3D from = {0.0f, 1.0f, 0.0f};
        const BallInfo ball = loose_ball(from, (Vector3D){0.0f, v * sinf(loft), -v * cosf(loft)});
        const float carry = -ball_landing_point(ball, NULL).z;
        ASSERT(fabsf(carry - flights[i].carry) < 1.0f, "a struck ball must carry as far as the real one");
    }
    return TEST_PASSED;
}

// Thrown-ball reach uses ball_step directly: its ticks match the real flight whether carried on the air
// or arriving on a bounce (pomppuheitto), and return INFINITY when a weak throw stops short.
int test_ticks_to_cover_agree_with_a_flown_throw(void)
{
    const float speeds[] = {20.0f, 33.7f, 44.5f};
    const float distances[] = {10.0f, 25.0f, 40.0f};
    for (int s = 0; s < 3; s++) {
        for (int d = 0; d < 3; d++) {
            const float speed = METRES_PER_SECOND(speeds[s]);
            const Vector3D from = {0.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f};
            const Vector3D to = {0.0f, BALL_HEIGHT_WITH_PLAYER, -distances[d]};
            const Vector3D center = {to.x, CATCH_CENTER_HEIGHT, to.z};
            BallInfo ball = loose_ball(from, ball_throw_velocity(from, to, speed, 0.25f));
            const float predicted = ball_ticks_to_reach(ball, NULL, center, CATCH_DISTANCE, 300);
            int ticks = 0;
            bool reached = false;
            for (; ticks <= 300; ticks++) {
                const float dx = ball.location.x - center.x;
                const float dy = ball.location.y - center.y;
                const float dz = ball.location.z - center.z;
                if (dx * dx + dy * dy + dz * dz <= CATCH_DISTANCE * CATCH_DISTANCE) {
                    reached = true;
                    break;
                }
                if (!ball.moving) break;
                ball_step(&ball, NULL, false);
            }
            if (reached) {
                ASSERT_FLOAT_EQ((float)ticks, predicted, 1e-4f, "ball_ticks_to_reach must match ball_step exactly");
            } else {
                ASSERT(!isfinite(predicted), "a throw that stops short reports INFINITY");
            }
        }
    }
    return TEST_PASSED;
}

// A bounce, against measured ones: hockey balls and baseballs on sand turf and artificial grass.
int test_bounce_keeps_the_measured_speed(void)
{
    const struct {
        float speed, degrees, kept;
    } bounces[] = {{14.0f, 43.0f, 0.61f}, {35.0f, 25.2f, 0.60f}, {35.0f, 35.0f, 0.52f}};

    for (int i = 0; i < 3; i++) {
        const float angle = bounces[i].degrees * (float)PI / 180.0f;
        const float v = METRES_PER_SECOND(bounces[i].speed);
        Vector3D velocity = {v * cosf(angle), -v * sinf(angle), 0.0f};
        surface_bounce(&velocity, (Vector3D){0.0f, 1.0f, 0.0f});
        ASSERT(velocity.y > 0.0f, "a bounce leaves the surface");
        ASSERT(fabsf(speed_of(velocity) / v - bounces[i].kept) < 0.06f, "a bounce must keep about the measured speed");
    }

    // A ball already leaving a surface is not struck by it, and one skimming it hardly slows.
    Vector3D leaving = {0.2f, 0.1f, 0.0f};
    surface_bounce(&leaving, (Vector3D){0.0f, 1.0f, 0.0f});
    ASSERT_FLOAT_EQ(0.1f, leaving.y, 1e-6f, "a ball leaving a surface is left alone");
    Vector3D skimming = {0.5f, -0.01f, 0.0f};
    surface_bounce(&skimming, (Vector3D){0.0f, 1.0f, 0.0f});
    ASSERT(skimming.x > 0.98f * 0.5f, "a ball skimming the ground keeps its speed along it");
    return TEST_PASSED;
}

// The roll, against the hockey turf's ramp test: a ball leaving the ramp at 3.7 m/s rolls at least ten metres.
int test_ball_rolls_as_on_a_hockey_turf(void)
{
    BallInfo ball = loose_ball((Vector3D){0.0f, BALL_RADIUS, 0.0f}, (Vector3D){METRES_PER_SECOND(3.7f), 0.0f, 0.0f});
    ball.on_ground = 1;
    while (ball.moving)
        ball_step(&ball, NULL, false);
    const float rolled = ball.location.x;
    ASSERT(rolled > 9.5f && rolled < 11.5f, "a rolling ball must stop after about ten metres");
    return TEST_PASSED;
}

// The ground is met where it is, not where the tick happens to end: bounds are judged there.
int test_ball_lands_exactly_where_it_touches(void)
{
    BallInfo ball = loose_ball((Vector3D){0.0f, 1.0f, 0.0f}, (Vector3D){0.8f, -0.3f, 0.0f});
    BallTouch touch = {0};
    float last_x = 0.0f;
    while (!touch.first_ground) {
        last_x = ball.location.x;
        touch = ball_step(&ball, NULL, false);
    }
    ASSERT_FLOAT_EQ(BALL_RADIUS, ball.location.y, 1e-6f, "the ball stands on the ground as it touches it");
    ASSERT(ball.location.x - last_x < 0.8f, "and has not flown on below it");
    ASSERT(touch.bounced && !touch.settled && ball.velocity.y > 0.0f, "a hard landing bounces");
    return TEST_PASSED;
}

// The law every prediction rests on: what the copy is found to do is what the ball then does.
int test_a_prediction_is_what_then_happens(void)
{
    ArenaGeometry arena;
    field_init_arena(&arena);
    BallInfo ball = loose_ball((Vector3D){0.0f, 0.9f, -1.0f}, (Vector3D){0.25f, 0.1f, -0.6f});
    ball.batted_in_flight = 1;
    const Vector3D landing = ball_landing_point(ball, &arena);
    const int falls_in = ball_ticks_to_fall_to(ball, 0.5f);

    bool landed = false;
    for (int tick = 1; ball.moving; tick++) {
        const float before = ball.location.y;
        const BallTouch touch = ball_step(&ball, &arena, false);
        if (tick == falls_in) ASSERT(ball.location.y <= 0.5f && before > 0.5f, "it falls to the height on that tick");
        if (touch.first_ground) {
            landed = true;
            ASSERT_FLOAT_EQ(landing.x, ball.location.x, 1e-6f, "it lands where it was predicted to");
            ASSERT_FLOAT_EQ(landing.z, ball.location.z, 1e-6f, "it lands where it was predicted to");
        }
    }
    ASSERT(landed, "the ball came down");
    return TEST_PASSED;
}

// A throw is aimed: hard athletic throws arrive flat in the hands, flatter the harder they are thrown; weak throws stay
// under the athletic loft cap and bounce naturally instead of lobbing sky-high; a gentle pallopoika toss uses a higher
// lob ceiling so it arches cleanly into the lukkari's glove in the air without bouncing on the ground.
int test_throw_comes_to_the_hands(void)
{
    const Vector3D from = {-11.7f, BALL_HEIGHT_WITH_PLAYER, -17.0f};
    const Vector3D hands = {21.0f, BALL_HEIGHT_WITH_PLAYER, -38.5f};
    const float athletic_loft = 0.25f;
    float last_loft = 10.0f;

    for (float speed = METRES_PER_SECOND(32.0f); speed < METRES_PER_SECOND(45.0f); speed += METRES_PER_SECOND(4.0f)) {
        const Vector3D v = ball_throw_velocity(from, hands, speed, athletic_loft);
        ASSERT_FLOAT_EQ(speed, speed_of(v), 1e-4f, "a throw leaves at the speed it is thrown with");
        const float loft = v.y / sqrtf(v.x * v.x + v.z * v.z);
        ASSERT(loft < last_loft, "a harder throw flies flatter");
        ASSERT(loft <= athletic_loft + 1e-4f, "a throw never launches steeper than its loft cap");
        last_loft = loft;

        BallInfo ball = loose_ball(from, v);
        while (ball.location.x < hands.x && !ball.flight_has_hit_ground)
            ball_step(&ball, NULL, false);
        ASSERT(fabsf(ball.location.y - hands.y) < 0.3f, "a throw comes to the height of the hands");
        ASSERT(fabsf(ball.location.z - hands.z) < 0.7f, "a throw comes to the base it was thrown to");
    }

    const Vector3D weak = ball_throw_velocity(from, hands, METRES_PER_SECOND(16.0f), athletic_loft);
    const float weak_loft = weak.y / sqrtf(weak.x * weak.x + weak.z * weak.z);
    ASSERT(weak_loft <= athletic_loft + 1e-4f, "a weak throw stays flat for a bounce rather than lobbing sky-high");
    ASSERT(-ball_landing_point(loose_ball(from, weak), NULL).z < 38.0f, "a throw too weak to carry bounces short");

    // Pallopoika's gentle toss arches cleanly into the lukkari's glove without hitting the ground.
    const Vector3D boy = {BALL_INIT_LOCATION_X, BALL_INIT_LOCATION_Y, BALL_INIT_LOCATION_Z};
    const Vector3D glove = {1.15f, BALL_HEIGHT_WITH_PLAYER, 0.0f};
    BallInfo toss = loose_ball(boy, ball_throw_velocity(boy, glove, BALL_INIT_SPEED, 0.80f));
    while (toss.location.x < glove.x && !toss.flight_has_hit_ground)
        ball_step(&toss, NULL, false);
    ASSERT(!toss.flight_has_hit_ground, "pallopoika toss arrives in the air without bouncing on the ground");
    ASSERT(fabsf(toss.location.y - glove.y) < 0.25f, "pallopoika toss arrives at glove height");
    return TEST_PASSED;
}
