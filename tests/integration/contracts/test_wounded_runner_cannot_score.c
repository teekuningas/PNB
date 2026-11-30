#include "scenario_builder.h"
#include "rules_state.h"
#include "world.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "player_utils.h"

/**
 * CONTRACT: A runner with referee status >= WOUND_MARKED cannot score a run,
 * even if their physical state hasn't been consolidated to WOUNDED yet.
 *
 * This is the regression test for Bug #9 (wounded runner scores from 3rd).
 *
 * Root cause: update_runs Case B checked physical batting.presence.state == WOUNDED,
 * but consolidation (which sets physical state) runs AFTER the referee.
 * A WOUND_PENDING runner arriving at home had ON_BASE physical state
 * → is_regular_run returned true → illegitimate run scored.
 *
 * Fix: Also check referee->batting_players[i].status >= WOUND_MARKED.
 *
 * Scenario:
 *   1. Runner physically at HOME_SCORED with ON_BASE physical state
 *      (consolidation hasn't run yet to set WOUNDED)
 *   2. Referee status = WOUND_PENDING (doomed after catch)
 *   3. wounding_evaluation_finished = 1, catch_has_been_made = 1
 *   4. update_runs Case B fires → must NOT score a run
 */
int test_wounded_runner_cannot_score_run(void)
{
    ScenarioContext* ctx = create_scenario();

    // Place runner 0 at home_scored position physically (simulating arrival)
    // with referee status WOUND_PENDING (doomed but not yet physically wounded)
    ctx->state->match->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;
    ctx->state->match->players[0].batting.presence.base_id = BASE_HOME_SCORED;
    ctx->state->match->players[0].body.location = ctx->state->field_positions->pitch_plate;

    // Place batter at home (inactive for this test)
    setup_batter_at_home(ctx, 1);
    move_pitcher_away(ctx);

    // Initialize referee and snapshot
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    // Set runner's pitch-start base to HOME (so HOME_SCORED would be a valid "run" path)
    ctx->state->rules->referee.batting_players[0].base_at_pitch_start = BASE_HOME;

    // Key state: referee already decided this runner is doomed
    ctx->state->rules->referee.batting_players[0].status = PLAYER_STATUS_WOUND_PENDING;

    // Wounding evaluation is finished (timer expired, all marked)
    ctx->state->rules->referee.wounding_evaluation_finished = 1;
    ctx->state->rules->referee.wounding_evaluation_active = 0;

    // Ball was caught (this is WHY they're wounded)
    ctx->state->rules->between_pitch.catch_has_been_made = 1;
    ctx->state->rules->between_pitch.has_ball_hit_ground = 0;
    ctx->state->rules->between_pitch.bat_outcome = BAT_OUTCOME_HIT;

    // A fielder has the ball
    int fielderIdx = 15;
    ctx->state->match->ball.holder = fielderIdx;
    ctx->state->match->players[fielderIdx].body.location = ctx->state->field_positions->second_base;

    // Record runs before
    int battingTeamIndex = get_batting_team_index(&ctx->state->rules->scoreboard);
    int runsBefore = ctx->state->rules->scoreboard.teams[battingTeamIndex].runs;

    // Run 1 frame — update_runs Case B should fire but NOT award a run
    simulate_frames(ctx, 1);

    // Assert: no run scored
    int runsAfter = ctx->state->rules->scoreboard.teams[battingTeamIndex].runs;
    ASSERT_EQ(runsBefore, runsAfter, "Wounded runner (WOUND_PENDING) must not score a run");

    // Assert: runner was NOT marked as having scored
    ASSERT_EQ(
        0, ctx->state->rules->referee.batting_players[0].has_scored, "Wounded runner should not have has_scored set"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/*
 * CONTRACT (§33 / §36): A runner whose koppi wound is confirmed (WOUND_MARKED -> PLAYER_STATUS_WOUNDED)
 * on base B must NOT be overwritten to PLAYER_STATUS_OUT by update_force_outs on that same tick
 * when the ball is held at B+1 (before consolidation has moved the wounded player off base B).
 */
int test_wounded_runner_not_overwritten_by_same_frame_force_out(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    // Batter (player 0) arrived at 1st base after a fly catch; 2nd baseman holds the ball at 2nd.
    place_runner_at_base(ctx, 0, BASE_FIRST, 0.0f);
    setup_batter_at_home(ctx, 1);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);

    r->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
    r->referee.batting_players[0].current_safety_base = BASE_FIRST;
    r->referee.batting_players[0].status = PLAYER_STATUS_WOUND_MARKED;

    // Wounding timer is on its final tick (50 = 1.0 s threshold): this frame confirms WOUND_MARKED -> WOUNDED.
    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    r->between_pitch.catch_has_been_made = 1;
    r->between_pitch.has_ball_hit_ground = 0;
    r->referee.wounding_evaluation_active = 1;
    r->referee.wounding_evaluation_timer = 50;

    // Fielder 15 holds the ball at 2nd base (threatens runners leaving 1st base in update_force_outs).
    const int fielder = 15;
    m->ball.holder = fielder;
    m->ball.location = ctx->state->field_positions->second_base;
    m->players[fielder].body.location = ctx->state->field_positions->second_base;

    const int outs_before = r->half_inning.outs;
    simulate_frames(ctx, 1);

    ASSERT_EQ(
        PLAYER_STATUS_WOUNDED, (int)r->referee.batting_players[0].status,
        "confirmed wound on base B must stay WOUNDED even when ball is held at B+1 on the same tick"
    );
    ASSERT_EQ(outs_before, r->half_inning.outs, "same-frame wound confirmation must not charge a spurious out");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
