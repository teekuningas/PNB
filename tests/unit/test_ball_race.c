#include "test_helpers.h"
#include "all_unit.h"
#include "ball_race.h"
#include "field_layout.h"
#include <math.h>
#include <string.h>

static BallInfo moving_ball(Vector3D loc, Vector3D vel)
{
    BallInfo b;
    memset(&b, 0, sizeof(b));
    b.location = loc;
    b.previous_location = loc;
    b.velocity = vel;
    b.moving = 1;
    b.visible = 1;
    b.holder = -1;
    b.released_by = -1;
    b.thrown_to = BASE_NONE;
    return b;
}

int test_ball_race_distance_from_rest(void)
{
    ASSERT_FLOAT_EQ(0.0f, ball_race_distance_from_rest(RUN_SPEED, 0.0f), 1e-6f, "zero ticks covers zero distance");
    // During acceleration phase: d = 0.5 * a * t^2
    const float d10 = ball_race_distance_from_rest(RUN_SPEED, 10.0f);
    ASSERT_FLOAT_EQ(0.5f * RUN_ACCEL_PER_TICK * 100.0f, d10, 1e-5f, "early sprint follows 0.5*a*t^2");
    // Past top speed: strictly less than v*t by half the ramp time
    const float d100 = ball_race_distance_from_rest(RUN_SPEED, 100.0f);
    ASSERT(d100 < RUN_SPEED * 100.0f && d100 > RUN_SPEED * 70.0f, "sustained sprint accounts for startup ramp");
    return TEST_PASSED;
}

int test_ball_race_ranks_closer_fielder_sooner_and_skips_ineligible(void)
{
    FieldPositions fp;
    field_init_positions(&fp);
    // Low line drive straight down the field at 25 m/s (0.50 m/tick).
    BallInfo ball = moving_ball((Vector3D){0.0f, 1.0f, -2.0f}, (Vector3D){0.0f, 0.04f, -0.50f});
    ball.batted_in_flight = 1;

    BallRaceBody bodies[3] = {
        {.location = {5.0f, 0.0f, -25.0f}, .speed = RUN_SPEED, .eligible = 1},
        {.location = {-18.0f, 0.0f, -60.0f}, .speed = RUN_SPEED, .eligible = 1},
        {.location = {0.0f, 0.0f, 15.0f}, .speed = RUN_SPEED, .eligible = 0}, // bench joker
    };
    BallMeeting meetings[3];
    ball_race_find_meetings(ball, &fp.arena, 2.75f, FENCE_OFFSET, bodies, 3, meetings);

    ASSERT(meetings[0].met_in_flight == 1, "nearby fielder intercepts ball in flight");
    ASSERT(meetings[0].ticks < meetings[1].ticks, "closer fielder meets the ball sooner than outfielder");
    ASSERT(meetings[2].ticks == 0.0f && meetings[2].met_in_flight == 0, "ineligible bench body is skipped");
    ASSERT(
        arena_point_inside(&fp.arena, meetings[0].point.x, meetings[0].point.z, FENCE_OFFSET - 1e-3f),
        "meeting point stays clamped inside arena fence inset"
    );
    return TEST_PASSED;
}

int test_ball_race_waits_for_high_fly_to_descend(void)
{
    FieldPositions fp;
    field_init_positions(&fp);
    // High pop-up straight above a fielder standing right under it.
    BallInfo ball = moving_ball((Vector3D){0.0f, 1.5f, -20.0f}, (Vector3D){0.0f, 0.28f, 0.0f});
    ball.batted_in_flight = 1;

    BallRaceBody body = {.location = {0.0f, 0.0f, -20.0f}, .speed = RUN_SPEED, .eligible = 1};
    BallMeeting meeting;
    ball_race_find_meetings(ball, &fp.arena, 2.75f, FENCE_OFFSET, &body, 1, &meeting);

    // At tick 1 ball is at y ~ 1.78 <= 2.75, so verify from above catch_top_height (y = 5.0m going up).
    BallInfo high = moving_ball((Vector3D){0.0f, 5.0f, -20.0f}, (Vector3D){0.0f, 0.15f, 0.0f});
    high.batted_in_flight = 1;
    ball_race_find_meetings(high, &fp.arena, 2.75f, FENCE_OFFSET, &body, 1, &meeting);
    ASSERT(meeting.ticks > 60.0f, "fielder under a high fly cannot meet it until it falls to catch height");
    ASSERT(meeting.met_in_flight == 1, "caught on descent while still moving");
    return TEST_PASSED;
}
