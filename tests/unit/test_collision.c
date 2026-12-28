#include "test_helpers.h"
#include "all_unit.h"
#include "collision.h"
#include "field_layout.h"
#include "foundation.h"
#include <math.h>
#include <stdio.h>

int test_collision_resolve_boundaries_no_collision(void)
{
    ArenaGeometry arena;
    field_init_arena(&arena);

    Vector3D prev = {0.0f, 1.0f, -30.0f};
    Vector3D pos = {1.0f, 1.0f, -31.0f};
    Vector3D vel = {1.0f, 0.0f, -1.0f};

    ArenaBallBoundaryResult res = physics_resolve_arena_ball(&arena, prev, &pos, &vel, 0.05f, 0.55f, 1);

    ASSERT_EQ(ARENA_BALL_INSIDE, (int)res, "Ball inside arena returns ARENA_BALL_INSIDE");
    ASSERT_FLOAT_EQ(1.0f, pos.x, 1e-4f, "Position X unchanged");
    ASSERT_FLOAT_EQ(-31.0f, pos.z, 1e-4f, "Position Z unchanged");
    ASSERT_FLOAT_EQ(1.0f, vel.x, 1e-4f, "Velocity X unchanged");
    ASSERT_FLOAT_EQ(-1.0f, vel.z, 1e-4f, "Velocity Z unchanged");
    return TEST_PASSED;
}

int test_collision_resolve_boundaries_z_front(void)
{
    ArenaGeometry arena;
    field_init_arena(&arena);

    Vector3D prev = {0.0f, 0.8f, ARENA_MAIN_FRONT_Z - 1.0f};
    Vector3D pos = {0.0f, 0.8f, ARENA_MAIN_FRONT_Z + 1.0f};
    Vector3D vel = {0.2f, 0.0f, 2.0f};

    // Bounced/thrown ball (can_clear_fence=0) stays strictly inside the main stand front kick-wall.
    ArenaBallBoundaryResult res = physics_resolve_arena_ball(&arena, prev, &pos, &vel, 0.05f, 0.5f, 0);

    ASSERT_EQ(ARENA_BALL_BOUNCED_WALL, (int)res, "Should bounce off main stand front wall");
    ASSERT_FLOAT_EQ(ARENA_MAIN_FRONT_Z - 0.05f, pos.z, 1e-3f, "Position Z clamped inside front wall");
    ASSERT_FLOAT_EQ(-1.0f, vel.z, 1e-3f, "Velocity Z reflected and damped");
    return TEST_PASSED;
}

int test_collision_resolve_boundaries_z_back(void)
{
    ArenaGeometry arena;
    field_init_arena(&arena);

    // Low unbounced batted ball hitting the outfield board below ARENA_BOARD_HEIGHT (1.65) bounces back inside.
    Vector3D prev = {0.0f, 1.0f, ARENA_BACK_BOARD_Z + 1.0f};
    Vector3D pos = {0.0f, 1.0f, ARENA_BACK_BOARD_Z - 1.0f};
    Vector3D vel = {0.0f, 0.0f, -2.0f};

    ArenaBallBoundaryResult res = physics_resolve_arena_ball(&arena, prev, &pos, &vel, 0.05f, 0.5f, 1);

    ASSERT_EQ(ARENA_BALL_BOUNCED_WALL, (int)res, "Low fly ball below board height bounces back inside");
    ASSERT_FLOAT_EQ(ARENA_BACK_BOARD_Z + 0.05f, pos.z, 1e-3f, "Position Z clamped inside back board");
    ASSERT_FLOAT_EQ(1.0f, vel.z, 1e-3f, "Velocity Z reflected and damped");
    return TEST_PASSED;
}

int test_collision_resolve_boundaries_x_right(void)
{
    ArenaGeometry arena;
    field_init_arena(&arena);

    // High bounced/thrown ball (can_clear_fence=0) stays inside right wall via infinitely tall wall.
    Vector3D prev = {ARENA_RIGHT_WALL_X - 1.0f, 10.0f, -30.0f};
    Vector3D pos = {ARENA_RIGHT_WALL_X + 1.0f, 10.0f, -30.0f};
    Vector3D vel = {2.0f, 0.0f, -0.5f};

    ArenaBallBoundaryResult res = physics_resolve_arena_ball(&arena, prev, &pos, &vel, 0.05f, 0.5f, 0);

    ASSERT_EQ(ARENA_BALL_BOUNCED_WALL, (int)res, "Bounced/thrown ball never clears wall even at y=10");
    ASSERT_FLOAT_EQ(ARENA_RIGHT_WALL_X - 0.05f, pos.x, 1e-3f, "Position X clamped inside right wall");
    ASSERT_FLOAT_EQ(-1.0f, vel.x, 1e-3f, "Velocity X reflected and damped");
    return TEST_PASSED;
}

int test_collision_resolve_boundaries_x_left(void)
{
    ArenaGeometry arena;
    field_init_arena(&arena);

    // Unbounced batted ball crossing left wing stand (z=-34.65, kick-wall height 1.21275) at y=1.56 clears it;
    // the exact same height (y=1.56) crossing the left outfield board (z=-103.95, height 1.90575) bounces!
    Vector3D prev_wing = {ARENA_LEFT_WALL_X + 0.5f, 1.56f, -34.65f};
    Vector3D pos_wing = {ARENA_LEFT_WALL_X - 0.5f, 1.56f, -34.65f};
    Vector3D vel_wing = {-1.0f, 0.0f, 0.0f};
    ArenaBallBoundaryResult res_wing =
        physics_resolve_arena_ball(&arena, prev_wing, &pos_wing, &vel_wing, 0.05f, 0.5f, 1);
    ASSERT_EQ(ARENA_BALL_LEFT_ARENA, (int)res_wing, "y=1.56 clears wing stand kick-wall");
    ASSERT_FLOAT_EQ(ARENA_LEFT_WALL_X - 0.5f, pos_wing.x, 1e-4f, "Cleared ball keeps exterior position");
    ASSERT_FLOAT_EQ(-1.0f, vel_wing.x, 1e-4f, "Cleared ball keeps outward velocity");

    Vector3D prev_board = {ARENA_LEFT_WALL_X + 0.5f, 1.56f, -103.95f};
    Vector3D pos_board = {ARENA_LEFT_WALL_X - 0.5f, 1.56f, -103.95f};
    Vector3D vel_board = {-1.0f, 0.0f, 0.0f};
    ArenaBallBoundaryResult res_board =
        physics_resolve_arena_ball(&arena, prev_board, &pos_board, &vel_board, 0.05f, 0.5f, 1);
    ASSERT_EQ(ARENA_BALL_BOUNCED_WALL, (int)res_board, "y=1.56 bounces off outfield board");
    ASSERT_FLOAT_EQ(ARENA_LEFT_WALL_X + 0.05f, pos_board.x, 1e-3f, "Board hit clamped inside left wall");
    ASSERT_FLOAT_EQ(0.5f, vel_board.x, 1e-3f, "Board hit reflects X velocity");

    return TEST_PASSED;
}

int test_collision_outer_obstacles_and_fielder_clamping(void)
{
    ArenaGeometry arena;
    field_init_arena(&arena);

    // 1. Over-the-fence ball striking the far-end scoreboard face rebounds back toward +Z.
    Vector3D prev_sb = {0.0f, 6.93f, ARENA_SCOREBOARD_Z + 1.73f};
    Vector3D pos_sb = {0.0f, 6.93f, ARENA_SCOREBOARD_Z};
    Vector3D vel_sb = {0.0f, 0.0f, -1.73f};
    ArenaObstacleResult sb_res =
        physics_resolve_arena_obstacles(&arena, prev_sb, &pos_sb, &vel_sb, 0.05f, 0.55f, 0.8f, 0.55f, 0.02f, 0.98f);
    ASSERT_EQ(ARENA_OBSTACLE_BOUNCED, (int)sb_res, "Ball hitting scoreboard front face bounces");
    ASSERT(vel_sb.z > 0.0f, "Scoreboard front hit reverses Z velocity");
    ASSERT(pos_sb.z > ARENA_SCOREBOARD_Z + 0.5f, "Ball pushed cleanly in front of scoreboard");

    // 2. High fly ball dropping onto the main stand canopy roof bounces upward.
    Vector3D prev_roof = {0.0f, 11.55f, ARENA_MAIN_FRONT_Z + 4.62f};
    Vector3D pos_roof = {0.0f, 10.395f, ARENA_MAIN_FRONT_Z + 4.62f};
    Vector3D vel_roof = {0.0f, -1.155f, 0.231f};
    ArenaObstacleResult roof_res = physics_resolve_arena_obstacles(
        &arena, prev_roof, &pos_roof, &vel_roof, 0.05f, 0.55f, 0.8f, 0.55f, 0.02f, 0.98f
    );
    ASSERT_EQ(ARENA_OBSTACLE_BOUNCED, (int)roof_res, "Ball landing on canopy roof bounces");
    ASSERT(vel_roof.y > 0.0f, "Canopy roof top hit reverses downward Y velocity");
    ASSERT(pos_roof.y >= 10.74f, "Ball sits on or above canopy roof top");

    // 3. Ball hitting the angled right corner stand bounces cleanly off the oriented tier.
    Vector3D prev_corner = {48.51f, 1.73f, 15.59f};
    Vector3D pos_corner = {50.82f, 1.73f, 20.21f};
    Vector3D vel_corner = {0.462f, 0.0f, 0.924f};
    ArenaObstacleResult corner_res = physics_resolve_arena_obstacles(
        &arena, prev_corner, &pos_corner, &vel_corner, 0.05f, 0.55f, 0.8f, 0.55f, 0.02f, 0.98f
    );
    ASSERT_EQ(ARENA_OBSTACLE_BOUNCED, (int)corner_res, "Ball hitting angled corner stand bounces");
    ASSERT(vel_corner.x < 0.462f || vel_corner.z < 0.924f, "Corner stand deflects outward velocity");

    // 4. Fielder constrained strictly inside straight walls and angled corner walls.
    Vector3D fpos = {51.975f, BALL_HEIGHT_WITH_PLAYER, 18.48f};
    Vector3D fvel = {0.0924f, 0.0f, 0.104f};
    int clamped = physics_constrain_fielder_to_arena(&arena, &fpos, &fvel, FENCE_OFFSET);
    ASSERT_EQ(1, clamped, "Fielder stepping past angled corner is constrained");
    ASSERT_EQ(
        1, arena_point_inside(&arena, fpos.x, fpos.z, FENCE_OFFSET - 1e-3f),
        "Constrained fielder sits strictly inside inset angled corner"
    );

    return TEST_PASSED;
}
