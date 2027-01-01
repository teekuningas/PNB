#include "scenario_builder.h"
#include "foundation.h"
#include "state_validator.h"
#include "test_helpers.h"
#include "all_scenarios.h"
#include <stdio.h>
#include <math.h>

static void move_fielders_to_back_corner(ScenarioContext* ctx)
{
    MatchSession* m = ctx->state->match;
    const Vector3D corner = {ARENA_RIGHT_WALL_X - 3.0f, 0.0f, ARENA_BACK_BOARD_Z + 3.0f};
    for (int f = 0; f < TOTAL_PLAYERS; f++) {
        if (!player_is_fielding(m, f)) continue;
        m->players[f].body.location = corner;
        m->players[f].body.home_location = corner;
    }
}

/**
 * TEST 1: Runner scores from third base to home along the full 2-leg path (3rd -> flag -> home).
 */
int test_runner_scores_from_third(void)
{
    ScenarioContext* ctx = create_scenario();

    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    move_fielders_to_back_corner(ctx);

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    state_validator_set_active(1);

    // Drop fair ball in deep outfield inside the official 42 m field.
    const Vector3D ballTarget = {0.0f, 0.0f, -65.0f};
    hold_fielders_still(ctx, 600);
    place_ball_over_location(ctx, ballTarget);

    trigger_player_run_to_next_base(ctx, 0, BASE_THIRD);

    for (int f = 0; f < 550 && ctx->state->rules->half_inning.runs_in_inning == 0; f++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state remains valid while runner scores from 3rd");
    }

    int runs = ctx->state->rules->half_inning.runs_in_inning;
    state_validator_set_active(0);
    cleanup_scenario(ctx);
    ASSERT_EQ(1, runs, "Runner should have scored from third base");
    return TEST_PASSED;
}

/**
 * Playtest QoL — normal run scoring from 3rd base on a period-deciding play:
 *   1. Emits EVENT_DECISIVE_RUN rather than EVENT_INNING_ENDING.
 *   2. After touching home (BASE_HOME_SCORED), walks straight to body.home_location (waypoint == 2)
 *      instead of turning back out toward the sideline via move_player_out.
 */
int test_normal_walkoff_run_announces_decisive_run_and_walks_to_home_circle(void)
{
    ScenarioContext* ctx = create_scenario();
    StateInfo* st = ctx->state;
    MatchSession* m = st->match;
    GameRulesState* r = st->rules;

    r->scoreboard.period = 0;
    r->scoreboard.half_innings_in_period = 4;
    r->scoreboard.inning = 3; // bottom of final inning (team 0 batting when team 1 played first)
    r->scoreboard.plays_first = 1;
    scenario_set_phase_score(ctx, 2, 2);

    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    move_fielders_to_back_corner(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    state_validator_set_active(1);

    const Vector3D ballTarget = {0.0f, 0.0f, -65.0f};
    hold_fielders_still(ctx, 600);
    place_ball_over_location(ctx, ballTarget);
    trigger_player_run_to_next_base(ctx, 0, BASE_THIRD);

    int saw_decisive = 0;
    int scored_waypoint = -1;
    Vector3D scored_target = {0};
    for (int f = 0; f < 550; f++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state remains valid during walkoff run");
        if (st->announcement == EVENT_DECISIVE_RUN) {
            saw_decisive = 1;
            scored_waypoint = m->players[0].path.waypoint;
            scored_target = m->players[0].body.target_location;
            break;
        }
    }

    ASSERT_EQ(1, saw_decisive, "period-deciding run from 3rd must emit EVENT_DECISIVE_RUN");
    ASSERT_EQ(PLAYER_STATE_SCORED, (int)m->players[0].batting.presence.state, "runner enters PLAYER_STATE_SCORED");
    ASSERT_EQ(2, scored_waypoint, "home-plate scorer uses waypoint 2 (direct to home circle)");
    ASSERT_FLOAT_EQ(
        m->players[0].body.home_location.x, scored_target.x, 1e-4f, "home-plate scorer targets home_location.x directly"
    );
    ASSERT_FLOAT_EQ(
        m->players[0].body.home_location.z, scored_target.z, 1e-4f, "home-plate scorer targets home_location.z directly"
    );

    state_validator_set_active(0);
    cleanup_scenario(ctx);
    return TEST_PASSED;
}
