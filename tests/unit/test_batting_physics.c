#include "test_helpers.h"
#include "all_unit.h"
#include <math.h>
#include "batting_physics.h"

// Heading and loft are two answers to two questions: a lofted ball goes where it was aimed, as fast as it was hit.
int test_batted_ball_velocity(void)
{
    const float speed = hit_speed(1.0f, 3);
    for (float loft = -0.4f; loft < 1.0f; loft += 0.2f) {
        for (float heading = -0.6f; heading < 0.7f; heading += 0.3f) {
            const Vector3D v = batted_ball_velocity(heading, loft, speed);
            ASSERT_FLOAT_EQ(heading, atan2f(v.x, -v.z), 1e-5f, "loft must not turn the ball off its heading");
            ASSERT_FLOAT_EQ(loft, atan2f(v.y, sqrtf(v.x * v.x + v.z * v.z)), 1e-5f, "nor heading change its loft");
            ASSERT_FLOAT_EQ(speed, sqrtf(v.x * v.x + v.y * v.y + v.z * v.z), 1e-5f, "nor either its speed");
        }
    }
    return TEST_PASSED;
}

int test_hit_speed_follows_power_and_rating(void)
{
    ASSERT_FLOAT_EQ(43.4f, 50.0f * hit_speed(1.0f, 3), 0.01f, "a middling batter's full swing");
    ASSERT_FLOAT_EQ(49.4f, 50.0f * hit_speed(1.0f, 5), 0.01f, "the strongest batter's full swing");
    ASSERT_FLOAT_EQ(0.5f * hit_speed(1.0f, 4), hit_speed(0.5f, 4), 1e-6f, "half the power is half the speed");
    ASSERT_FLOAT_EQ(hit_speed(1.0f, 3), hit_speed(1.0f, 0), 1e-6f, "a batter nobody rated is a middling one");
    return TEST_PASSED;
}
