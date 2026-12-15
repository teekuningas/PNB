#include "scenario_builder.h"
#include "world.h"
#include "test_helpers.h"
#include "all_scenarios.h"
#include <stdio.h>
#include <math.h>

/**
 * TEST: Batter hits ground ball and runs all the way to third base for Run of Honor (§42 Kunniajuoksu)
 *
 * Simplified scenario:
 * 1. Batter at home
 * 2. Hit ground ball (batHit=1, hasHitGround=1)
 * 3. Ball placed far away so runner can safely advance
 * 4. Runner advances to each base sequentially
 * 5. Verify run of honor is scored at third base arrival
 */
int test_run_of_honor(void)
{
    printf("\n=== TEST: Run of Honor (Kunniajuoksu) ===\n");
    ScenarioContext* ctx = create_scenario();

    int batterIndex = 0;

    // 1. Setup PHYSICAL state: batter at home
    setup_batter_at_home(ctx, batterIndex);

    // CRITICAL: Move pitcher/fielders away BEFORE initialization so the batter can circle to 3rd
    move_pitcher_away(ctx);
    Vector3D farAway = {120.0f, 0.0f, -120.0f};
    for (int f = 0; f < TOTAL_PLAYERS; f++) {
        if (!player_is_fielding(ctx->state->match, f)) continue;
        ctx->state->match->players[f].body.location = farAway;
        ctx->state->match->players[f].body.home_location = farAway;
    }

    // 2. Initialize referee from physical state
    initialize_referee_from_physical_state(ctx);

    // 3. Emit pitch_released to snapshot base_at_pitch_start
    snapshot_pitch_start_state(ctx);

    printf("Setup: Batter %d at HOME\n", batterIndex);

    // 4. Drop fair batted ball in deep center outfield (§42 requires BAT_OUTCOME_HIT)
    Vector3D ballLocation = {0.0f, 0.0f, -65.0f};
    place_ball_over_location(ctx, ballLocation);
    ctx->state->rules->between_pitch.bat_outcome = BAT_OUTCOME_HIT;

    printf("Ball dropped towards (%.1f, %.1f, %.1f)\n", ballLocation.x, ballLocation.y, ballLocation.z);

    int runsAtStart = ctx->state->rules->half_inning.runs_in_inning;
    printf("Runs at start: %d\n\n", runsAtStart);

    // === Run to FIRST ===
    printf("--- Running HOME → FIRST ---\n");
    trigger_player_run_to_next_base(ctx, batterIndex, BASE_HOME);

    int framesFirst = 0;
    while (ctx->state->match->players[batterIndex].batting.presence.base_id != BASE_FIRST && framesFirst < 500) {
        simulate_frames(ctx, 1);
        framesFirst++;
    }
    printf(
        "Arrived at FIRST (frame %d), baseId=%d\n", framesFirst,
        ctx->state->match->players[batterIndex].batting.presence.base_id
    );

    if (ctx->state->match->players[batterIndex].batting.presence.base_id != BASE_FIRST) {
        printf("ERROR: Did not reach first base!\n");
        cleanup_scenario(ctx);
        return TEST_FAILED;
    }

    // === Run to SECOND ===
    printf("\n--- Running FIRST → SECOND ---\n");
    ctx->state->match->players[batterIndex].path.going_forward = 1;
    trigger_player_run_to_next_base(ctx, batterIndex, BASE_FIRST);

    int framesSecond = 0;
    while (ctx->state->match->players[batterIndex].batting.presence.base_id != BASE_SECOND && framesSecond < 500) {
        simulate_frames(ctx, 1);
        framesSecond++;
    }
    printf(
        "Arrived at SECOND (frame %d), baseId=%d\n", framesSecond,
        ctx->state->match->players[batterIndex].batting.presence.base_id
    );

    if (ctx->state->match->players[batterIndex].batting.presence.base_id != BASE_SECOND) {
        printf("ERROR: Did not reach second base!\n");
        cleanup_scenario(ctx);
        return TEST_FAILED;
    }

    // === Run to THIRD (RUN OF HONOR!) ===
    printf("\n--- Running SECOND → THIRD (Expecting Run of Honor!) ---\n");
    int runsBefore = ctx->state->rules->half_inning.runs_in_inning;
    printf("Runs before: %d\n", runsBefore);
    printf(
        "run_of_honor_scored flag before: %d\n",
        ctx->state->rules->referee.batting_players[batterIndex].run_of_honor_scored
    );

    ctx->state->match->players[batterIndex].path.going_forward = 1;
    trigger_player_run_to_next_base(ctx, batterIndex, BASE_SECOND);

    int framesThird = 0;
    int arrivedAtThird = 0;
    while (framesThird < 500) {
        simulate_frames(ctx, 1);
        framesThird++;

        if (ctx->state->match->players[batterIndex].batting.presence.base_id == BASE_THIRD && !arrivedAtThird) {
            arrivedAtThird = 1;
            printf("\n*** ARRIVED AT THIRD BASE (frame %d) ***\n", framesThird);
            printf("  baseId: %d\n", ctx->state->match->players[batterIndex].batting.presence.base_id);
            printf(
                "  base_at_pitch_start: %d (HOME)\n",
                ctx->state->rules->referee.batting_players[batterIndex].base_at_pitch_start
            );
            printf("  goingForward: %d\n", ctx->state->match->players[batterIndex].path.going_forward);
            printf(
                "  wounded: %d\n",
                ctx->state->match->players[batterIndex].batting.presence.state == PLAYER_STATE_WOUNDED
            );

            // Give referee a few frames to process
            simulate_frames(ctx, 20);
            break;
        }
    }

    if (!arrivedAtThird) {
        printf("ERROR: Did not reach third base after %d frames!\n", framesThird);
        cleanup_scenario(ctx);
        return TEST_FAILED;
    }

    // === VERIFICATION ===
    printf("\n--- VERIFICATION ---\n");
    int runsAfter = ctx->state->rules->half_inning.runs_in_inning;
    int runOfHonorFlag = ctx->state->rules->referee.batting_players[batterIndex].run_of_honor_scored;
    int playerStillAtThird = (ctx->state->match->players[batterIndex].batting.presence.base_id == BASE_THIRD);
    int hasScored = ctx->state->rules->referee.batting_players[batterIndex].has_scored;

    printf("Runs after: %d (expected: %d)\n", runsAfter, runsBefore + 1);
    printf("run_of_honor_scored: %d (should be 1)\n", runOfHonorFlag);
    printf("Still at third: %d (should be 1)\n", playerStillAtThird);
    printf("has_scored: %d (should be 0)\n", hasScored);

    cleanup_scenario(ctx);

    // Assertions
    ASSERT_EQ(runsBefore + 1, runsAfter, "Run of Honor should score 1 run");
    ASSERT_EQ(1, runOfHonorFlag, "run_of_honor_scored flag should be set");
    ASSERT_EQ(1, playerStillAtThird, "Runner should stay at third base");
    ASSERT_EQ(0, hasScored, "has_scored should be 0");

    printf("\n=== TEST PASSED ===\n");
    return TEST_PASSED;
}
