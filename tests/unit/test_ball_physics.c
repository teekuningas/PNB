#include "test_helpers.h"
#include "ball_physics.h"
#include "field.h"

int test_physics_apply_gravity_and_velocity(void)
{
    Vector3D vel = {0.25f, 0.15f, -0.40f};
    physics_apply_gravity(&vel, 1.0f);
    ASSERT_FLOAT_EQ(0.25f, vel.x, 1e-6f, "gravity leaves vx unchanged");
    ASSERT_FLOAT_EQ(0.15f - GRAVITY, vel.y, 1e-6f, "gravity subtracts GRAVITY * dt from vy");
    ASSERT_FLOAT_EQ(-0.40f, vel.z, 1e-6f, "gravity leaves vz unchanged");

    float vy_before = vel.y;
    physics_apply_gravity(&vel, 0.0f);
    ASSERT_FLOAT_EQ(vy_before, vel.y, 1e-6f, "dt = 0 leaves vy unchanged");

    physics_apply_gravity(&vel, 2.5f);
    ASSERT_FLOAT_EQ(vy_before - GRAVITY * 2.5f, vel.y, 1e-6f, "gravity scales linearly with dt");

    // NULL safety
    physics_apply_gravity(NULL, 1.0f);

    Vector3D pos = {1.0f, 2.0f, -3.0f};
    Vector3D step = {0.5f, -0.25f, 1.25f};
    physics_apply_velocity(&pos, &step);
    ASSERT_FLOAT_EQ(1.5f, pos.x, 1e-6f, "velocity integrates x");
    ASSERT_FLOAT_EQ(1.75f, pos.y, 1e-6f, "velocity integrates y");
    ASSERT_FLOAT_EQ(-1.75f, pos.z, 1e-6f, "velocity integrates z");

    // NULL safety
    physics_apply_velocity(NULL, &step);
    physics_apply_velocity(&pos, NULL);
    ASSERT_FLOAT_EQ(1.5f, pos.x, 1e-6f, "NULL velocity leaves position unchanged");

    return TEST_PASSED;
}
