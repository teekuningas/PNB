#include "test_helpers.h"
#include "all_unit.h"
#include "camera_view.h"
#include "field_layout.h"
#include "stadium_layout.h"
#include "stadium_mesh.h"
#include "stadium_textures.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int check_mesh_valid(const MeshObject* m, const char* label)
{
    ASSERT_TRUE(m->face_count > 0u, label);
    ASSERT_TRUE(m->position_count > 0u, label);
    ASSERT_TRUE(m->normal_count > 0u, label);
    ASSERT_TRUE(m->tex_coord_count > 0u, label);
    for (unsigned int f = 0; f < m->face_count; f++) {
        for (unsigned int v = 0; v < 3u; v++) {
            int pi = m->face_list[f * 12u + v * 4u + 0u];
            int ni = m->face_list[f * 12u + v * 4u + 1u];
            int ti = m->face_list[f * 12u + v * 4u + 3u];
            ASSERT_TRUE(pi >= 0 && (unsigned int)pi < m->position_count, label);
            ASSERT_TRUE(ni >= 0 && (unsigned int)ni < m->normal_count, label);
            ASSERT_TRUE(ti >= 0 && (unsigned int)ti < m->tex_coord_count, label);
        }
    }
    for (unsigned int i = 0; i < m->normal_count; i++) {
        float nx = m->normals[i * 3u + 0u];
        float ny = m->normals[i * 3u + 1u];
        float nz = m->normals[i * 3u + 2u];
        float len = sqrtf(nx * nx + ny * ny + nz * nz);
        ASSERT_TRUE(fabsf(len - 1.0f) < 1e-3f, label);
    }
    return TEST_PASSED;
}

int test_stadium_clear_view_across_entire_field(void)
{
    // Prove the ray-box detector actually fires when an obstacle blocks the line of sight.
    StadiumObstacle test_box = {-5.0f, 5.0f, 0.0f, 10.0f, 20.0f, 30.0f};
    ASSERT_TRUE(
        stadium_segment_hits_box((Vector3D){0.0f, 4.0f, 40.0f}, (Vector3D){0.0f, 1.0f, 0.0f}, test_box) == 1,
        "segment passing through obstacle must be detected"
    );
    ASSERT_TRUE(
        stadium_segment_hits_box((Vector3D){0.0f, 14.0f, 40.0f}, (Vector3D){0.0f, 12.0f, 0.0f}, test_box) == 0,
        "segment passing cleanly above obstacle must clear"
    );
    ASSERT_TRUE(
        stadium_layout_clear_view((Vector3D){0.0f, 3.0f, 36.0f}, (Vector3D){0.0f, 2.0f, 10.0f}) == 0,
        "a ray cast directly through the main stand deck must fail clear-view"
    );
    ASSERT_TRUE(
        stadium_layout_clear_view((Vector3D){0.0f, 9.3f, 36.0f}, (Vector3D){0.0f, 9.3f, 10.0f}) == 0,
        "a ray cast directly through the main stand roof canopy must fail clear-view"
    );
    ASSERT_TRUE(
        stadium_layout_clear_view(
            (Vector3D){-STADIUM_BENCH_X, 1.4f, 20.0f}, (Vector3D){-STADIUM_BENCH_X, 1.4f, 9.0f}
        ) == 0,
        "a ray cast directly through the home dugout shelter must fail clear-view"
    );
    ASSERT_TRUE(
        stadium_layout_clear_view((Vector3D){STADIUM_BENCH_X, 1.4f, 20.0f}, (Vector3D){STADIUM_BENCH_X, 1.4f, 9.0f}) ==
            0,
        "a ray cast directly through the away dugout shelter must fail clear-view"
    );

    // 1. Every ball position across the entire playable arena up to HOME_RADIUS (ground and carried
    // height) — including right up to the outfield boards and wing kick-walls — keeps an unobstructed
    // sightline from CameraView's batting_view eye.
    ArenaGeometry arena;
    field_init_arena(&arena);
    const float heights[2] = {0.0f, BALL_HEIGHT_WITH_PLAYER};
    for (int hi = 0; hi < 2; hi++) {
        for (float fx = ARENA_LEFT_WALL_X + 1.0f; fx <= ARENA_RIGHT_WALL_X - 1.0f; fx += 2.0f) {
            for (float fz = ARENA_BACK_BOARD_Z + 1.0f; fz <= HOME_RADIUS; fz += 2.0f) {
                if (!arena_point_inside(&arena, fx, fz, FENCE_OFFSET)) continue;
                CameraView cam;
                CameraSubject subj = {.location = {fx, heights[hi], fz}, .velocity = {0.0f, 0.0f, 0.0f}};
                camera_view_snap(&cam, subj);
                if (!stadium_layout_clear_view(cam.pose.eye, cam.pose.target)) {
                    printf(
                        "  FAIL: obstructed view for ball (%.1f, %.2f, %.1f) eye=(%.1f, %.1f, %.1f)\n", fx, heights[hi],
                        fz, cam.pose.eye.x, cam.pose.eye.y, cam.pose.eye.z
                    );
                    return TEST_FAILED;
                }
            }
        }
    }

    // 2. Direct behind-home play (foul tips / catcher backing up behind home plate) keeps a clear sightline
    // underneath the Saarikenttä-style open-back canopy roof.
    for (float fx = -5.0f; fx <= 5.0f; fx += 2.5f) {
        for (float fz = HOME_RADIUS + 1.0f; fz <= ARENA_MAIN_FRONT_Z - 4.5f; fz += 1.5f) {
            CameraView cam;
            CameraSubject subj = {.location = {fx, BALL_HEIGHT_WITH_PLAYER, fz}, .velocity = {0.0f, 0.0f, 0.0f}};
            camera_view_snap(&cam, subj);
            if (!stadium_layout_clear_view(cam.pose.eye, cam.pose.target)) {
                printf(
                    "  FAIL: behind-home obstructed for (%.1f, %.1f) eye=(%.1f, %.1f, %.1f)\n", fx, fz, cam.pose.eye.x,
                    cam.pose.eye.y, cam.pose.eye.z
                );
                return TEST_FAILED;
            }
        }
    }

    // 3. Wing-to-corner transitions near the angled horseshoe stands stay cleanly unobstructed.
    const float corners[4][2] = {
        {ARENA_LEFT_WALL_X + 2.0f, ARENA_WING_MAX_Z - 1.0f},
        {ARENA_RIGHT_WALL_X - 2.0f, ARENA_WING_MAX_Z - 1.0f},
        {ARENA_LEFT_WALL_X + 2.0f, ARENA_BACK_BOARD_Z + 2.0f},
        {ARENA_RIGHT_WALL_X - 2.0f, ARENA_BACK_BOARD_Z + 2.0f},
    };
    for (int i = 0; i < 4; i++) {
        CameraView cam;
        CameraSubject subj = {
            .location = {corners[i][0], BALL_HEIGHT_WITH_PLAYER, corners[i][1]}, .velocity = {0.0f, 0.0f, 0.0f}
        };
        camera_view_snap(&cam, subj);
        ASSERT_TRUE(
            stadium_layout_clear_view(cam.pose.eye, cam.pose.target), "playable arena corners keep clear sightlines"
        );
    }
    return TEST_PASSED;
}

int test_stadium_seats_surround_the_sand(void)
{
    StadiumSeat seats[STADIUM_MAX_SEATS];
    int count = stadium_layout_generate_seats(seats, STADIUM_MAX_SEATS);
    ASSERT_TRUE(count >= 180 && count <= STADIUM_MAX_SEATS, "stadium seats around two hundred spectators");

    enum { HOME_WING, AWAY_WING, MIDDLE, SECTION_COUNT };
    int total[SECTION_COUNT] = {0};
    int supporters[SECTION_COUNT] = {0};
    for (int i = 0; i < count; i++) {
        const StadiumSeat* s = &seats[i];
        int inside_sand =
            (s->position.x > STADIUM_SAND_MIN_X && s->position.x < STADIUM_SAND_MAX_X &&
             s->position.z > STADIUM_SAND_MIN_Z && s->position.z < STADIUM_SAND_MAX_Z);
        ASSERT_TRUE(!inside_sand, "every spectator seat sits strictly outside the sand court");
        ASSERT_TRUE(s->position.y > 1.0f, "every spectator sits elevated on a stand tier");
        ASSERT_TRUE(s->seed >= 0.0f && s->seed <= 1.0f, "seat seed in [0, 1]");
        ASSERT_TRUE(s->shirt_role >= 0 && s->shirt_role <= 4, "valid shirt color role");

        int section = MIDDLE;
        if (fabsf(s->yaw_rad + 0.5f * STADIUM_PI) < 0.1f) section = HOME_WING;
        if (fabsf(s->yaw_rad - 0.5f * STADIUM_PI) < 0.1f) section = AWAY_WING;
        total[section]++;
        if (s->allegiance != STADIUM_ALLEGIANCE_NEUTRAL) {
            const StadiumAllegiance side = (section == AWAY_WING) ? STADIUM_ALLEGIANCE_AWAY : STADIUM_ALLEGIANCE_HOME;
            ASSERT_EQ(side, s->allegiance, "each section mixes neutrals with supporters of the intended side");
            supporters[section]++;
        }
    }
    ASSERT_TRUE(total[HOME_WING] > 0 && total[AWAY_WING] > 0 && total[MIDDLE] > 0, "all three sections are seated");
    ASSERT_FLOAT_EQ(0.75f * total[HOME_WING], supporters[HOME_WING], 0.51f, "three quarters home in their wing");
    ASSERT_FLOAT_EQ(0.75f * total[AWAY_WING], supporters[AWAY_WING], 0.51f, "three quarters away in their wing");
    ASSERT_FLOAT_EQ(0.50f * total[MIDDLE], supporters[MIDDLE], 0.51f, "half home in the middle");

    return TEST_PASSED;
}

int test_stadium_procedural_textures_and_scoreboard(void)
{
    unsigned char buf[64 * 64 * 4];

    // Terracotta sand: warm red dominates blue.
    stadium_tex_generate_sand(buf, 64);
    long sum_r = 0, sum_g = 0, sum_b = 0;
    for (int i = 0; i < 64 * 64; i++) {
        sum_r += buf[i * 4 + 0];
        sum_g += buf[i * 4 + 1];
        sum_b += buf[i * 4 + 2];
    }
    ASSERT_TRUE(sum_r > sum_g && sum_g > sum_b, "sand texture is warm terracotta (R > G > B)");

    // Maintained grass: green dominates red and blue.
    stadium_tex_generate_grass(buf, 64);
    sum_r = sum_g = sum_b = 0;
    for (int i = 0; i < 64 * 64; i++) {
        sum_r += buf[i * 4 + 0];
        sum_g += buf[i * 4 + 1];
        sum_b += buf[i * 4 + 2];
    }
    ASSERT_TRUE(sum_g > sum_r && sum_g > sum_b, "grass texture is green (G > R, G > B)");

    // Feathered chalk ribbon: transparent edges, opaque center.
    unsigned char chalk[64 * 4 * 4];
    stadium_tex_generate_chalk(chalk, 64, 4);
    ASSERT_TRUE(chalk[3] < 40u, "chalk ribbon left edge feathers cleanly");
    ASSERT_TRUE(chalk[32 * 4 + 3] > 210u, "chalk ribbon center is crisp and opaque");

    // Pitching plate & 8x8 palette atlas generate cleanly.
    stadium_tex_generate_plate(buf, 64);
    ASSERT_TRUE(buf[(32 * 64 + 32) * 4 + 0] > 220u, "plate center is crisp white");
    stadium_tex_generate_palette(buf, 64);
    ASSERT_TRUE(buf[3] == 255u, "palette atlas is opaque");

    // Finnish flag contains both Nordic blue cross pixels and white field pixels.
    unsigned char flag[64 * 32 * 4];
    stadium_tex_generate_finnish_flag(flag, 64, 32);
    int blue_px = 0, white_px = 0;
    for (int i = 0; i < 64 * 32; i++) {
        if (flag[i * 4 + 2] > 120u && flag[i * 4 + 0] < 60u) blue_px++;
        if (flag[i * 4 + 0] > 210u && flag[i * 4 + 1] > 210u && flag[i * 4 + 2] > 210u) white_px++;
    }
    ASSERT_TRUE(blue_px > 200 && white_px > 600, "Finnish flag draws blue cross over white field");

    // Live scoreboard reflects score changes and language switches.
    unsigned char* sb_a = (unsigned char*)malloc(256u * 128u * 4u);
    unsigned char* sb_b = (unsigned char*)malloc(256u * 128u * 4u);
    ASSERT_NOT_NULL(sb_a, "sb_a alloc");
    ASSERT_NOT_NULL(sb_b, "sb_b alloc");

    StadiumScoreboardData data = {
        .runs = {0, 0},
        .lang = LANG_FI,
        .team_primary = {{240, 226, 34}, {22, 72, 154}},
        .team_accent = {{22, 72, 154}, {248, 248, 248}},
    };
    stadium_tex_draw_scoreboard(sb_a, 256, 128, &data);
    data.runs[0] = 4;
    stadium_tex_draw_scoreboard(sb_b, 256, 128, &data);
    ASSERT_TRUE(memcmp(sb_a, sb_b, 256u * 128u * 4u) != 0, "scoreboard pixels change when home score changes");

    stadium_tex_draw_scoreboard(sb_a, 256, 128, &data);
    data.lang = LANG_EN;
    stadium_tex_draw_scoreboard(sb_b, 256, 128, &data);
    ASSERT_TRUE(
        memcmp(sb_a, sb_b, 256u * 128u * 4u) != 0, "scoreboard header switches between KOTI/VIERAS and HOME/AWAY"
    );

    free(sb_a);
    free(sb_b);
    return TEST_PASSED;
}

int test_stadium_meshes_and_crowd_vertices_integrity(void)
{
    FieldPositions field;
    field_init_positions(&field);

    MeshObject m;
    ASSERT_EQ(0, stadium_build_sand_mesh(&m), "sand mesh builds");
    ASSERT_EQ(TEST_PASSED, check_mesh_valid(&m, "sand mesh valid"), "sand mesh valid");
    clean_mesh(&m);

    ASSERT_EQ(0, stadium_build_grass_mesh(&m), "grass mesh builds");
    ASSERT_EQ(TEST_PASSED, check_mesh_valid(&m, "grass mesh valid"), "grass mesh valid");
    clean_mesh(&m);

    ASSERT_EQ(0, stadium_build_field_lines_mesh(&field, &m), "field lines mesh builds");
    ASSERT_EQ(TEST_PASSED, check_mesh_valid(&m, "field lines mesh valid"), "field lines mesh valid");
    clean_mesh(&m);

    ASSERT_EQ(0, stadium_build_architecture_mesh(&m), "architecture mesh builds");
    ASSERT_EQ(TEST_PASSED, check_mesh_valid(&m, "architecture mesh valid"), "architecture mesh valid");
    clean_mesh(&m);

    ASSERT_EQ(0, stadium_build_shadow_casters_mesh(&m), "shadow casters mesh builds");
    ASSERT_EQ(TEST_PASSED, check_mesh_valid(&m, "shadow casters mesh valid"), "shadow casters mesh valid");
    clean_mesh(&m);

    ASSERT_EQ(0, stadium_build_landscape_mesh(&m), "landscape mesh builds");
    ASSERT_EQ(TEST_PASSED, check_mesh_valid(&m, "landscape mesh valid"), "landscape mesh valid");
    float u0, v0, u1, v1;
    stadium_swatch_uv(SWATCH_LAKE_WATER, &u0, &v0, &u1, &v1);
    int water_faces = 0;
    for (unsigned int f = 0; f < m.face_count; f++) {
        float u = 0.0f, v = 0.0f;
        Vector3D center = {0};
        for (unsigned int k = 0; k < 3; k++) {
            const int* vertex = &m.face_list[f * 12 + k * 4];
            const float* p = &m.positions[vertex[0] * 3];
            const float* uv = &m.tex_coords[vertex[3] * 2];
            center.x += p[0] / 3.0f;
            center.y += p[1] / 3.0f;
            center.z += p[2] / 3.0f;
            u += uv[0] / 3.0f;
            v += uv[1] / 3.0f;
        }
        if (u <= u0 || u >= u1 || v <= v0 || v >= v1) continue;
        float height;
        ASSERT_EQ(
            1, arena_lake_surface_height(&field.arena.lake, center.x, center.z, &height), "rendered face is water"
        );
        ASSERT_FLOAT_EQ(center.y, height, 1e-5f, "physics height matches rendered water triangle");
        water_faces++;
    }
    ASSERT_TRUE(water_faces > 0, "landscape includes water");
    clean_mesh(&m);

    ASSERT_EQ(0, stadium_build_scoreboard_face_mesh(&m), "scoreboard face mesh builds");
    ASSERT_EQ(TEST_PASSED, check_mesh_valid(&m, "scoreboard face mesh valid"), "scoreboard face mesh valid");
    clean_mesh(&m);

    ASSERT_EQ(0, stadium_build_flag_mesh(&m), "flag mesh builds");
    ASSERT_EQ(TEST_PASSED, check_mesh_valid(&m, "flag mesh valid"), "flag mesh valid");
    clean_mesh(&m);

    // Every generated tree must stand strictly on dry land (never inside the lake or its shoreline buffer).
    StadiumTree trees[STADIUM_MAX_TREES];
    int tree_count = stadium_layout_generate_trees(&field.arena.lake, trees, STADIUM_MAX_TREES);
    ASSERT_TRUE(tree_count >= 28 && tree_count <= 56, "generates a calm, breathable 360-degree Nordic treeline");
    for (int i = 0; i < tree_count; i++) {
        ASSERT_TRUE(
            arena_point_in_lake(&field.arena.lake, trees[i].x, trees[i].z, 6.93f) == 0,
            "every landscape tree stands strictly on dry land clear of the lake"
        );
        // No two far-horizon trees should line up directly behind each other from the behind-home view (0, 13.86).
        if (trees[i].z <= STADIUM_BACK_BOARD_Z) {
            const float az_i = atan2f(trees[i].x, 13.86f - trees[i].z);
            for (int j = i + 1; j < tree_count; j++) {
                if (trees[j].z > STADIUM_BACK_BOARD_Z) continue;
                const float az_j = atan2f(trees[j].x, 13.86f - trees[j].z);
                ASSERT_TRUE(
                    fabsf(az_i - az_j) >= 0.01745f, // >= 1.0 degree
                    "far-horizon trees are visually separated from the home-plate batting view"
                );
            }
        }
    }

    StadiumSeat seats[STADIUM_MAX_SEATS];
    int seat_count = stadium_layout_generate_seats(seats, STADIUM_MAX_SEATS);
    RenderCrowdVertex* verts = NULL;
    int vert_count = 0;
    ASSERT_EQ(0, stadium_build_crowd_vertices(seats, seat_count, &verts, &vert_count), "crowd vertices build");
    ASSERT_NOT_NULL(verts, "crowd vertex array allocated");
    ASSERT_TRUE(vert_count > 10000 && (vert_count % 3) == 0, "crowd mesh has valid triangle list");
    free(verts);

    // The trophy builds as a real mesh.
    MeshObject trophy;
    ASSERT_EQ(0, stadium_build_trophy_mesh(&trophy), "the championship trophy builds");
    ASSERT_TRUE(trophy.face_count > 100, "the trophy is turned in enough facets to read as a cup");
    clean_mesh(&trophy);

    return TEST_PASSED;
}
