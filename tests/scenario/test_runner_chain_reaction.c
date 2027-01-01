#include "scenario_builder.h"
#include "state_validator.h"
#include "world.h"
#include "test_helpers.h"
#include "all_scenarios.h"
#include <stdio.h>
#include <math.h>

/**
 * TEST 4: Runner Chain Reaction (§20(1) displacement, no catch)
 * Runner A runs to base 2 where Runner B is standing.
 * Expected: A gets 2nd safety, B loses 2nd safety and starts running toward 3rd.
 */
int test_runner_chain_reaction_no_catch(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    // Runner B (Lead) at 2nd base
    place_runner_at_base(ctx, 1, BASE_SECOND, 0.0f);
    // Runner A (Rear) at 60% to 2nd
    place_runner_at_base(ctx, 0, BASE_FIRST, 0.6f);
    setup_batter_at_home(ctx, 2);

    // Move fielders to far corner inside ArenaGeometry so they don't interfere
    const Vector3D away = {ARENA_RIGHT_WALL_X - 3.0f, 0.0f, ARENA_BACK_BOARD_Z + 3.0f};
    for (int f = 0; f < TOTAL_PLAYERS; f++) {
        if (!player_is_fielding(m, f)) continue;
        m->players[f].body.location = away;
        m->players[f].body.home_location = away;
    }

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    state_validator_set_active(1);

    trigger_player_run_to_next_base(ctx, 0, BASE_FIRST);

    // Drop ball in deep fair outfield inside the official 42 m field
    const Vector3D ballTarget = {0.0f, 0.0f, -65.0f};
    hold_fielders_still(ctx, 450);
    place_ball_over_location(ctx, ballTarget);

    int arrivalFrame = -1;
    int leadStartedRunning = -1;
    int safetyTransferred = 0;
    Vector3D startB = m->players[1].body.location;

    for (int frame = 0; frame <= 400; frame++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state remains valid during chain reaction");

        int stateB = m->players[1].batting.presence.state;
        int baseA = m->players[0].batting.presence.base_id;
        Vector3D posB = m->players[1].body.location;

        if (baseA == BASE_SECOND && arrivalFrame == -1) {
            arrivalFrame = frame;
            if (r->referee.batting_players[0].current_safety_base == BASE_SECOND &&
                r->referee.batting_players[1].current_safety_base == BASE_NONE) {
                safetyTransferred = 1;
            }
        }

        if (leadStartedRunning == -1 && stateB == PLAYER_STATE_RUNNING) {
            leadStartedRunning = frame;
        }

        float dist = sqrtf(powf(posB.x - startB.x, 2) + powf(posB.z - startB.z, 2));
        if (dist > 5.0f || frame > 300) break;
    }

    state_validator_set_active(0);
    cleanup_scenario(ctx);

    ASSERT_EQ(1, (arrivalFrame != -1), "Runner A should arrive at 2nd");
    ASSERT_EQ(1, safetyTransferred, "§20(1): arriving Runner A acquires 2nd safety and displaces B");
    ASSERT_EQ(1, (leadStartedRunning != -1), "Runner B should start running after A arrives");

    return TEST_PASSED;
}
