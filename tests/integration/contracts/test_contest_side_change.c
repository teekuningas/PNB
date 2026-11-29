#include "scenario_builder.h"
#include "rules_state.h"
#include "world.h"
#include "test_helpers.h"
#include "all_contracts.h"

// CONTRACT: in the home-run contest, the side change hands the next half-inning its FIRST pair.
//
// The pair counter is legal state, and the referee is its one runtime writer: the half-inning that has just
// played its last pair leaves the counter at pair_count, and the referee puts it back to 0 at the side change,
// on the frame it pronounces RESETTING. The physical reset in that same frame then sets up the pair the
// counter names — so if the counter were still at pair_count, nobody would be sent to the plate at all.
//
// The reset lived in consolidation's reset recipe until 2026-10-27, the one write to the legal world outside
// the referee. Nothing in the test house noticed it moving: the contest sim tests end each turn before the
// next half-inning's pairs begin. Ablating the referee's reset turns this red.
int test_contest_side_change_starts_from_the_first_pair(void)
{
    ScenarioContext* ctx = create_scenario();
    Scoreboard* sb = &ctx->state->rules->scoreboard;
    RefereeState* referee = &ctx->state->rules->referee;

    // The first half of the contest's first round, all five pairs played.
    sb->period = 4;
    sb->inning = sb->half_innings_in_period * 2 + 2;
    sb->pair_count = 5;
    ctx->state->rules->homerun_contest.pair_index = 5;

    // The other side's first pair: player 3 bats, player 4 runs from third.
    const int nextBattingTeam = (sb->inning + 1 + sb->plays_first + sb->period) % 2;
    for (int i = 0; i < MAX_HOMERUN_PAIRS; i++) {
        sb->teams[nextBattingTeam].batter_runner_indices[0][i] = -1;
        sb->teams[nextBattingTeam].batter_runner_indices[1][i] = -1;
    }
    sb->teams[nextBattingTeam].batter_runner_indices[0][0] = 3;
    sb->teams[nextBattingTeam].batter_runner_indices[1][0] = 4;

    // The referee has called the half-inning over and its timer is about to run out.
    referee->end_of_inning_state = END_INNING_STATE_DETECTED;
    referee->end_of_inning_timer = 200;

    simulate_frames(ctx, 1);

    ASSERT_EQ(PERIOD_TRANSITION_NONE, (int)referee->period_transition, "setup: a side change within the round");
    ASSERT_EQ(0, ctx->state->rules->homerun_contest.pair_index, "the next half-inning starts at pair one");
    ASSERT_EQ(
        PLAYER_STATE_AT_BAT, (int)ctx->state->match->players[3].batting.presence.state,
        "and that pair's batter is at the plate"
    );
    ASSERT_EQ(BASE_HOME, (int)ctx->state->match->players[3].batting.presence.base_id, "at home");
    ASSERT_EQ(BASE_THIRD, (int)ctx->state->match->players[4].batting.presence.base_id, "and its runner is on third");

    // Early bottom-half end (walk-off on pair 2 of 5): pair_index also resets unconditionally to 0
    // when the inning ends into GAME_OVER (no vestigial mid-range preservation).
    sb->inning = sb->half_innings_in_period * 2 + 3; // bottom half of round 1
    sb->teams[0].period3_runs = 0;
    sb->teams[1].period3_runs = 0;
    sb->teams[nextBattingTeam].runs = 2;
    sb->teams[(nextBattingTeam + 1) % 2].runs = 1;
    ctx->state->rules->homerun_contest.pair_index = 2;
    referee->end_of_inning_state = END_INNING_STATE_DETECTED;
    referee->end_of_inning_timer = 200;

    simulate_frames(ctx, 1);

    ASSERT_EQ(SCREEN_MAIN_MENU, (int)ctx->state->screen, "early walk-off leaves SCREEN_GAME");
    ASSERT_EQ(
        nextBattingTeam, ctx->state->game_conclusion->winner, "early walk-off populates GameConclusion with the winner"
    );
    ASSERT_EQ(0, ctx->state->rules->homerun_contest.pair_index, "pair_index resets to 0 on early contest end too");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
