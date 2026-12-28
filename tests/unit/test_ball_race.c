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

static const CatchReach REACH = {.height = 0.95f, .radius = 1.80f};

int test_ball_race_ranks_closer_fielder_sooner_and_skips_ineligible(void)
{
    FieldPositions fp;
    field_init_positions(&fp);
    // Low line drive straight down the field at 25 m/s (0.50 m/tick).
    BallInfo ball = moving_ball((Vector3D){0.0f, 1.0f, -2.0f}, (Vector3D){0.0f, 0.04f, -0.50f});
    ball.batted_in_flight = 1;

    BallRaceBody bodies[3] = {
        {.location = {3.0f, 0.0f, -12.0f}, .speed = RUN_SPEED, .eligible = 1},
        {.location = {-18.0f, 0.0f, -60.0f}, .speed = RUN_SPEED, .eligible = 1},
        {.location = {0.0f, 0.0f, 15.0f}, .speed = RUN_SPEED, .eligible = 0}, // bench joker
    };
    BallMeeting meetings[3];
    ball_race_find_meetings(ball, &fp.arena, REACH, FENCE_OFFSET, bodies, 3, meetings);

    ASSERT(meetings[0].on_the_fly, "nearby fielder intercepts ball in flight");
    ASSERT(meetings[0].ticks < meetings[1].ticks, "closer fielder meets the ball sooner than outfielder");
    ASSERT(meetings[2].ticks == 0.0f && !meetings[2].on_the_fly, "ineligible bench body is skipped");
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
    ball_race_find_meetings(ball, &fp.arena, REACH, FENCE_OFFSET, &body, 1, &meeting);

    ASSERT_FLOAT_EQ(1.0f, meeting.ticks, 1e-6f, "a ball leaving through his reach is his at once");

    // From 5 m and still rising it is out of anybody's reach until it comes down.
    BallInfo high = moving_ball((Vector3D){0.0f, 5.0f, -20.0f}, (Vector3D){0.0f, 0.15f, 0.0f});
    high.batted_in_flight = 1;
    ball_race_find_meetings(high, &fp.arena, REACH, FENCE_OFFSET, &body, 1, &meeting);
    ASSERT(meeting.ticks > 60.0f, "fielder under a high fly cannot meet it until it falls to catch height");
    ASSERT(meeting.on_the_fly, "caught on descent while still moving");
    return TEST_PASSED;
}

// A steady runner is late by exactly the moment he waits: the race is a distance over a speed.
int test_ball_race_delay_costs_exactly_the_wait(void)
{
    FieldPositions fp;
    field_init_positions(&fp);
    const BallInfo dead = {.location = {0.0f, BALL_RADIUS, -30.0f}, .holder = -1}; // lies on the grass

    const BallRaceBody bodies[2] = {
        {.location = {12.0f, 0.0f, -30.0f}, .speed = RUN_SPEED, .eligible = 1},
        {.location = {12.0f, 0.0f, -30.0f}, .speed = RUN_SPEED, .delay = 25, .eligible = 1},
    };
    BallMeeting meetings[2];
    ball_race_find_meetings(dead, &fp.arena, REACH, FENCE_OFFSET, bodies, 2, meetings);
    ASSERT(meetings[0].ticks > 0.0f, "somebody 12 m away has to run to it");
    ASSERT_FLOAT_EQ(25.0f, meetings[1].ticks - meetings[0].ticks, 1e-4f, "waiting 25 ticks costs 25 ticks");
    return TEST_PASSED;
}
