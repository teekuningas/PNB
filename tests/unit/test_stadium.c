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
        stadium_layout_clear_view((Vector3D){0.0f, 3.0f, 40.0f}, (Vector3D){0.0f, 2.0f, 10.0f}) == 0,
        "a ray cast directly through the main stand deck must fail clear-view"
    );
    ASSERT_TRUE(
        stadium_layout_clear_view((Vector3D){0.0f, 8.2f, 40.0f}, (Vector3D){0.0f, 8.2f, 10.0f}) == 0,
        "a ray cast directly through the main stand roof canopy must fail clear-view"
    );
    ASSERT_TRUE(
        stadium_layout_clear_view(
            (Vector3D){-STADIUM_BENCH_X, 1.5f, 22.0f}, (Vector3D){-STADIUM_BENCH_X, 1.5f, 10.0f}
        ) == 0,
        "a ray cast directly through the home dugout shelter must fail clear-view"
    );
    ASSERT_TRUE(
        stadium_layout_clear_view((Vector3D){STADIUM_BENCH_X, 1.5f, 22.0f}, (Vector3D){STADIUM_BENCH_X, 1.5f, 10.0f}) ==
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
    for (float fx = -6.0f; fx <= 6.0f; fx += 3.0f) {
        for (float fz = HOME_RADIUS + 1.0f; fz <= 14.0f; fz += 1.5f) {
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
    const float corners[4][2] = {{-48.0f, 7.0f}, {48.0f, 7.0f}, {-48.0f, -118.0f}, {48.0f, -118.0f}};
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

int test_stadium_seats_and_crowd_mood(void)
{
    StadiumSeat seats[STADIUM_MAX_SEATS];
    int count = stadium_layout_generate_seats(seats, STADIUM_MAX_SEATS);
    ASSERT_TRUE(count >= 180 && count <= STADIUM_MAX_SEATS, "stadium seats around two hundred spectators");

    for (int i = 0; i < count; i++) {
        const StadiumSeat* s = &seats[i];
        int inside_sand =
            (s->position.x > STADIUM_SAND_MIN_X && s->position.x < STADIUM_SAND_MAX_X &&
             s->position.z > STADIUM_SAND_MIN_Z && s->position.z < STADIUM_SAND_MAX_Z);
        ASSERT_TRUE(!inside_sand, "every spectator seat sits strictly outside the sand court");
        ASSERT_TRUE(s->position.y > 1.0f, "every spectator sits elevated on a stand tier");
        ASSERT_TRUE(s->seed >= 0.0f && s->seed <= 1.0f, "seat seed in [0, 1]");
        ASSERT_TRUE(s->shirt_role >= 0 && s->shirt_role <= 4, "valid shirt color role");
    }

    // Crowd mood spring: reacts to contact, runs, outs, decisive walk-offs, tiered taputus, and pitch hush.
    CrowdMood mood;
    crowd_mood_init(&mood);
    float calm = mood.excitement;

    TickFacts hit = {.bat_met_ball = true};
    CrowdMoodInput in_hit = {.facts = &hit, .announcement = EVENT_NONE, .batting_team_slot = 0};
    crowd_mood_after_tick(&mood, &in_hit);
    ASSERT_TRUE(mood.excitement > calm, "bat contact excites the crowd");

    CrowdMood splash_mood;
    crowd_mood_init(&splash_mood);
    TickFacts splash = {.ball_splashed_lake = true};
    CrowdMoodInput in_splash = {.facts = &splash, .announcement = EVENT_NONE, .batting_team_slot = 0};
    crowd_mood_after_tick(&splash_mood, &in_splash);
    ASSERT_TRUE(splash_mood.excitement > calm, "a lake splash lifts crowd excitement");

    // Steady 3rd-base taputus vs. full-stadium §40 ajolähtö taputus.
    TickFacts quiet = {0};
    CrowdMood third_only;
    CrowdMood ajolahto_mood;
    crowd_mood_init(&third_only);
    crowd_mood_init(&ajolahto_mood);
    CrowdMoodInput in_third = {.facts = &quiet, .batting_team_slot = 0, .scoring_threat = 1};
    CrowdMoodInput in_ajo = {.facts = &quiet, .batting_team_slot = 0, .scoring_threat = 1, .ajolahto = 1};
    for (int i = 0; i < 40; i++) {
        crowd_mood_after_tick(&third_only, &in_third);
        crowd_mood_after_tick(&ajolahto_mood, &in_ajo);
    }
    ASSERT_TRUE(third_only.taputus > 0.45f && third_only.taputus < 0.70f, "3rd-base runner engages steady taputus");
    ASSERT_TRUE(ajolahto_mood.taputus > third_only.taputus + 0.25f, "§40 ajolähtö lifts taputus to full stadium");

    // Pitch hush rises during windup/pitch and clears briskly on contact.
    CrowdMoodInput in_hush = {.facts = &quiet, .batting_team_slot = 0, .scoring_threat = 1, .pitch_hush = 1};
    for (int i = 0; i < 12; i++) {
        crowd_mood_after_tick(&ajolahto_mood, &in_hush);
    }
    ASSERT_TRUE(ajolahto_mood.hush > 0.85f, "pitch windup hushes the stadium");
    CrowdMoodInput in_contact = {.facts = &hit, .batting_team_slot = 0, .pitch_hush = 1};
    crowd_mood_after_tick(&ajolahto_mood, &in_contact);
    ASSERT_TRUE(ajolahto_mood.hush < 0.75f, "bat contact breaks the pre-pitch hush");

    // Decisive walk-off run erupts excitement to maximum.
    CrowdMood walkoff;
    crowd_mood_init(&walkoff);
    CrowdMoodInput in_decisive_run = {
        .facts = &quiet, .announcement = EVENT_DECISIVE_RUN, .batting_team_slot = 1, .decisive_moment = 1
    };
    crowd_mood_after_tick(&walkoff, &in_decisive_run);
    ASSERT_TRUE(walkoff.target_excitement >= 0.99f, "decisive run lifts target excitement to peak");
    ASSERT_TRUE(walkoff.cheer_bias < -0.5f, "away team decisive run biases cheers toward visiting sections");

    // A match won without a walk-off run: the whole ground rises, the winners' supporters loudest, and stays up for as
    // long as the winners celebrate, whichever side was batting when it ended.
    CrowdMood ending;
    crowd_mood_init(&ending);
    CrowdMoodInput in_ending = {
        .facts = &quiet, .announcement = EVENT_MATCH_ENDING, .batting_team_slot = 0, .winner_bias = -1.0f
    };
    crowd_mood_after_tick(&ending, &in_ending);
    ASSERT_TRUE(ending.target_excitement >= 0.99f, "the end of the match lifts the ground to its feet");
    ASSERT_TRUE(ending.cheer_bias < -0.99f, "the visitors' win is cheered loudest by the visitors' supporters");
    CrowdMoodInput in_celebration = {.facts = &quiet, .batting_team_slot = 0, .winner_bias = -1.0f};
    for (int i = 0; i < 600; i++) {
        crowd_mood_after_tick(&ending, &in_celebration);
    }
    ASSERT_TRUE(ending.excitement > 0.85f, "the ground stays on its feet through the celebration");
    ASSERT_TRUE(ending.cheer_bias < -0.99f, "and the winners' supporters keep cheering hardest");

    CrowdMoodInput in_run = {
        .facts = &quiet, .announcement = EVENT_RUN_SCORED, .batting_team_slot = 0, .scoring_threat = 1
    };
    crowd_mood_after_tick(&mood, &in_run);
    for (int i = 0; i < 20; i++) {
        crowd_mood_after_tick(&mood, &in_third);
    }
    ASSERT_TRUE(mood.excitement > 0.45f, "scored run lifts crowd excitement strongly");
    ASSERT_TRUE(mood.cheer_bias > 0.25f, "home team run biases cheers toward home sections");
    ASSERT_TRUE(mood.taputus > 0.45f, "runner on third engages rhythmic taputus");

    CrowdMoodInput in_out = {.facts = &quiet, .announcement = EVENT_OUT, .batting_team_slot = 0};
    crowd_mood_after_tick(&mood, &in_out);
    ASSERT_TRUE(mood.cheer_bias < 0.0f, "out while home bats flips cheer bias toward visiting defenders");

    // Partisan cheering on vapaataival (free walk) and safe base advances.
    CrowdMood walk_mood;
    crowd_mood_init(&walk_mood);
    CrowdMoodInput in_walk = {.facts = &quiet, .batting_team_slot = 0, .free_walk_awarded = 1};
    crowd_mood_after_tick(&walk_mood, &in_walk);
    ASSERT_TRUE(walk_mood.cheer_bias > 0.9f, "home vapaataival biases cheering strictly toward home stands");
    ASSERT_TRUE(walk_mood.target_excitement >= 0.55f, "vapaataival lifts crowd excitement");

    CrowdMood adv_mood;
    crowd_mood_init(&adv_mood);
    const TickFacts reached = {.verdicts = {.reached_base_safely = true}};
    CrowdMoodInput in_adv = {.facts = &reached, .batting_team_slot = 1};
    crowd_mood_after_tick(&adv_mood, &in_adv);
    ASSERT_TRUE(adv_mood.cheer_bias < -0.9f, "away base advance biases cheering strictly toward away stands");

    CrowdMoodInput in_quiet = {.facts = &quiet, .batting_team_slot = 0};
    for (int i = 0; i < 300; i++) {
        crowd_mood_after_tick(&mood, &in_quiet);
    }
    ASSERT_TRUE(mood.excitement < 0.25f, "quiet ticks settle crowd back toward summer-evening baseline");
    ASSERT_TRUE(mood.taputus < 0.05f, "taputus fades when scoring threat clears");
    ASSERT_TRUE(mood.clock_seconds > 6.0f, "crowd clock advances in step with live ticks");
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
    clean_mesh(&m);

    ASSERT_EQ(0, stadium_build_scoreboard_face_mesh(&m), "scoreboard face mesh builds");
    ASSERT_EQ(TEST_PASSED, check_mesh_valid(&m, "scoreboard face mesh valid"), "scoreboard face mesh valid");
    clean_mesh(&m);

    ASSERT_EQ(0, stadium_build_flag_mesh(&m), "flag mesh builds");
    ASSERT_EQ(TEST_PASSED, check_mesh_valid(&m, "flag mesh valid"), "flag mesh valid");
    clean_mesh(&m);

    // Every generated tree must stand strictly on dry land (never inside the lake or its shoreline buffer).
    ASSERT_TRUE(
        stadium_point_in_lake(
            (STADIUM_LAKE_MIN_X + STADIUM_LAKE_MAX_X) * 0.5f, (STADIUM_LAKE_MIN_Z + STADIUM_LAKE_MAX_Z) * 0.5f, 0.0f
        ) == 1,
        "lake guard detects points inside the lake"
    );
    StadiumTree trees[STADIUM_MAX_TREES];
    int tree_count = stadium_layout_generate_trees(trees, STADIUM_MAX_TREES);
    ASSERT_TRUE(tree_count >= 28 && tree_count <= 56, "generates a calm, breathable 360-degree Nordic treeline");
    for (int i = 0; i < tree_count; i++) {
        ASSERT_TRUE(
            stadium_point_in_lake(trees[i].x, trees[i].z, 6.0f) == 0,
            "every landscape tree stands strictly on dry land clear of the lake"
        );
        // No two far-horizon trees should line up directly behind each other from the behind-home view (0, 12).
        if (trees[i].z <= STADIUM_BACK_BOARD_Z) {
            const float az_i = atan2f(trees[i].x, 12.0f - trees[i].z);
            for (int j = i + 1; j < tree_count; j++) {
                if (trees[j].z > STADIUM_BACK_BOARD_Z) continue;
                const float az_j = atan2f(trees[j].x, 12.0f - trees[j].z);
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

    // Ceremonial menu backdrop cameras (Hutunkeitto, Period Summary, Game Over) stay clear of stands and roofs.
    ASSERT_EQ(
        1, stadium_layout_clear_view((Vector3D){0.0f, 2.35f, 4.9f}, (Vector3D){0.0f, 1.85f, -14.0f}),
        "hutunkeitto home-plate view is unobstructed"
    );
    for (int s = 0; s <= 12; s++) {
        float t = (float)s * 3.0f;
        Vector3D ps_eye = {
            -14.0f + 2.8f * sinf(t * 0.14f), 8.8f + 0.35f * cosf(t * 0.10f), 15.5f + 1.2f * cosf(t * 0.14f)
        };
        ASSERT_EQ(
            1, stadium_layout_clear_view(ps_eye, (Vector3D){1.0f, 1.8f, -24.0f}),
            "period summary establishing orbit is unobstructed"
        );
        float az = 0.62f + 0.36f * sinf(t * 0.14f);
        Vector3D go_eye = {sinf(az) * 15.5f, 3.6f, 1.5f - cosf(az) * 15.5f};
        ASSERT_EQ(
            1, stadium_layout_clear_view(go_eye, (Vector3D){-0.5f, 2.0f, 3.5f}),
            "game over celebration sweep is unobstructed"
        );
    }
    // The champions' ceremony turns a whole circle round home plate without anything between it and the trophy.
    for (int s = 0; s <= 200; s++) {
        Vector3D eye;
        Vector3D target;
        stadium_layout_ceremony_view((float)s * 0.5f, &eye, &target);
        ASSERT_EQ(1, stadium_layout_clear_view(eye, target), "the champions' ceremony orbit is unobstructed");
    }

    // The trophy builds as a real mesh.
    MeshObject trophy;
    ASSERT_EQ(0, stadium_build_trophy_mesh(&trophy), "the championship trophy builds");
    ASSERT_TRUE(trophy.face_count > 100, "the trophy is turned in enough facets to read as a cup");
    clean_mesh(&trophy);

    return TEST_PASSED;
}
