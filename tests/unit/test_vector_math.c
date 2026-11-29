#include "test_helpers.h"
#include "vector_math.h"

int test_vec3_distances_and_thresholds(void)
{
    const Vector3D a = {1.0f, 100.0f, 2.0f};
    const Vector3D b = {4.0f, -50.0f, 6.0f};
    ASSERT_FLOAT_EQ(5.0f, vec3_distance_xz(&a, &b), 1e-5f, "3-4-5 xz distance ignores y");

    const Vector3D v3d = {0.0f, 3.0f, 4.0f};
    ASSERT_EQ(1, vec3_is_small_enough_sphere(&v3d, 5.01f), "sphere check passes strictly inside limit");
    ASSERT_EQ(0, vec3_is_small_enough_sphere(&v3d, 5.0f), "sphere check is strict (< limit)");

    // Circle checks ignore y
    const Vector3D tall = {3.0f, 999.0f, 4.0f};
    ASSERT_EQ(1, vec3_is_small_enough_circle_xz_v(&tall, 5.01f), "circle_xz_v ignores y");
    ASSERT_EQ(0, vec3_is_small_enough_circle_xz_v(&tall, 5.0f), "circle_xz_v is strict (< limit)");
    ASSERT_EQ(1, vec3_is_small_enough_circle_xz(3.0f, 4.0f, 5.01f), "circle_xz passes inside limit");
    ASSERT_EQ(0, vec3_is_small_enough_circle_xz(3.0f, 4.0f, 5.0f), "circle_xz is strict (< limit)");

    return TEST_PASSED;
}

int test_vec3_setters_and_adders(void)
{
    Vector3D v = {0};
    vec3_set_xyz(&v, 1.5f, 2.5f, -3.5f);
    ASSERT_FLOAT_EQ(1.5f, v.x, 1e-6f, "set_xyz sets x");
    ASSERT_FLOAT_EQ(2.5f, v.y, 1e-6f, "set_xyz sets y");
    ASSERT_FLOAT_EQ(-3.5f, v.z, 1e-6f, "set_xyz sets z");

    Vector3D copy = {0};
    vec3_set_from_vector(&copy, &v);
    ASSERT_FLOAT_EQ(1.5f, copy.x, 1e-6f, "set_from_vector copies x");
    ASSERT_FLOAT_EQ(2.5f, copy.y, 1e-6f, "set_from_vector copies y");
    ASSERT_FLOAT_EQ(-3.5f, copy.z, 1e-6f, "set_from_vector copies z");

    vec3_set_xz(&copy, 7.0f, -8.0f);
    ASSERT_FLOAT_EQ(7.0f, copy.x, 1e-6f, "set_xz sets x");
    ASSERT_FLOAT_EQ(2.5f, copy.y, 1e-6f, "set_xz preserves y");
    ASSERT_FLOAT_EQ(-8.0f, copy.z, 1e-6f, "set_xz sets z");

    vec3_add_xz(&copy, -2.0f, 3.0f);
    ASSERT_FLOAT_EQ(5.0f, copy.x, 1e-6f, "add_xz adds x");
    ASSERT_FLOAT_EQ(2.5f, copy.y, 1e-6f, "add_xz preserves y");
    ASSERT_FLOAT_EQ(-5.0f, copy.z, 1e-6f, "add_xz adds z");

    return TEST_PASSED;
}
