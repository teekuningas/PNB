#include "scenario_builder.h"
#include "rules_state.h"
#include "world.h"
#include "referee.h"
#include "game_consolidation.h"
#include "test_helpers.h"
#include "all_contracts.h"

/**
 * CONTRACT: Once the referee has decided the inning is ending
 * (end_of_inning_state != NONE), pending runs must NOT be cashed in.
 *
 * This prevents runs from being awarded during the ~200 frame
 * "END OF INNING" display timer.
 *
 * Preconditions:
 *   - end_of_inning_state = DETECTED (timer running)
 *   - A player has has_pending_run = 1
 *   - Ball has hit ground (trigger for resolve_pending_runs)
 *
 * Expected: Run is NOT awarded. Scoreboard unchanged.
 */
int test_no_pending_runs_during_end_of_inning(void)
{
    ScenarioContext* ctx = create_scenario();

    setup_batter_at_home(ctx, 1);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    // Set up the end-of-inning state (already decided)
    ctx->state->rules->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
    ctx->state->rules->referee.end_of_inning_timer = 50;

    // Set up a pending run ready to be cashed in
    ctx->state->rules->referee.batting_players[0].has_pending_run = 1;
    ctx->state->rules->referee.batting_players[0].base_at_pitch_start = BASE_FIRST;
    ctx->state->match->players[0].batting.presence.base_id = BASE_HOME;
    ctx->state->match->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;

    // Ball has hit ground (trigger for resolve_pending_runs)
    ctx->state->rules->between_pitch.has_ball_hit_ground = 1;
    ctx->state->rules->between_pitch.bat_outcome = BAT_OUTCOME_HIT;

    int runsBefore = scenario_phase_runs(ctx, 0);

    // Run 1 frame
    simulate_frames(ctx, 1);

    // Assert: no run was awarded
    ASSERT_EQ(runsBefore, scenario_phase_runs(ctx, 0), "Pending runs must NOT be cashed during end-of-inning");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/**
 * CONTRACT: Once the referee has decided the inning is ending,
 * free walk runs must NOT be awarded.
 *
 * Preconditions:
 *   - end_of_inning_state = DETECTED
 *   - free_walk_accepted event fires
 *   - Free walk from 3rd base (would normally score a run)
 *
 * Expected: Run is NOT awarded. Scoreboard unchanged.
 */
int test_no_free_walk_runs_during_end_of_inning(void)
{
    ScenarioContext* ctx = create_scenario();

    setup_batter_at_home(ctx, 1);
    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    // Set up the end-of-inning state (already decided)
    ctx->state->rules->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
    ctx->state->rules->referee.end_of_inning_timer = 50;

    // Set up free walk acceptance from 3rd base (would normally score)
    ctx->state->match->events.free_walk_accepted = 1;
    ctx->state->match->free_walk.runner = 0;
    ctx->state->match->free_walk.from = BASE_THIRD;

    int runsBefore = scenario_phase_runs(ctx, 0);

    // Run 1 frame
    simulate_frames(ctx, 1);

    // Assert: no run was awarded
    ASSERT_EQ(runsBefore, scenario_phase_runs(ctx, 0), "Free walk runs must NOT be awarded during end-of-inning");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_normal_play_free_walk_offer_closes_on_end_of_inning(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    setup_batter_at_home(ctx, 1);
    place_runner_at_base(ctx, 0, BASE_FIRST, 0.0f);
    initialize_referee_from_physical_state(ctx);

    // 1. An already-open normal-play free-walk offer must close when the half-inning ends.
    m->free_walk = (FreeWalkEntitlement){.runner = 0, .from = BASE_FIRST, .to = BASE_SECOND};
    m->offers.free_walk = 1;
    r->scoreboard.period = 0;
    r->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
    ConsolidationOutput out;
    consolidation_update(
        m, ctx->state->field_positions, ctx->state->match_rosters, ctx->state->game_conclusion, r, &out
    );
    ASSERT_EQ(0, m->offers.free_walk, "open normal-play free-walk offer must close once end_of_inning_state fires");

    // 2. A BALL resolving during end_of_inning_state must not open a new normal-play offer either.
    r->half_inning.balls = 2;
    r->between_pitch.pitch_result = PITCH_RESULT_BALL;
    m->ball.pitch_in_flight = 1;
    consolidation_update(
        m, ctx->state->field_positions, ctx->state->match_rosters, ctx->state->game_conclusion, r, &out
    );
    ASSERT_EQ(0, m->offers.free_walk, "BALL resolving during normal-play end-of-inning must not open a free walk");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_pending_run_not_double_counted_on_same_tick_other_arrival(void)
{
    // 1. Regular pending run + another runner arriving on the same tick the fair ball hits ground.
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    setup_batter_at_home(ctx, 1);
    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    // Runner 0 already reached BASE_HOME_SCORED while the ball was in the air (has_pending_run == 1).
    m->players[0].batting.presence.base_id = BASE_HOME_SCORED;
    m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;
    r->referee.batting_players[0].has_pending_run = 1;
    r->referee.batting_players[0].has_scored = 0;

    // On this tick, the fair batted ball lands AND another runner arrives at a base.
    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    r->between_pitch.has_ball_hit_ground = 0;
    m->ball.location = (Vector3D){0.0f, 0.0f, -25.0f};
    m->events.ball_hit_ground = 1;
    m->events.player_arrived_at_base = 1;

    RefereeCalls calls;
    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );

    ASSERT_EQ(1, scenario_phase_runs(ctx, 0), "pending regular run must be counted once, never double-counted");
    ASSERT_EQ(0, r->referee.batting_players[0].has_pending_run, "pending flag cleared after scoring");
    ASSERT_EQ(1, r->referee.batting_players[0].has_scored, "runner marked scored");
    cleanup_scenario(ctx);

    // 2. Pending run of honor + another runner arriving on the same tick the fair ball hits ground.
    ctx = create_scenario();
    m = ctx->state->match;
    r = ctx->state->rules;
    setup_batter_at_home(ctx, 1);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    m->players[1].batting.presence.base_id = BASE_THIRD;
    m->players[1].batting.presence.state = PLAYER_STATE_ON_BASE;
    r->referee.batting_players[1].has_pending_run_of_honor = 1;
    r->referee.batting_players[1].run_of_honor_scored = 0;
    r->referee.batting_players[1].current_safety_base = BASE_THIRD;

    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    r->between_pitch.has_ball_hit_ground = 0;
    m->ball.location = (Vector3D){0.0f, 0.0f, -25.0f};
    m->events.ball_hit_ground = 1;
    m->events.player_arrived_at_base = 1;

    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );

    ASSERT_EQ(1, scenario_phase_runs(ctx, 0), "pending run of honor must be counted once, never double-counted");
    ASSERT_EQ(0, r->referee.batting_players[1].has_pending_run_of_honor, "pending run-of-honor flag cleared");
    ASSERT_EQ(1, r->referee.batting_players[1].run_of_honor_scored, "run of honor marked scored");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_immediate_run_after_non_fly_catch_without_ground_bounce(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    setup_batter_at_home(ctx, 1);
    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    // Non-fly catch already made (no active wounding evaluation, no ground hit yet).
    r->between_pitch.catch_has_been_made = 1;
    r->between_pitch.has_ball_hit_ground = 0;
    r->referee.wounding_evaluation_active = 0;
    r->referee.wounding_evaluation_finished = 0;

    m->players[0].batting.presence.base_id = BASE_HOME_SCORED;
    m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;
    m->events.player_arrived_at_base = 1;

    RefereeCalls calls;
    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );

    ASSERT_EQ(
        1, scenario_phase_runs(ctx, 0),
        "runner arriving with catch_has_been_made=1 and wounding_evaluation_active=0 must score immediately"
    );
    ASSERT_EQ(1, r->referee.batting_players[0].has_scored, "runner marked scored immediately");
    ASSERT_EQ(0, r->referee.batting_players[0].has_pending_run, "must not stall as a stranded pending run");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_free_walk_resolution_guards_status_scoring_and_ahead_safety(void)
{
    // 1. Runner already OUT when free_walk_accepted fires must NOT score or gain safety.
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    setup_batter_at_home(ctx, 1);
    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    r->referee.batting_players[0].status = PLAYER_STATUS_OUT;
    m->players[0].batting.presence.state = PLAYER_STATE_RUNNING;
    m->ball.holder = m->fielding_posts.baseman[BASE_HOME];
    m->ball.location = ctx->state->field_positions->pitch_plate;
    m->free_walk = (FreeWalkEntitlement){.runner = 0, .from = BASE_THIRD, .to = BASE_HOME_SCORED};
    m->events.free_walk_accepted = 1;

    RefereeCalls calls;
    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );
    ASSERT_EQ(PLAYER_STATUS_OUT, r->referee.batting_players[0].status, "runner burned at home stays OUT");
    ASSERT_EQ(0, r->referee.batting_players[0].has_scored, "OUT runner must not also be marked has_scored");
    ASSERT_EQ(0, scenario_phase_runs(ctx, 0), "OUT runner must not be awarded a free-walk run");
    cleanup_scenario(ctx);

    // 2. Runner already arriving at BASE_HOME_SCORED on the same tick free_walk_accepted fires must not double-score.
    ctx = create_scenario();
    m = ctx->state->match;
    r = ctx->state->rules;
    setup_batter_at_home(ctx, 1);
    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    r->between_pitch.has_ball_hit_ground = 1;
    m->players[0].batting.presence.base_id = BASE_HOME_SCORED;
    m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;
    m->events.player_arrived_at_base = 1;
    m->free_walk = (FreeWalkEntitlement){.runner = 0, .from = BASE_THIRD, .to = BASE_HOME_SCORED};
    m->events.free_walk_accepted = 1;

    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );
    ASSERT_EQ(1, scenario_phase_runs(ctx, 0), "same-tick home arrival + free-walk accept must award 1 run, not 2");
    cleanup_scenario(ctx);

    // 3. Runner entitled from BASE_FIRST who already holds BASE_THIRD safety must not be downgraded to BASE_SECOND.
    ctx = create_scenario();
    m = ctx->state->match;
    r = ctx->state->rules;
    setup_batter_at_home(ctx, 1);
    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    m->free_walk = (FreeWalkEntitlement){.runner = 0, .from = BASE_FIRST, .to = BASE_SECOND};
    m->events.free_walk_accepted = 1;

    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );
    ASSERT_EQ(
        BASE_THIRD, r->referee.batting_players[0].current_safety_base,
        "free walk from 1st must not downgrade safety of a runner who already reached 3rd"
    );
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_tuplahaava_third_base_runner_out_when_ball_at_home(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    setup_batter_at_home(ctx, 1);
    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    // Put runner 0 in WOUND_PENDING_DOUBLE off 3rd (foul_state=DETECTED isolates update_tuplahaava_logic
    // from update_force_outs so this directly exercises WOUND_PENDING_DOUBLE's BASE_HOME_SCORED check).
    r->referee.batting_players[0].status = PLAYER_STATUS_WOUND_PENDING_DOUBLE;
    r->referee.batting_players[0].base_at_pitch_start = BASE_THIRD;
    r->referee.batting_players[0].current_safety_base = BASE_THIRD;
    r->referee.foul_state = FOUL_STATE_DETECTED;
    r->referee.foul_timer = 1;
    m->players[0].batting.presence.base_id = BASE_THIRD;
    m->players[0].batting.presence.state = PLAYER_STATE_RUNNING;

    m->ball.holder = m->fielding_posts.baseman[BASE_HOME];
    m->ball.location = ctx->state->field_positions->pitch_plate;

    RefereeCalls calls;
    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );

    ASSERT_EQ(
        PLAYER_STATUS_OUT, r->referee.batting_players[0].status,
        "WOUND_PENDING_DOUBLE runner leaving 3rd must be OUT when ball is held at home"
    );
    ASSERT_EQ(1, r->half_inning.outs, "out recorded for 3rd-base tuplahaava home burn");
    ASSERT_EQ(BASE_NONE, r->referee.batting_players[0].current_safety_base, "source safety cleared on OUT");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
