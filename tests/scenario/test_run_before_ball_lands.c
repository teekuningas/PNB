#include "scenario_builder.h"
#include "foundation.h"
#include "state_validator.h"
#include "test_helpers.h"
#include "all_scenarios.h"
#include <stdio.h>

/**
 * TEST: Runner arrives at home BEFORE fair fly ball lands (§41 pending run).
 *
 * Scenario:
 * 1. Runner starts at 3rd base (already past the turning flag on the final approach to home).
 * 2. Batter hits a high fair fly ball (long air time).
 * 3. Runner touches home before the ball lands.
 * 4. Ball lands fair untouched after arrival.
 *
 * Expected: referee records a pending run at arrival and awards 1 run when the ball lands fair.
 */
int test_run_arrival_before_ball_lands(void)
{
    printf("\n=== TEST: Run Arrival Before Ball Lands ===\n");
    ScenarioContext* ctx = create_scenario();

    int runnerIndex = 1; // Different from batter

    // 1. Setup Runner at 3rd Base (physical state)
    place_runner_at_base(ctx, runnerIndex, BASE_THIRD, 0.0f);

    // 2. Move runner between corner flag and home to ensure quick arrival
    // run_left_point is at Z=-25, home_run_point is at Z=-0.65, home plate is around Z=0
    // Place runner at Z=-10 (between flag and home_run_point)
    Vector3D homeLoc = ctx->state->field_positions->pitch_plate;
    Vector3D startLoc = homeLoc;
    startLoc.z = -10.0f; // Between corner flag (-25) and home (-0.65)
    startLoc.x = -15.0f; // Left side (3rd base side)

    // Override physical state for precise positioning
    ctx->state->match->players[runnerIndex].body.location = startLoc;
    ctx->state->match->players[runnerIndex].body.previous_location = startLoc;

    // waypoint=1 means "past corner flag, run to home_run_point"
    // Runner is at Z=-10, which is between corner flag (Z=-25) and home_run_point (Z=-0.65)
    ctx->state->match->players[runnerIndex].path.waypoint = 1;

    printf(
        "Setup: Runner %d placed close to home at (%.1f, %.1f, %.1f)\n", runnerIndex, startLoc.x, startLoc.y, startLoc.z
    );

    // CRITICAL: Move fielders away so nobody catches the fly ball before it lands fair
    move_pitcher_away(ctx);
    Vector3D farAway = {ARENA_RIGHT_WALL_X - 3.0f, 0.0f, ARENA_BACK_BOARD_Z + 3.0f};
    for (int f = 0; f < TOTAL_PLAYERS; f++) {
        if (!player_is_fielding(ctx->state->match, f)) continue;
        ctx->state->match->players[f].body.location = farAway;
        ctx->state->match->players[f].body.home_location = farAway;
    }

    // 3. Initialize referee from physical state
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    state_validator_set_active(1);

    // 4. Trigger Runner to run home from 3rd
    trigger_player_run_to_next_base(ctx, runnerIndex, BASE_THIRD);

    // 5. Hit a fly ball into the official 42 m fair field (will stay in air for a while)
    Vector3D pitchPlate = ctx->state->field_positions->pitch_plate;
    Vector3D targetInField = {5.0f, 0.0f, -20.0f}; // Strictly inside the official 42 m fair field
    hold_fielders_still(ctx, 1000);
    hit_fly_ball_to_location(ctx, pitchPlate, targetInField);

    int runsAtStart = ctx->state->rules->half_inning.runs_in_inning;
    printf("Runs at start: %d\n", runsAtStart);

    // 6. Simulate frames
    int arrived = 0;
    int ballLanded = 0;
    int arrivalFrame = -1;
    int landingFrame = -1;

    for (int i = 0; i < 300; i++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state remains valid through pending run resolution");

        // Log transient events
        if (ctx->state->match->events.ball_hit_ground) {
            printf("EVENT: ball_hit_ground at Frame %d\n", i);
        }
        if (ctx->state->match->events.player_arrived_at_base) {
            printf(
                "EVENT: player_arrived_at_base at Frame %d (Base: %d)\n", i,
                ctx->state->match->players[runnerIndex].batting.presence.base_id
            );
        }

        // Check Arrival
        if (ctx->state->match->players[runnerIndex].batting.presence.base_id == BASE_HOME_SCORED && !arrived) {
            arrived = 1;
            arrivalFrame = i;
            printf(
                "Frame %d: Runner arrived at HOME. (Ball Height: %.2f, Rules Live: %d)\n", i,
                ctx->state->match->ball.location.y, ctx->state->rules->between_pitch.has_ball_hit_ground
            );
        }

        // Check Ball Landing (Rule State)
        if (ctx->state->rules->between_pitch.has_ball_hit_ground && !ballLanded) {
            ballLanded = 1;
            landingFrame = i;
            printf("Frame %d: Ball hit ground. Game is now LIVE.\n", i);
        }

        if (arrived && ballLanded) break;
    }

    int runsAfter = ctx->state->rules->half_inning.runs_in_inning;
    state_validator_set_active(0);
    cleanup_scenario(ctx);

    ASSERT_EQ(1, arrived, "Runner should arrive at home");
    ASSERT_EQ(1, ballLanded, "Ball should land fair");
    ASSERT(arrivalFrame < landingFrame, "Setup: runner must arrive BEFORE ball lands");
    ASSERT_EQ(runsAtStart + 1, runsAfter, "Run should be scored when fair ball lands after arrival");

    return TEST_PASSED;
}
