#include "test_helpers.h"
#include "all_unit.h"
#include "scene_light.h"
#include <math.h>
#include <stddef.h>

#define ASSERT_NEAR(expected, actual, tol, msg)                                                                        \
    do {                                                                                                               \
        float _e = (expected);                                                                                         \
        float _a = (actual);                                                                                           \
        if (fabsf(_e - _a) > (tol)) {                                                                                  \
            printf("  FAIL: %s (expected %.6f, got %.6f)\n", (msg), _e, _a);                                           \
            return TEST_FAILED;                                                                                        \
        }                                                                                                              \
    } while (0)

int test_scene_light_sun_dir_and_summer_evening(void)
{
    Vector3D south = scene_light_sun_dir(0.0f, 0.0f);
    ASSERT_NEAR(0.0f, south.x, 1e-5f, "az=0 el=0 x");
    ASSERT_NEAR(0.0f, south.y, 1e-5f, "az=0 el=0 y");
    ASSERT_NEAR(1.0f, south.z, 1e-5f, "az=0 el=0 z");

    Vector3D right = scene_light_sun_dir(90.0f, 0.0f);
    ASSERT_NEAR(1.0f, right.x, 1e-5f, "az=90 el=0 x");
    ASSERT_NEAR(0.0f, right.y, 1e-5f, "az=90 el=0 y");
    ASSERT_NEAR(0.0f, right.z, 1e-5f, "az=90 el=0 z");

    Vector3D zenith = scene_light_sun_dir(45.0f, 90.0f);
    ASSERT_NEAR(0.0f, zenith.x, 1e-5f, "el=90 x");
    ASSERT_NEAR(1.0f, zenith.y, 1e-5f, "el=90 y");
    ASSERT_NEAR(0.0f, zenith.z, 1e-5f, "el=90 z");

    SceneLight evening = scene_light_summer_evening();
    float len = sqrtf(
        evening.sun_dir.x * evening.sun_dir.x + evening.sun_dir.y * evening.sun_dir.y +
        evening.sun_dir.z * evening.sun_dir.z
    );
    ASSERT_NEAR(1.0f, len, 1e-5f, "summer evening sun_dir is unit length");
    ASSERT_TRUE(evening.sun_dir.z > 0.0f, "sun sits behind the batting view (+Z)");
    ASSERT_TRUE(evening.sun_dir.x > 0.0f, "sun sits to the right of the batting view (+X)");
    ASSERT_TRUE(evening.sun_dir.y > 0.25f && evening.sun_dir.y < 0.60f, "low summer-evening elevation");
    ASSERT_TRUE(evening.haze_start > 0.0f && evening.haze_end > evening.haze_start, "haze range ordered");
    ASSERT_TRUE(evening.haze_max > 0.0f && evening.haze_max < 1.0f, "haze_max in (0, 1)");
    ASSERT_TRUE(evening.shadow_opacity > 0.0f && evening.shadow_opacity < 1.0f, "shadow_opacity in (0, 1)");

    return TEST_PASSED;
}

int test_scene_light_eval_and_planar_shadow(void)
{
    SceneLight light = scene_light_summer_evening();

    // Facing the sun receives strictly more light than facing opposite it.
    LightColor lit = scene_light_eval(&light, light.sun_dir);
    Vector3D away = {-light.sun_dir.x, -light.sun_dir.y, -light.sun_dir.z};
    LightColor dark = scene_light_eval(&light, away);
    ASSERT_TRUE(lit.r > dark.r && lit.g > dark.g && lit.b > dark.b, "sun-facing side is brighter than shadow side");

    // Upward normal gets pure sky_ambient + sun_color * sun_dir.y.
    LightColor up = scene_light_eval(&light, (Vector3D){0.0f, 3.0f, 0.0f});
    ASSERT_NEAR(light.sky_ambient.r + light.sun_color.r * light.sun_dir.y, up.r, 1e-5f, "up normal red");
    ASSERT_NEAR(light.sky_ambient.g + light.sun_color.g * light.sun_dir.y, up.g, 1e-5f, "up normal green");
    ASSERT_NEAR(light.sky_ambient.b + light.sun_color.b * light.sun_dir.y, up.b, 1e-5f, "up normal blue");

    // Downward normal gets pure ground_ambient (sun is above horizon so ndotl == 0).
    LightColor down = scene_light_eval(&light, (Vector3D){0.0f, -1.0f, 0.0f});
    ASSERT_NEAR(light.ground_ambient.r, down.r, 1e-5f, "down normal red");
    ASSERT_NEAR(light.ground_ambient.g, down.g, 1e-5f, "down normal green");
    ASSERT_NEAR(light.ground_ambient.b, down.b, 1e-5f, "down normal blue");

    // NULL light degrades safely to neutral white.
    LightColor fallback = scene_light_eval(NULL, (Vector3D){0.0f, 1.0f, 0.0f});
    ASSERT_NEAR(1.0f, fallback.r, 1e-5f, "NULL light fallback red");

    // Planar shadow projection onto y = 0.012 along sun_dir.
    const float plane_y = 0.012f;
    Vector3D head = {2.0f, 1.812f, -5.0f};
    Vector3D projected = scene_light_project_shadow(&light, head, plane_y);
    float h = head.y - plane_y;
    ASSERT_NEAR(head.x - (light.sun_dir.x / light.sun_dir.y) * h, projected.x, 1e-4f, "shadow x along sun");
    ASSERT_NEAR(plane_y, projected.y, 1e-5f, "shadow lands on plane_y");
    ASSERT_NEAR(head.z - (light.sun_dir.z / light.sun_dir.y) * h, projected.z, 1e-4f, "shadow z along sun");
    ASSERT_TRUE(projected.x < head.x && projected.z < head.z, "behind-right sun casts shadow forward-left");

    // Vertices at or below plane_y stay pinned in XZ (never slide backward toward the sun).
    Vector3D sole = {2.0f, -0.02f, -5.0f};
    Vector3D pinned = scene_light_project_shadow(&light, sole, plane_y);
    ASSERT_NEAR(sole.x, pinned.x, 1e-5f, "below-plane vertex stays pinned in x");
    ASSERT_NEAR(plane_y, pinned.y, 1e-5f, "below-plane vertex clamps to plane_y");
    ASSERT_NEAR(sole.z, pinned.z, 1e-5f, "below-plane vertex stays pinned in z");

    return TEST_PASSED;
}
