#include "test_helpers.h"
#include "all_unit.h"
#include "base_logic.h"
#include "field_layout.h"
#include "formations.h"
#include "vector_math.h"
#include <math.h>
#include <string.h>

int test_formations_pattern_follows_base_occupancy_and_edges(void)
{
    ASSERT_EQ(FORMATION_PATTERN_EMPTY, formation_pattern_for_bases(false, false, false, FORMATION_AUTO), "empty");
    ASSERT_EQ(FORMATION_PATTERN_FIRST, formation_pattern_for_bases(true, false, false, FORMATION_AUTO), "1st");
    ASSERT_EQ(FORMATION_PATTERN_SECOND, formation_pattern_for_bases(false, true, false, FORMATION_AUTO), "2nd");
    ASSERT_EQ(FORMATION_PATTERN_SECOND, formation_pattern_for_bases(true, true, false, FORMATION_AUTO), "1st+2nd");
    ASSERT_EQ(FORMATION_PATTERN_THIRD, formation_pattern_for_bases(false, false, true, FORMATION_AUTO), "3rd");
    ASSERT_EQ(FORMATION_PATTERN_THIRD, formation_pattern_for_bases(true, false, true, FORMATION_AUTO), "1st+3rd");
    ASSERT_EQ(FORMATION_PATTERN_THIRD, formation_pattern_for_bases(false, true, true, FORMATION_AUTO), "2nd+3rd");
    ASSERT_EQ(FORMATION_PATTERN_THIRD, formation_pattern_for_bases(true, true, true, FORMATION_AUTO), "loaded");

    // Edges overrides every occupancy.
    ASSERT_EQ(FORMATION_PATTERN_EDGES, formation_pattern_for_bases(false, false, false, FORMATION_EDGES), "edges 0");
    ASSERT_EQ(FORMATION_PATTERN_EDGES, formation_pattern_for_bases(true, false, false, FORMATION_EDGES), "edges 1");
    ASSERT_EQ(FORMATION_PATTERN_EDGES, formation_pattern_for_bases(false, true, false, FORMATION_EDGES), "edges 2");
    ASSERT_EQ(FORMATION_PATTERN_EDGES, formation_pattern_for_bases(true, true, true, FORMATION_EDGES), "edges loaded");
    return TEST_PASSED;
}

int test_formations_every_post_stands_inside_the_arena(void)
{
    FieldPositions field;
    field_init_positions(&field);

    const FormationPattern patterns[5] = {
        FORMATION_PATTERN_EMPTY, FORMATION_PATTERN_FIRST, FORMATION_PATTERN_SECOND,
        FORMATION_PATTERN_THIRD, FORMATION_PATTERN_EDGES,
    };
    for (int pi = 0; pi < 5; pi++) {
        const Vector3D lukkari = formation_post_location(&field, patterns[pi], 0);
        ASSERT(vec3_distance_xz(&lukkari, &field.pitcher) < 1e-4f, "post 0 is always the pitching plate");
        for (int post = 1; post < PLAYERS_IN_TEAM; post++) {
            const Vector3D spot = formation_post_location(&field, patterns[pi], post);
            const Vector3D clamped = arena_clamp_point(&field.arena, spot, FENCE_OFFSET);
            ASSERT(vec3_distance_xz(&spot, &clamped) < 1e-3f, "post stays strictly inside the arena fence");
            ASSERT(spot.z < HOME_LINE_Z, "non-lukkari posts stand out in the field");
            const BallInfo probe = {.location = spot};
            ASSERT_EQ(0, is_ball_out_of_bounds(&probe, &field), "every base pattern post stays inside the field lines");
        }
    }

    // Every tactical shift summed onto every base-occupancy pattern must also stay strictly inside the
    // legal playing field lines (never pushing a lineman or etumies into foul territory).
    for (int pi = 0; pi < 4; pi++) {
        for (int f = FORMATION_AUTO; f < FORMATION_COUNT; f++) {
            const FormationPattern pat = (f == FORMATION_EDGES) ? FORMATION_PATTERN_EDGES : patterns[pi];
            for (int post = 1; post < PLAYERS_IN_TEAM; post++) {
                const Vector3D spot = formation_post_spot(&field, pat, (FieldingFormation)f, post);
                const BallInfo probe = {.location = spot};
                ASSERT_EQ(
                    0, is_ball_out_of_bounds(&probe, &field), "every shifted formation post stays inside field lines"
                );
            }
        }
    }

    // In the edges shift, posts 1..8 spread wider toward the sidelines and back line than in 0-tilanne.
    float spread_auto = 0.0f;
    float spread_edges = 0.0f;
    for (int post = 1; post < PLAYERS_IN_TEAM; post++) {
        const Vector3D a = formation_post_location(&field, FORMATION_PATTERN_EMPTY, post);
        const Vector3D e = formation_post_location(&field, FORMATION_PATTERN_EDGES, post);
        spread_auto += fabsf(a.x);
        spread_edges += fabsf(e.x);
    }
    ASSERT(spread_edges > spread_auto + 20.0f, "edges shift pulls fielders markedly wider toward the lines");
    return TEST_PASSED;
}

int test_formations_default_posts_places_arms_and_speed(void)
{
    int batter_order[ROSTER_SIZE];
    for (int i = 0; i < ROSTER_SIZE; i++) {
        batter_order[i] = i;
    }

    // Uniform / unrated roster preserves batter_order[0..8].
    PlayerData uniform[ROSTER_SIZE];
    memset(uniform, 0, sizeof(uniform));
    int out_uniform[PLAYERS_IN_TEAM];
    formations_default_posts(batter_order, uniform, out_uniform);
    for (int p = 0; p < PLAYERS_IN_TEAM; p++) {
        ASSERT_EQ(p, out_uniform[p], "uniform roster preserves batting order");
    }

    // Distinct ratings: slots 2 & 4 have top power (kopparit 7-8); slots 1 & 6 have top speed (polttajat 5-6).
    PlayerData rated[ROSTER_SIZE];
    memset(rated, 0, sizeof(rated));
    for (int i = 0; i < PLAYERS_IN_TEAM; i++) {
        rated[i].speed = 5;
        rated[i].power = 5;
    }
    rated[2].power = 10;
    rated[4].power = 9;
    rated[1].speed = 10;
    rated[6].speed = 9;

    int out_rated[PLAYERS_IN_TEAM];
    formations_default_posts(batter_order, rated, out_rated);
    int seen[PLAYERS_IN_TEAM] = {0};
    for (int p = 0; p < PLAYERS_IN_TEAM; p++) {
        ASSERT(out_rated[p] >= 0 && out_rated[p] < PLAYERS_IN_TEAM, "regular slot in range");
        ASSERT_EQ(0, seen[out_rated[p]], "each regular assigned once");
        seen[out_rated[p]] = 1;
    }
    ASSERT(
        (out_rated[7] == 2 && out_rated[8] == 4) || (out_rated[7] == 4 && out_rated[8] == 2),
        "strongest arms take the two koppari posts"
    );
    ASSERT(
        (out_rated[5] == 1 && out_rated[6] == 6) || (out_rated[5] == 6 && out_rated[6] == 1),
        "fastest remaining fielders take the two polttaja posts"
    );

    // formations_resolve_posts uses explicit fielding_order when valid, falls back when invalid/zeroed.
    TeamInfo team;
    memset(&team, 0, sizeof(team));
    memcpy(team.batter_order, batter_order, sizeof(batter_order));
    int resolved[PLAYERS_IN_TEAM];
    formations_resolve_posts(&team, resolved);
    for (int p = 0; p < PLAYERS_IN_TEAM; p++) {
        ASSERT_EQ(p, resolved[p], "zeroed fielding_order falls back to batter_order regulars");
    }

    memcpy(team.fielding_order, out_rated, sizeof(out_rated));
    formations_resolve_posts(&team, resolved);
    for (int p = 0; p < PLAYERS_IN_TEAM; p++) {
        ASSERT_EQ(out_rated[p], resolved[p], "valid fielding_order is respected");
    }
    return TEST_PASSED;
}
