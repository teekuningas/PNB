#include "test_helpers.h"
#include "all_unit.h"
#include "mat4.h"
#include <math.h>

#define ASSERT_NEAR(expected, actual, tol, msg)                                                                        \
    do {                                                                                                               \
        float _e = (expected);                                                                                         \
        float _a = (actual);                                                                                           \
        if (fabsf(_e - _a) > (tol)) {                                                                                  \
            printf("  FAIL: %s (expected %.6f, got %.6f)\n", (msg), _e, _a);                                           \
            return TEST_FAILED;                                                                                        \
        }                                                                                                              \
    } while (0)

int test_mat4_trs_and_multiplication_order(void)
{
    Mat4 id = mat4_identity();
    Vector3D p = {1.0f, 2.0f, 3.0f};
    Vector3D pid = mat4_transform_point(id, p);
    ASSERT_NEAR(1.0f, pid.x, 1e-5f, "identity x");
    ASSERT_NEAR(2.0f, pid.y, 1e-5f, "identity y");
    ASSERT_NEAR(3.0f, pid.z, 1e-5f, "identity z");

    // Rotate (1, 0, 0) +90 deg around Y -> (0, 0, -1), scale by (2, 3, 4) -> (0, 0, -4), translate by (10, 5, 1)
    Mat4 m = mat4_mul(mat4_mul(mat4_translate(10.0f, 5.0f, 1.0f), mat4_scale(2.0f, 3.0f, 4.0f)), mat4_rotate_y(90.0f));
    Vector3D out = mat4_transform_point(m, (Vector3D){1.0f, 0.0f, 0.0f});
    ASSERT_NEAR(10.0f, out.x, 1e-5f, "TRS x");
    ASSERT_NEAR(5.0f, out.y, 1e-5f, "TRS y");
    ASSERT_NEAR(-3.0f, out.z, 1e-5f, "TRS z");

    // Verify X and Z rotations right-hand rule: +90 around X sends (0, 1, 0) -> (0, 0, 1); +90 around Z sends (1,0,0)
    // -> (0,1,0)
    Vector3D rx = mat4_transform_point(mat4_rotate_x(90.0f), (Vector3D){0.0f, 1.0f, 0.0f});
    ASSERT_NEAR(0.0f, rx.x, 1e-5f, "rotX x");
    ASSERT_NEAR(0.0f, rx.y, 1e-5f, "rotX y");
    ASSERT_NEAR(1.0f, rx.z, 1e-5f, "rotX z");

    Vector3D rz = mat4_transform_point(mat4_rotate_z(90.0f), (Vector3D){1.0f, 0.0f, 0.0f});
    ASSERT_NEAR(0.0f, rz.x, 1e-5f, "rotZ x");
    ASSERT_NEAR(1.0f, rz.y, 1e-5f, "rotZ y");
    ASSERT_NEAR(0.0f, rz.z, 1e-5f, "rotZ z");

    return TEST_PASSED;
}

int test_mat4_projections_and_look_at(void)
{
    // 2D ortho (0..1920, 1080..0): top-left (0,0) -> (-1, +1), bottom-right (1920,1080) -> (+1, -1)
    Mat4 ortho = mat4_ortho(0.0f, 1920.0f, 1080.0f, 0.0f, -1.0f, 1.0f);
    Vector3D tl = mat4_transform_point(ortho, (Vector3D){0.0f, 0.0f, 0.0f});
    Vector3D br = mat4_transform_point(ortho, (Vector3D){1920.0f, 1080.0f, 0.0f});
    ASSERT_NEAR(-1.0f, tl.x, 1e-5f, "ortho top-left x");
    ASSERT_NEAR(1.0f, tl.y, 1e-5f, "ortho top-left y");
    ASSERT_NEAR(1.0f, br.x, 1e-5f, "ortho bottom-right x");
    ASSERT_NEAR(-1.0f, br.y, 1e-5f, "ortho bottom-right y");

    // Look-at from (0, 0, 10) toward origin with up=(0, 1, 0): origin maps to (0, 0, -10)
    Mat4 view = mat4_look_at((Vector3D){0.0f, 0.0f, 10.0f}, (Vector3D){0.0f, 0.0f, 0.0f}, (Vector3D){0.0f, 1.0f, 0.0f});
    Vector3D origin_v = mat4_transform_point(view, (Vector3D){0.0f, 0.0f, 0.0f});
    ASSERT_NEAR(0.0f, origin_v.x, 1e-5f, "look_at origin x");
    ASSERT_NEAR(0.0f, origin_v.y, 1e-5f, "look_at origin y");
    ASSERT_NEAR(-10.0f, origin_v.z, 1e-5f, "look_at origin z");

    // Perspective: z = -z_near maps to NDC z = -1, z = -z_far maps to NDC z = +1
    Mat4 persp = mat4_perspective(45.0f, 16.0f / 9.0f, 0.1f, 250.0f);
    float z_near = -0.1f;
    float clip_near_z = persp.m[10] * z_near + persp.m[14];
    float clip_near_w = persp.m[11] * z_near;
    ASSERT_NEAR(-1.0f, clip_near_z / clip_near_w, 1e-4f, "perspective near plane -> NDC -1");

    float z_far = -250.0f;
    float clip_far_z = persp.m[10] * z_far + persp.m[14];
    float clip_far_w = persp.m[11] * z_far;
    ASSERT_NEAR(1.0f, clip_far_z / clip_far_w, 1e-4f, "perspective far plane -> NDC +1");

    return TEST_PASSED;
}

int test_mat4_normal_matrix_handles_non_uniform_scale(void)
{
    // Matches OpenGL's inverse-transpose gl_NormalMatrix: scale (2, 0.5, 4) scales normals by (0.5, 2, 0.25)
    Mat4 scaled = mat4_scale(2.0f, 0.5f, 4.0f);
    Mat3 nm = mat4_normal_matrix(scaled);
    Vector3D ny = mat3_transform_vec(nm, (Vector3D){0.0f, 1.0f, 0.0f});
    ASSERT_NEAR(0.0f, ny.x, 1e-5f, "scaled normal x");
    ASSERT_NEAR(2.0f, ny.y, 1e-5f, "scaled normal y = 1/sy");
    ASSERT_NEAR(0.0f, ny.z, 1e-5f, "scaled normal z");

    // Fence transform: scale (2, 1.5, 1) * rotate_x(90) turns plane normal (0, 1, 0) into (0, 0, 1)
    Mat4 fence = mat4_mul(mat4_scale(2.0f, 1.5f, 1.0f), mat4_rotate_x(90.0f));
    Vector3D fn = mat3_transform_vec(mat4_normal_matrix(fence), (Vector3D){0.0f, 1.0f, 0.0f});
    ASSERT_NEAR(0.0f, fn.x, 1e-5f, "fence normal x");
    ASSERT_NEAR(0.0f, fn.y, 1e-5f, "fence normal y");
    ASSERT_NEAR(1.0f, fn.z, 1e-5f, "fence normal z");

    // Degenerate zero-scale matrix safely returns 3x3 identity instead of NaN
    Mat3 deg = mat4_normal_matrix(mat4_scale(0.0f, 0.0f, 0.0f));
    ASSERT_NEAR(1.0f, deg.m[0], 1e-5f, "singular fallback m00");
    ASSERT_NEAR(1.0f, deg.m[4], 1e-5f, "singular fallback m11");
    ASSERT_NEAR(1.0f, deg.m[8], 1e-5f, "singular fallback m22");

    return TEST_PASSED;
}

int test_render_compute_viewport_aspect_ratios(void)
{
    const float aspect = 16.0f / 9.0f;

    // Exact 16:9 fills full framebuffer with zero bars
    ViewportRect exact = render_compute_viewport(1920, 1080, aspect);
    ASSERT_EQ(0, exact.x, "16:9 x");
    ASSERT_EQ(0, exact.y, "16:9 y");
    ASSERT_EQ(1920, exact.width, "16:9 width");
    ASSERT_EQ(1080, exact.height, "16:9 height");

    // Ultrawide 2560x1080 -> pillarboxed to 1920x1080 centered at x=320
    ViewportRect wide = render_compute_viewport(2560, 1080, aspect);
    ASSERT_EQ(320, wide.x, "ultrawide pillarbox x");
    ASSERT_EQ(0, wide.y, "ultrawide pillarbox y");
    ASSERT_EQ(1920, wide.width, "ultrawide width");
    ASSERT_EQ(1080, wide.height, "ultrawide height");

    // 4:3 1600x1200 -> letterboxed to 1600x900 centered at y=150
    ViewportRect tall = render_compute_viewport(1600, 1200, aspect);
    ASSERT_EQ(0, tall.x, "4:3 letterbox x");
    ASSERT_EQ(150, tall.y, "4:3 letterbox y");
    ASSERT_EQ(1600, tall.width, "4:3 width");
    ASSERT_EQ(900, tall.height, "4:3 height");

    // Degenerate zero dimensions (e.g. minimized window) return empty rect safely
    ViewportRect zero = render_compute_viewport(0, 0, aspect);
    ASSERT_EQ(0, zero.width, "zero fb width");
    ASSERT_EQ(0, zero.height, "zero fb height");

    return TEST_PASSED;
}

int test_render_adaptive_aspect_and_hor_plus_fov(void)
{
    const float min_a = 4.0f / 3.0f;
    const float max_a = 16.0f / 9.0f;

    // Clamping preserves [4:3, 16:9] and handles ultrawide, portrait, and degenerate zero sizes
    ASSERT_NEAR(max_a, render_clamp_aspect(1920, 1080, min_a, max_a), 1e-5f, "16:9 stays 16:9");
    ASSERT_NEAR(max_a, render_clamp_aspect(2560, 1080, min_a, max_a), 1e-5f, "ultrawide clamps to 16:9");
    ASSERT_NEAR(min_a, render_clamp_aspect(1600, 1200, min_a, max_a), 1e-5f, "4:3 stays 4:3");
    ASSERT_NEAR(min_a, render_clamp_aspect(800, 1200, min_a, max_a), 1e-5f, "tall portrait clamps to 4:3");
    ASSERT_NEAR(1.5f, render_clamp_aspect(1500, 1000, min_a, max_a), 1e-5f, "3:2 fills natively");
    ASSERT_NEAR(max_a, render_clamp_aspect(0, 0, min_a, max_a), 1e-5f, "zero dims fall back to max_aspect");

    // Hor+ vertical FOV: exact 45 deg at 16:9, wider vertical FOV at 4:3 with identical horizontal FOV
    float fovy_wide = render_fovy_for_aspect(45.0f, max_a, max_a);
    ASSERT_NEAR(45.0f, fovy_wide, 1e-4f, "16:9 keeps exact 45 deg vertical FOV");

    float fovy_43 = render_fovy_for_aspect(45.0f, max_a, min_a);
    ASSERT(fovy_43 > 55.0f && fovy_43 < 60.0f, "4:3 expands vertical FOV smoothly (~57.8 deg)");
    float deg_to_rad = 3.14159265358979323846f / 180.0f;
    float tan_hx_169 = tanf(45.0f * 0.5f * deg_to_rad) * max_a;
    float tan_hx_43 = tanf(fovy_43 * 0.5f * deg_to_rad) * min_a;
    ASSERT_NEAR(tan_hx_169, tan_hx_43, 1e-4f, "horizontal FOV stays identical between 16:9 and 4:3");

    // Square-pixel 2D vertical bounds: [0, 1080] at 16:9, [-180, 1260] (height 1440) at 4:3
    float top = 0.0f;
    float bottom = 0.0f;
    render_compute_2d_bounds(1920.0f, 1080.0f, max_a, &top, &bottom);
    ASSERT_NEAR(0.0f, top, 1e-3f, "16:9 2D top is 0");
    ASSERT_NEAR(1080.0f, bottom, 1e-3f, "16:9 2D bottom is 1080");

    render_compute_2d_bounds(1920.0f, 1080.0f, min_a, &top, &bottom);
    ASSERT_NEAR(-180.0f, top, 1e-2f, "4:3 2D top is -180");
    ASSERT_NEAR(1260.0f, bottom, 1e-2f, "4:3 2D bottom is 1260");
    ASSERT_NEAR(1440.0f, bottom - top, 1e-2f, "4:3 2D total height is 1440 (square pixels at 1920 wide)");

    return TEST_PASSED;
}
