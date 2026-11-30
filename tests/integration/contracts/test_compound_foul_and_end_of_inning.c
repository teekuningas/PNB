#include "scenario_builder.h"
#include "rules_state.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "referee.h"

int test_compound_foul_and_end_of_inning(void)
{
    ScenarioContext* ctx = create_scenario();

    // Set 2 strikes and 2 outs
    ctx->state->rules->half_inning.strikes = 2;
    ctx->state->rules->half_inning.outs = 2;

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx); // This calls update_referee with pitch_released=1

    // Set up foul ball hit on this exact frame
    ctx->state->match->events.ball_hit_by_bat = 1;
    ctx->state->match->events.ball_hit_ground = 1;
    ctx->state->rules->between_pitch.has_ball_hit_ground = 0;
    ctx->state->rules->between_pitch.bat_outcome = BAT_OUTCOME_HIT;

    // Put ball out of bounds
    ctx->state->match->ball.location.x = 200.0f;

    // Run exactly 1 pipeline frame
    simulate_frames(ctx, 1);

    // Assert: We bypassed FOUL_STATE_DETECTED entirely because the inning is ending
    ASSERT_EQ(FOUL_STATE_NONE, ctx->state->rules->referee.foul_state, "Should not enter foul state when inning ends");

    // Assert: We jumped directly to END_INNING_STATE_DETECTED
    ASSERT_EQ(
        END_INNING_STATE_DETECTED, ctx->state->rules->referee.end_of_inning_state,
        "Did not jump to END_INNING_STATE_DETECTED"
    );

    // Assert: The foul consequence (Strike 3 -> Out 3) was applied instantly
    ASSERT_EQ(3, ctx->state->rules->half_inning.strikes, "Strikes not incremented to 3");
    ASSERT_EQ(3, ctx->state->rules->half_inning.outs, "Outs not incremented to 3");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/*
 * CONTRACT (§12 / §19(1) / §35): During FOUL_STATE_DETECTED, an illegal hit grants NO safety at
 * any target base and NEVER triggers a §12 last-batter side change — even when the last batter
 * reached 1st (before or during the foul grace window), no jokers remain, and a fielder returns
 * the short foul ball home within the 2-second grace window.
 */
int test_foul_grace_blocks_safety_and_last_batter_inning_end(void)
{
    // Subcase A: last batter arrives at 1st DURING FOUL_STATE_DETECTED with ball returned home.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        setup_batter_at_home(ctx, 0);
        setup_pitcher_ready(ctx);
        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);

        // Last batter in turn, 0 jokers remaining, 1st-strike foul pending reset.
        r->half_inning.jokers_left = 0;
        r->half_inning.runs_in_inning = 2;
        r->half_inning.last_batter.designated_index = 0;
        r->half_inning.last_batter.has_batted_again = 1;
        r->referee.foul_state = FOUL_STATE_DETECTED;
        r->referee.foul_timer = 20;

        // Batter physically arrives at 1st during the foul grace window; lukkari already holds ball home.
        m->players[0].batting.presence.base_id = BASE_FIRST;
        m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;
        give_ball_to_pitcher(ctx);

        simulate_frames(ctx, 1);

        ASSERT_EQ(
            BASE_HOME, (int)r->referee.batting_players[0].current_safety_base,
            "§35: arrival during FOUL_STATE_DETECTED must not grant BASE_FIRST safety"
        );
        ASSERT_EQ(
            0, r->half_inning.last_batter.turn_exhausted, "1st-strike foul must not mark last-batter turn exhausted"
        );
        ASSERT_EQ(
            END_INNING_STATE_NONE, (int)r->referee.end_of_inning_state,
            "returning a short foul ball home must not end the half-inning"
        );
        ASSERT_EQ(FOUL_STATE_DETECTED, (int)r->referee.foul_state, "foul state stays active until reset");
        cleanup_scenario(ctx);
    }

    // Subcase B: last batter ALREADY reached 1st BEFORE the foul bounced (current_safety_base == BASE_FIRST),
    // then foul is detected and a fielder returns the short foul ball home during the grace window.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        setup_batter_at_home(ctx, 0);
        setup_pitcher_ready(ctx);
        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);

        r->half_inning.jokers_left = 0;
        r->half_inning.runs_in_inning = 2;
        r->half_inning.last_batter.designated_index = 0;
        r->half_inning.last_batter.has_batted_again = 1;
        r->referee.foul_state = FOUL_STATE_DETECTED;
        r->referee.foul_timer = 20;

        // Batter had already reached 1st while the foul fly was in the air (no longer holds BASE_HOME).
        m->players[0].batting.presence.base_id = BASE_FIRST;
        m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;
        r->referee.batting_players[0].current_safety_base = BASE_FIRST;
        give_ball_to_pitcher(ctx);

        simulate_frames(ctx, 1);

        ASSERT_EQ(
            0, r->half_inning.last_batter.turn_exhausted,
            "§19(1): foul arrival before bounce must not exhaust the last batter's turn"
        );
        ASSERT_EQ(
            END_INNING_STATE_NONE, (int)r->referee.end_of_inning_state,
            "ball returned home during foul grace window must not cancel foul reset or end inning"
        );
        ASSERT_EQ(FOUL_STATE_DETECTED, (int)r->referee.foul_state, "foul state stays active");
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}
