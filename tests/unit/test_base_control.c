#include <math.h>
#include "test_helpers.h"
#include "vector_math.h"
#include "field_layout.h"
#include "base_control.h"
#include "field.h"
#include "rules_state.h"
#include "world.h"
#include <string.h>

int test_get_base_controller(void)
{
    MatchSession game;
    RefereeState referee;
    memset(&game, 0, sizeof(MatchSession));
    memset(&referee, 0, sizeof(RefereeState));

    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        referee.batting_players[i].current_safety_base = BASE_NONE;
        referee.batting_players[i].base_at_pitch_start = BASE_NONE;
        game.players[i].batting.presence.base_id = BASE_NONE;
    }

    // Base conditions: no one controls anything
    for (int i = 0; i < BASE_COUNT; i++) {
        ASSERT_EQ(-1, get_base_controller(&game, &referee, (BaseID)i), "Empty game should have no base controllers");
    }

    // Invalid base ID
    ASSERT_EQ(-1, get_base_controller(&game, &referee, BASE_NONE), "Invalid base should return -1");

    // Player 2 controls first base
    referee.batting_players[2].current_safety_base = BASE_FIRST;
    game.players[2].batting.presence.base_id = BASE_FIRST;
    referee.batting_players[2].base_at_pitch_start = BASE_HOME;

    ASSERT_EQ(2, get_base_controller(&game, &referee, BASE_FIRST), "Player 2 should control first base");

    // Multiple candidates for second base, prioritize higher base_at_pitch_start
    referee.batting_players[4].current_safety_base = BASE_SECOND;
    game.players[4].batting.presence.base_id = BASE_SECOND;
    referee.batting_players[4].base_at_pitch_start = BASE_FIRST; // Lower priority

    referee.batting_players[5].current_safety_base = BASE_SECOND;
    game.players[5].batting.presence.base_id = BASE_SECOND;
    referee.batting_players[5].base_at_pitch_start = BASE_SECOND; // Higher priority

    ASSERT_EQ(
        5, get_base_controller(&game, &referee, BASE_SECOND),
        "Player 5 should control second base due to higher start base"
    );

    // Player must have both safety and physically be there
    referee.batting_players[6].current_safety_base = BASE_THIRD; // Has safety
    game.players[6].batting.presence.base_id = BASE_SECOND; // But physically at second

    ASSERT_EQ(
        -1, get_base_controller(&game, &referee, BASE_THIRD), "No control if player is not physically at the base"
    );

    // Team 1 batting: referee slots stay 0..11, returned controller is permanent PlayerId 12 + slot
    game.batting_team = 1;
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        game.players[i].batting.presence.base_id = BASE_NONE;
    }
    for (int i = 0; i < ROSTER_SIZE; i++) {
        referee.batting_players[i].current_safety_base = BASE_NONE;
        referee.batting_players[i].base_at_pitch_start = BASE_NONE;
    }
    referee.batting_players[3].current_safety_base = BASE_FIRST;
    referee.batting_players[3].base_at_pitch_start = BASE_HOME;
    game.players[team_player_id(1, 3)].batting.presence.base_id = BASE_FIRST;
    ASSERT_EQ(
        team_player_id(1, 3), get_base_controller(&game, &referee, BASE_FIRST),
        "Team 1 base controller returns permanent PlayerId 15"
    );

    // §20 / §36 pure predicate: runner_holds_base
    RefereePlayerState legal = {.status = PLAYER_STATUS_ACTIVE, .current_safety_base = BASE_FIRST};
    ASSERT(runner_holds_base(&legal, BASE_FIRST), "active runner with safety holds his base");
    ASSERT(!runner_holds_base(&legal, BASE_SECOND), "does not hold a different base");
    ASSERT(!runner_holds_base(&legal, BASE_NONE), "never holds BASE_NONE");
    legal.current_safety_base = BASE_NONE;
    ASSERT(!runner_holds_base(&legal, BASE_FIRST), "safety stripped -> no longer holds base");
    legal.current_safety_base = BASE_FIRST;
    legal.status = PLAYER_STATUS_WOUND_PENDING;
    ASSERT(!runner_holds_base(&legal, BASE_FIRST), "koppi-doomed runner does not hold base");
    legal.status = PLAYER_STATUS_WOUND_MARKED;
    ASSERT(!runner_holds_base(&legal, BASE_FIRST), "koppi-marked runner does not hold base");
    legal.status = PLAYER_STATUS_WOUND_PENDING_DOUBLE;
    ASSERT(!runner_holds_base(&legal, BASE_FIRST), "tuplahaava runner does not hold safe base");

    return TEST_PASSED;
}

int test_get_ball_at_base_index(void)
{
    MatchSession game;
    FieldPositions fp;

    memset(&game, 0, sizeof(MatchSession));
    memset(&fp, 0, sizeof(FieldPositions));

    // No one has ball
    game.ball.holder = -1;
    ASSERT_EQ(-1, get_ball_at_base_index(&game, &fp), "Returns -1 if no one has ball");

    // Someone has ball, setup bases
    game.ball.holder = 14;

    // Set up pitch plate and home radius check
    fp.pitch_plate = (Vector3D){0.0f, 0.0f, 0.0f};
    game.ball.location = (Vector3D){0.0f, 0.0f, 1.0f}; // Inside home area

    // Home base uses HOME_LINE_Z check (usually 0 in game coordinates, assuming 0 here)
    // By setting z=1.0 and x=0, dx=0, dz=1, which should be within HOME_RADIUS
    ASSERT_EQ(0, get_ball_at_base_index(&game, &fp), "Returns 0 for Home Base");

    // Test first base
    fp.first_base = (Vector3D){-20.0f, 0.0f, -20.0f};
    game.ball.location = fp.first_base;
    ASSERT_EQ(1, get_ball_at_base_index(&game, &fp), "Returns 1 for First Base");

    // Test second base
    fp.second_base = (Vector3D){20.0f, 0.0f, -40.0f};
    game.ball.location = fp.second_base;
    ASSERT_EQ(2, get_ball_at_base_index(&game, &fp), "Returns 2 for Second Base");

    // Test third base
    fp.third_base = (Vector3D){30.0f, 0.0f, -20.0f};
    game.ball.location = fp.third_base;
    ASSERT_EQ(3, get_ball_at_base_index(&game, &fp), "Returns 3 for Third Base");

    return TEST_PASSED;
}

// Everybody who belongs on a base stands in it, with room for the other, on the shapes the field drawings give.
int test_players_stand_inside_their_bases(void)
{
    FieldPositions fp;
    field_init_positions(&fp);
    const Vector3D posts[] = {fp.first_base_post, fp.second_base_post, fp.third_base_post};
    const Vector3D runners[] = {fp.first_base_run, fp.second_base_run, fp.third_base_run};
    const Vector3D centres[] = {fp.first_base, fp.second_base, fp.third_base};
    for (int i = 0; i < 3; i++) {
        const BaseID base = (BaseID)(BASE_FIRST + i);
        ASSERT(base_touched(&fp, base, posts[i].x, posts[i].z), "a baseman stands in his base");
        ASSERT(base_touched(&fp, base, runners[i].x, runners[i].z), "a runner stops in the base");
        ASSERT(vec3_distance_xz(&posts[i], &centres[i]) < BASE_RADIUS, "well inside its circle");
        ASSERT(vec3_distance_xz(&runners[i], &centres[i]) < BASE_RADIUS, "well inside its circle");
        ASSERT(vec3_distance_xz(&posts[i], &runners[i]) > 1.2f, "and they do not stand on each other");
        ASSERT(fabsf(posts[i].x) < fabsf(fp.left_point.x) - 0.5f, "a baseman stands in the field, not on its line");
    }
    // First base is only the quarter beyond its corner: a metre towards home of it is not the base.
    ASSERT(!base_touched(&fp, BASE_FIRST, fp.first_base.x + 0.8f, fp.first_base.z + 1.0f), "not towards home");
    ASSERT(!base_touched(&fp, BASE_FIRST, fp.first_base.x - 1.5f, fp.first_base.z - 1.0f), "not over the side line");
    ASSERT(!base_touched(&fp, BASE_SECOND, fp.second_base.x + 1.0f, fp.second_base.z), "not outside the field");
    ASSERT(!base_touched(&fp, BASE_THIRD, fp.third_base.x - 1.0f, fp.third_base.z), "not outside the field");
    return TEST_PASSED;
}

// The outline the chalk draws, walked round from the drawings' own angles: inside it is the base, and a foot's reach
// beyond it is not.
int test_bases_are_the_shapes_that_are_drawn(void)
{
    FieldPositions fp;
    field_init_positions(&fp);
    const float to_corner = atan2f(fp.left_point.z - fp.first_base.z, fp.left_point.x - fp.first_base.x);
    const float to_second = atan2f(fp.second_base.z - fp.first_base.z, fp.second_base.x - fp.first_base.x);
    const struct {
        BaseID base;
        Vector3D centre;
        float radius, from, to;
    } arcs[] = {
        {BASE_HOME, {0.0f, 0.0f, HOME_LINE_Z}, HOME_RADIUS, 0.0f, PI},
        {BASE_FIRST, fp.first_base, BASE_RADIUS, to_corner, to_second},
        {BASE_SECOND, fp.second_base, BASE_RADIUS, 0.5f * PI, 1.5f * PI},
        {BASE_THIRD, fp.third_base, BASE_RADIUS, -0.5f * PI, 0.5f * PI},
    };
    for (int a = 0; a < 4; a++) {
        const Vector3D c = arcs[a].centre;
        for (int i = 0; i <= 20; i++) {
            const float angle = arcs[a].from + (arcs[a].to - arcs[a].from) * (float)i / 20.0f;
            for (float r = 0.0f; r <= arcs[a].radius; r += 0.5f) {
                ASSERT(base_touched(&fp, arcs[a].base, c.x + r * cosf(angle), c.z + r * sinf(angle)), "drawn is base");
            }
            const float out = arcs[a].radius + 0.5f;
            ASSERT(
                !base_touched(&fp, arcs[a].base, c.x + out * cosf(angle), c.z + out * sinf(angle)), "beyond it is not"
            );
        }
        const float across = 0.5f * (arcs[a].from + arcs[a].to) + PI;
        ASSERT(!base_touched(&fp, arcs[a].base, c.x + cosf(across), c.z + sinf(across)), "nor is behind its line");
    }

    const Vector3D straight_in = {fp.second_base.x - 13.0f, 0.0f, fp.second_base.z};
    ASSERT_FLOAT_EQ(9.6f, metres_to_base(&fp, BASE_SECOND, straight_in, fp.second_base), 0.02f, "ten less a foot");
    ASSERT_FLOAT_EQ(
        0.0f, metres_to_base(&fp, BASE_SECOND, fp.second_base, fp.second_base_post), 1e-6f, "already there"
    );
    return TEST_PASSED;
}

// §14: field bases share the drawn 3 m shape + FOOT_REACH, while kotipesä includes the 7 m suoja-alue
// behind kotiraja (so home_run_point at (-6.0, -1.30) counts as touching home for inside runners,
// whereas fielders under §15 use the 5 m inner arc).
int test_runner_touches_base_and_home_safety_area(void)
{
    FieldPositions fp;
    field_init_positions(&fp);

    // 1st, 2nd, 3rd bases: runner_touches_base agrees with base_touched at stop points and just outside rim.
    const float foot_reach = 0.40f; // mirrors FOOT_REACH in field_layout.c
    ASSERT(runner_touches_base(&fp, BASE_FIRST, fp.first_base_run.x, fp.first_base_run.z), "1st stop touches 1st");
    ASSERT(runner_touches_base(&fp, BASE_SECOND, fp.second_base_run.x, fp.second_base_run.z), "2nd stop touches 2nd");
    ASSERT(runner_touches_base(&fp, BASE_THIRD, fp.third_base_run.x, fp.third_base_run.z), "3rd stop touches 3rd");
    ASSERT(
        !runner_touches_base(&fp, BASE_SECOND, fp.second_base.x - BASE_RADIUS - foot_reach - 0.1f, fp.second_base.z),
        "just beyond 2nd rim + foot reach does not touch"
    );
    ASSERT(
        runner_touches_base(&fp, BASE_SECOND, fp.second_base.x - BASE_RADIUS - foot_reach + 0.05f, fp.second_base.z),
        "within foot reach of 2nd rim touches 2nd"
    );

    // §14 vs §15 at kotipesä: home_run_point (-6.0, -1.30) is inside 7 m suoja-alue but outside 5 m inner arc.
    ASSERT(
        runner_touches_base(&fp, BASE_HOME, fp.home_run_point.x, fp.home_run_point.z),
        "§14: home_run_point touches kotipesän suoja-alue"
    );
    ASSERT(
        runner_touches_base(&fp, BASE_HOME_SCORED, fp.home_run_point.x, fp.home_run_point.z),
        "§14: BASE_HOME_SCORED uses the same home touch zone"
    );
    ASSERT(
        !base_touched(&fp, BASE_HOME, fp.home_run_point.x, fp.home_run_point.z),
        "§15: fielder base_touched stays on the 5 m home arc, excluding (-6.0, -1.30)"
    );
    ASSERT(
        !runner_touches_base(&fp, BASE_HOME, fp.home_run_point.x, HOME_LINE_Z - foot_reach - 0.10f),
        "§14: just in front of kotiraja - foot_reach has not crossed home"
    );
    ASSERT(
        runner_touches_base(&fp, BASE_HOME, fp.home_run_point.x, HOME_LINE_Z - foot_reach + 0.05f),
        "§14: crossing kotiraja - foot_reach inside 7 m arc touches home"
    );

    // metres_to_runner_base measures exact remaining distance to touch (strictly less than to *_base_run).
    const Vector3D from_home = {0.0f, 0.0f, 1.0f};
    const float d_touch_1st = metres_to_runner_base(&fp, BASE_FIRST, from_home, fp.first_base_run);
    const float d_stop_1st = vec3_distance_xz(&from_home, &fp.first_base_run);
    ASSERT(d_touch_1st > 15.0f && d_touch_1st < d_stop_1st - 0.5f, "touching 1st is well before first_base_run");
    ASSERT_FLOAT_EQ(
        0.0f, metres_to_runner_base(&fp, BASE_HOME, fp.home_run_point, fp.home_run_point), 1e-6f,
        "already inside home safety area has 0 m remaining"
    );
    const Vector3D approach_home = {fp.home_run_point.x, 0.0f, HOME_LINE_Z - foot_reach - 5.0f};
    ASSERT_FLOAT_EQ(
        5.0f, metres_to_runner_base(&fp, BASE_HOME, approach_home, fp.home_run_point), 0.05f,
        "distance to touch kotiraja matches exact front edge"
    );

    return TEST_PASSED;
}
