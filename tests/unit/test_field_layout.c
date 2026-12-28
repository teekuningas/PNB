#include "test_helpers.h"
#include "field_layout.h"
#include "field.h"

int test_field_init_positions_geometry(void)
{
    FieldPositions fp;
    field_init_positions(&fp);

    ASSERT_FLOAT_EQ(0.0f, fp.pitch_plate.x, 1e-6f, "pitch plate x is origin");
    ASSERT_FLOAT_EQ(0.0f, fp.pitch_plate.z, 1e-6f, "pitch plate z is origin");
    ASSERT_FLOAT_EQ(0.0f, fp.pitch_plate.y, 1e-6f, "pitch plate y sits on ground level");

    // Official men's 42 m x 96 m field geometry checks.
    ASSERT_FLOAT_EQ(42.0f, fp.back_right_point.x - fp.back_left_point.x, 1e-4f, "men's field is 42 m wide");
    ASSERT_FLOAT_EQ(96.0f, HOME_LINE_Z - fp.back_left_point.z, 1e-4f, "men's field is 96 m deep from kotiraja");
    ASSERT_FLOAT_EQ(32.0f, HOME_LINE_Z - fp.left_point.z, 1e-4f, "field reaches full 42 m width at 32 m depth");
    ASSERT_FLOAT_EQ(-11.70f, fp.first_base.x, 1e-4f, "1st base centre is 11.70 m across");
    ASSERT_FLOAT_EQ(17.00f, HOME_LINE_Z - fp.first_base.z, 1e-4f, "1st base centre is 17.00 m deep");
    ASSERT_FLOAT_EQ(21.0f, fp.second_base.x, 1e-4f, "2nd base centre lies on +21 m sideline");
    ASSERT_FLOAT_EQ(38.50f, HOME_LINE_Z - fp.second_base.z, 1e-4f, "2nd & 3rd base centres sit at 38.5 m depth");
    ASSERT_FLOAT_EQ(-fp.third_base_run.x, fp.second_base_run.x, 1e-6f, "2nd and 3rd base runners are symmetric in x");
    ASSERT_FLOAT_EQ(fp.third_base_run.z, fp.second_base_run.z, 1e-6f, "2nd and 3rd base share z");
    ASSERT_FLOAT_EQ(-6.0f, fp.home_run_point.x, 1e-6f, "kotipolku meets kotiraja 6 m left of centre");
    ASSERT_FLOAT_EQ(HOME_LINE_Z, fp.home_run_point.z, 1e-6f, "home run point z lies on HOME_LINE_Z");

    // ArenaGeometry initialized cleanly alongside FieldPositions.
    ASSERT_EQ(8, fp.arena.wall_count, "default arena has 8 convex perimeter wall segments");
    ASSERT_TRUE(fp.arena.obstacle_count >= 14, "default arena defines coarse stand, roof, and scoreboard obstacles");
    ASSERT_EQ(1, arena_point_inside(&fp.arena, 0.0f, 0.0f, FENCE_OFFSET), "home plate is inside arena");
    ASSERT_EQ(
        1, arena_point_inside(&fp.arena, ARENA_LEFT_WALL_X + 1.5f, ARENA_BACK_BOARD_Z + 1.5f, FENCE_OFFSET),
        "back-left corner inside arena"
    );
    ASSERT_EQ(
        0, arena_point_inside(&fp.arena, ARENA_LEFT_WALL_X - 1.0f, -35.0f, 0.0f),
        "point past left wall is outside arena"
    );
    ASSERT_EQ(0, arena_point_inside(&fp.arena, 32.0f, 15.0f, 0.0f), "point behind right angled corner is outside");
    ASSERT_EQ(0, arena_point_inside(&fp.arena, -32.0f, 15.0f, 0.0f), "point behind left angled corner is outside");

    // Clamping pulls exterior points cleanly back inside every straight and angled wall.
    Vector3D clamped_corner = arena_clamp_point(&fp.arena, (Vector3D){40.0f, 2.0f, 16.0f}, FENCE_OFFSET);
    ASSERT_EQ(
        1, arena_point_inside(&fp.arena, clamped_corner.x, clamped_corner.z, FENCE_OFFSET - 1e-3f),
        "clamped corner point sits inside inset arena"
    );
    ASSERT_FLOAT_EQ(2.0f, clamped_corner.y, 1e-6f, "clamping preserves y");

    return TEST_PASSED;
}

int test_field_boundary_point_along_rays_and_clamping(void)
{
    ArenaGeometry arena;
    field_init_arena(&arena);

    const float minX = ARENA_LEFT_WALL_X + FENCE_OFFSET;
    const float maxX = ARENA_RIGHT_WALL_X - FENCE_OFFSET;
    const float minZ = ARENA_BACK_BOARD_Z + FENCE_OFFSET;
    const float maxZ = ARENA_MAIN_FRONT_Z - FENCE_OFFSET;

    const Vector3D center = {0.0f, BALL_HEIGHT_WITH_PLAYER, -30.0f};

    // Cardinal rays reach each inset arena wall exactly.
    Vector3D right = field_boundary_point_along(&arena, &center, 1.0f, 0.0f);
    ASSERT_FLOAT_EQ(maxX, right.x, 1e-4f, "+x ray stops at right inset wall");
    ASSERT_FLOAT_EQ(center.z, right.z, 1e-4f, "+x ray preserves z");

    Vector3D left = field_boundary_point_along(&arena, &center, -1.0f, 0.0f);
    ASSERT_FLOAT_EQ(minX, left.x, 1e-4f, "-x ray stops at left inset wall");
    ASSERT_FLOAT_EQ(center.z, left.z, 1e-4f, "-x ray preserves z");

    Vector3D back = field_boundary_point_along(&arena, &center, 0.0f, -1.0f);
    ASSERT_FLOAT_EQ(center.x, back.x, 1e-4f, "-z ray preserves x");
    ASSERT_FLOAT_EQ(minZ, back.z, 1e-4f, "-z ray stops at back inset board");

    Vector3D front = field_boundary_point_along(&arena, &center, 0.0f, 1.0f);
    ASSERT_FLOAT_EQ(center.x, front.x, 1e-4f, "+z ray preserves x");
    ASSERT_FLOAT_EQ(maxZ, front.z, 1e-4f, "+z ray stops at main stand inset wall");

    // Diagonal ray toward the right home corner stops at the angled corner wall before reaching (maxX, maxZ).
    const Vector3D home = {0.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f};
    Vector3D corner_ray = field_boundary_point_along(&arena, &home, 2.0f, 1.0f);
    ASSERT_EQ(
        1, arena_point_inside(&arena, corner_ray.x, corner_ray.z, FENCE_OFFSET - 1e-3f),
        "diagonal ray toward corner stays inside inset angled wall"
    );
    ASSERT(corner_ray.x < maxX - 1.0f && corner_ray.z < maxZ - 1.0f, "ray terminates on angled corner wall itself");

    // Degenerate heading yields origin unchanged.
    Vector3D zero = field_boundary_point_along(&arena, &center, 0.0f, 0.0f);
    ASSERT_FLOAT_EQ(center.x, zero.x, 1e-6f, "zero heading yields from.x");
    ASSERT_FLOAT_EQ(center.z, zero.z, 1e-6f, "zero heading yields from.z");

    // Already past wall pushing outward clamps t to 0 (stop where you stand).
    const Vector3D outside = {maxX + 2.0f, BALL_HEIGHT_WITH_PLAYER, -20.0f};
    Vector3D clamped = field_boundary_point_along(&arena, &outside, 1.0f, 0.0f);
    ASSERT_FLOAT_EQ(outside.x, clamped.x, 1e-6f, "pushing further past wall returns from.x");
    ASSERT_FLOAT_EQ(outside.z, clamped.z, 1e-6f, "pushing further past wall returns from.z");

    return TEST_PASSED;
}
