#include "test_helpers.h"
#include "foundation.h"
#include "field.h"
#include "pitching_physics.h"
#include "actions_pure/batting_physics.h"
#include "ball_physics.h"
#include <stdio.h>
#include <math.h>

int test_pitch_velocity_from_aim(void)
{

    // direction 0 -> straight up over the plate (dx = 0); power sets the toss height (dy); dz always 0.
    Vector3D v = pitch_velocity_from_aim(0.0f, 0.0f);
    ASSERT_FLOAT_EQ(0.0f, v.x, 0.001f, "dir 0 -> dx 0 (on the plate)");
    ASSERT_FLOAT_EQ(PITCH_BASE_SPEED, v.y, 0.001f, "power 0 -> dy = base speed");
    ASSERT_FLOAT_EQ(0.0f, v.z, 0.001f, "dz is always 0");

    // full power + full positive direction
    v = pitch_velocity_from_aim(1.0f, 1.0f);
    ASSERT_FLOAT_EQ(PITCH_ANGLE_CONSTANT, v.x, 0.001f, "dir 1 -> dx = angle constant");
    ASSERT_FLOAT_EQ(PITCH_BASE_SPEED + PITCH_POWER_CONSTANT, v.y, 0.001f, "power 1 -> dy = base + power");

    // negative direction mirrors
    v = pitch_velocity_from_aim(0.5f, -1.0f);
    ASSERT_FLOAT_EQ(-PITCH_ANGLE_CONSTANT, v.x, 0.001f, "dir -1 -> dx = -angle constant");

    // out-of-range inputs clamp to [0,1] / [-1,1]
    v = pitch_velocity_from_aim(2.0f, 5.0f);
    ASSERT_FLOAT_EQ(PITCH_BASE_SPEED + PITCH_POWER_CONSTANT, v.y, 0.001f, "power clamps to 1");
    ASSERT_FLOAT_EQ(PITCH_ANGLE_CONSTANT, v.x, 0.001f, "direction clamps to 1");

    return TEST_PASSED;
}

// §23: even the lowest pitch rises 1.10 m above the head of a 1.80 m pitcher (the 2027 rule), and no higher than it
// must, so the low pitch is as low as the rules let it be. It stays up long enough for the batter's sixty-tick swing.
int test_pitch_minimum_height_meets_rule_23_floor(void)
{
    BallInfo ball = {
        .location = {0.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f}, .velocity = pitch_velocity_from_aim(0.0f, 0.0f), .moving = 1
    };
    ASSERT(ball_ticks_to_fall_to(ball, BAT_CONTACT_HEIGHT) > 60, "the lowest pitch must leave time for a swing");

    float peak = 0.0f;
    for (; ball.velocity.y > 0.0f; ball_step(&ball, NULL, false)) {
        peak = ball.location.y;
    }
    ASSERT(peak >= 2.90f, "the lowest pitch must rise 1.10 m above the pitcher's head");
    ASSERT(peak < 2.95f, "and the rule, not we, says how low a pitch may be");
    return TEST_PASSED;
}
