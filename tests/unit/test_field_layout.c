#include "test_helpers.h"
#include "field_layout.h"
#include "field.h"

int test_field_init_positions_geometry(void)
{
    FieldPositions fp;
    field_init_positions(&fp);

    ASSERT_FLOAT_EQ(0.0f, fp.pitch_plate.x, 1e-6f, "pitch plate x is origin");
    ASSERT_FLOAT_EQ(0.0f, fp.pitch_plate.z, 1e-6f, "pitch plate z is origin");
    ASSERT_FLOAT_EQ(BALL_HEIGHT_WITH_PLAYER, fp.pitch_plate.y, 1e-6f, "pitch plate y uses carry height");

    ASSERT_FLOAT_EQ(-fp.third_base_run.x, fp.second_base_run.x, 1e-6f, "2nd and 3rd base runners are symmetric in x");
    ASSERT_FLOAT_EQ(fp.third_base_run.z, fp.second_base_run.z, 1e-6f, "2nd and 3rd base share z");
    ASSERT_FLOAT_EQ(-HOME_RADIUS, fp.home_run_point.x, 1e-6f, "home run point x lies on left side of home circle");
    ASSERT_FLOAT_EQ(HOME_LINE_Z, fp.home_run_point.z, 1e-6f, "home run point z lies on HOME_LINE_Z");

    return TEST_PASSED;
}

int test_field_boundary_point_along_rays_and_clamping(void)
{
    const float minX = FIELD_LEFT + FENCE_OFFSET;
    const float maxX = FIELD_RIGHT - FENCE_OFFSET;
    const float minZ = FIELD_BACK + FENCE_OFFSET;
    const float maxZ = FIELD_FRONT - FENCE_OFFSET;

    const Vector3D center = {0.0f, BALL_HEIGHT_WITH_PLAYER, -30.0f};

    // Cardinal rays reach each inset fence exactly
    Vector3D right = field_boundary_point_along(&center, 1.0f, 0.0f);
    ASSERT_FLOAT_EQ(maxX, right.x, 1e-4f, "+x ray stops at right inset fence");
    ASSERT_FLOAT_EQ(center.z, right.z, 1e-4f, "+x ray preserves z");

    Vector3D left = field_boundary_point_along(&center, -1.0f, 0.0f);
    ASSERT_FLOAT_EQ(minX, left.x, 1e-4f, "-x ray stops at left inset fence");
    ASSERT_FLOAT_EQ(center.z, left.z, 1e-4f, "-x ray preserves z");

    Vector3D back = field_boundary_point_along(&center, 0.0f, -1.0f);
    ASSERT_FLOAT_EQ(center.x, back.x, 1e-4f, "-z ray preserves x");
    ASSERT_FLOAT_EQ(minZ, back.z, 1e-4f, "-z ray stops at back inset fence");

    Vector3D front = field_boundary_point_along(&center, 0.0f, 1.0f);
    ASSERT_FLOAT_EQ(center.x, front.x, 1e-4f, "+z ray preserves x");
    ASSERT_FLOAT_EQ(maxZ, front.z, 1e-4f, "+z ray stops at front inset fence");

    // Diagonal ray stops at whichever fence it meets first, staying inside bounds
    Vector3D diag = field_boundary_point_along(&center, 1.0f, 1.0f);
    ASSERT(diag.x <= maxX + 1e-4f && diag.z <= maxZ + 1e-4f, "diagonal ray never crosses either fence");
    ASSERT(
        fabs(diag.x - maxX) < 1e-3f || fabs(diag.z - maxZ) < 1e-3f,
        "diagonal ray terminates on one of the two inset fences"
    );

    // Degenerate heading yields origin unchanged
    Vector3D zero = field_boundary_point_along(&center, 0.0f, 0.0f);
    ASSERT_FLOAT_EQ(center.x, zero.x, 1e-6f, "zero heading yields from.x");
    ASSERT_FLOAT_EQ(center.z, zero.z, 1e-6f, "zero heading yields from.z");

    // Already past fence pushing outward clamps t to 0 (stop where you stand)
    const Vector3D outside = {maxX + 2.0f, BALL_HEIGHT_WITH_PLAYER, -20.0f};
    Vector3D clamped = field_boundary_point_along(&outside, 1.0f, 0.0f);
    ASSERT_FLOAT_EQ(outside.x, clamped.x, 1e-6f, "pushing further past fence returns from.x");
    ASSERT_FLOAT_EQ(outside.z, clamped.z, 1e-6f, "pushing further past fence returns from.z");

    return TEST_PASSED;
}
