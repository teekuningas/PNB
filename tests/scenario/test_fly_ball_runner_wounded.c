#include "scenario_builder.h"
#include "world.h"
#include "test_helpers.h"
#include "all_scenarios.h"
#include <stdio.h>
#include <math.h>

/**
 * TEST 3: Runner wounded on fly ball
 */
int test_fly_ball_runner_wounded(void)
{
    ScenarioContext* ctx = create_scenario();
    place_runner_at_base(ctx, 0, BASE_FIRST, 0.0f);
    setup_batter_at_home(ctx, 1);

    move_pitcher_away(ctx);

    int fielderIdx = 15;
    Vector3D fielderLoc = ctx->state->field_positions->third_base;
    ctx->state->match->players[fielderIdx].body.location = fielderLoc;
    ctx->state->match->players[fielderIdx].body.home_location = fielderLoc;

    // Initialize referee state from physical setup
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    trigger_player_run_to_next_base(ctx, 0, BASE_FIRST);
    hit_fly_ball_to_location(ctx, ctx->state->field_positions->pitch_plate, fielderLoc);

    int woundDetected = 0;
    for (int frame = 0; frame <= 800; frame += 50) {
        if (frame > 0) simulate_frames(ctx, 50);
        if (ctx->state->match->players[0].batting.presence.state == PLAYER_STATE_WOUNDED ||
            ctx->state->match->players[0].batting.presence.base_id == BASE_NONE) {
            woundDetected = 1;
            break;
        }
    }

    cleanup_scenario(ctx);
    ASSERT_EQ(1, woundDetected, "Runner should be wounded");
    return TEST_PASSED;
}

/**
 * §36 / §33: a koppi caught at 3rd base while the runner from 1st is still on his way to 2nd. The ball is
 * held at 3rd — the base after the one he is running to — so it can never burn him: he is wounded when he
 * reaches 2nd. Checked on every frame, since the race this guards was a single frame: the one he arrives.
 */
int test_koppi_held_two_bases_ahead_wounds_the_arriving_runner(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    const RefereeState* ref = &ctx->state->rules->referee;
    place_runner_at_base(ctx, 0, BASE_FIRST, 0.0f);
    setup_batter_at_home(ctx, 1);
    move_pitcher_away(ctx);

    const int fielderIdx = 15;
    const Vector3D third = ctx->state->field_positions->third_base;
    m->players[fielderIdx].body.location = third;
    m->players[fielderIdx].body.home_location = third;

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    trigger_player_run_to_next_base(ctx, 0, BASE_FIRST);
    hit_fly_ball_to_location(ctx, ctx->state->field_positions->pitch_plate, third);

    int caught_before_arrival = 0;
    int wounded = 0;
    for (int f = 0; f < 800 && !wounded; f++) {
        simulate_frames(ctx, 1);
        if (ref->wounding_evaluation_finished && m->players[0].batting.presence.base_id == BASE_FIRST) {
            caught_before_arrival = 1;
        }
        ASSERT_TRUE(
            ref->batting_players[0].status != PLAYER_STATUS_OUT, "§36: never burnt by a ball held two bases ahead"
        );
        wounded = (ref->batting_players[0].status == PLAYER_STATUS_WOUNDED);
    }
    ASSERT_EQ(1, caught_before_arrival, "setup: the koppi is confirmed while he is still on his way to 2nd");
    ASSERT_EQ(1, wounded, "§36: he is wounded on reaching 2nd");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
