#include "scenario_builder.h"
#include "foundation.h"
#include "test_helpers.h"
#include "all_scenarios.h"
#include <stdio.h>
#include <math.h>

/**
 * TEST 1: Runner scores from third base to home
 */
int test_runner_scores_from_third(void)
{
    ScenarioContext* ctx = create_scenario();

    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);

    // CRITICAL: Move pitcher away from home BEFORE initialization
    // Otherwise pitcher will catch any ball near home plate
    move_pitcher_away(ctx);
    // Also move other fielder that might interfere

    // Initialize referee state from physical setup
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    // Set runtime state AFTER initialization to avoid it being reset
    ctx->state->match->players[0].path.waypoint = 1;

    // Drop ball in the outfield so it hits ground naturally
    Vector3D ballTarget = {30.0f, 0.0f, 40.0f}; // Far in outfield, away from any base
    place_ball_over_location(ctx, ballTarget);

    // checkForRun removed - referee uses player_arrived_at_base event now
    trigger_player_run_to_next_base(ctx, 0, BASE_THIRD);

    simulate_frames(ctx, 450);

    int runs = ctx->state->rules->half_inning.runs_in_inning;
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
    r->scoreboard.inning = 3; // bottom of final inning (team 1 batting)
    r->scoreboard.plays_first = 0;
    r->scoreboard.teams[0].runs = 2;
    r->scoreboard.teams[1].runs = 2;

    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    m->players[0].path.waypoint = 1;
    Vector3D ballTarget = {30.0f, 0.0f, 40.0f};
    place_ball_over_location(ctx, ballTarget);
    trigger_player_run_to_next_base(ctx, 0, BASE_THIRD);

    int saw_decisive = 0;
    int scored_waypoint = -1;
    Vector3D scored_target = {0};
    for (int f = 0; f < 450; f++) {
        simulate_frames(ctx, 1);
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

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
