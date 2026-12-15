#include "scenario_builder.h"
#include "rules_state.h"
#include "rules_pure/player_utils.h"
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
    Scoreboard nextSb = *sb;
    nextSb.inning += 1;
    const int nextBattingTeam = get_batting_team_index(&nextSb);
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
    const int next_bat_base = team_player_begin(nextBattingTeam);
    ASSERT_EQ(nextBattingTeam, ctx->state->match->batting_team, "batting_team flipped to the next team");
    ASSERT_EQ(
        PLAYER_STATE_AT_BAT, (int)ctx->state->match->players[next_bat_base + 3].batting.presence.state,
        "and that pair's batter is at the plate"
    );
    ASSERT_EQ(BASE_HOME, (int)ctx->state->match->players[next_bat_base + 3].batting.presence.base_id, "at home");
    ASSERT_EQ(
        BASE_THIRD, (int)ctx->state->match->players[next_bat_base + 4].batting.presence.base_id,
        "and its runner is on third"
    );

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

// CONTRACT (§8): Extra home-run contest rounds preserve exact PPL batting-order parity.
//   - Round 1 (period 4): Team A (plays_first) bats top, Team B bats bottom (tasoittava).
//   - Tied after Round 1 → Round 2 (period 5): Team B (tasoittava) CONTINUES batting first (B → A).
//   - Tied after Round 2 → Round 3 (period 6): normal side switch after A finishes R2 → Team B bats first (B → A).
int test_contest_extra_rounds_batting_parity(void)
{
    ScenarioContext* ctx = create_scenario();
    Scoreboard* sb = &ctx->state->rules->scoreboard;
    RefereeState* referee = &ctx->state->rules->referee;

    sb->plays_first = 0;
    sb->half_innings_in_period = 4;
    sb->period = 4;
    sb->inning = sb->half_innings_in_period * 2 + 3; // bottom half of Round 1 (team 1 batting)
    sb->pair_count = 5;
    sb->teams[0].runs = 2;
    sb->teams[1].runs = 2;
    sb->teams[0].period3_runs = 0;
    sb->teams[1].period3_runs = 0;
    ctx->state->rules->homerun_contest.pair_index = 5;

    ASSERT_EQ(1, get_batting_team_index(sb), "setup: team 1 has tasoittava in Round 1");

    // End Round 1 tied 2-2 → advance to Round 2 (period 5).
    referee->end_of_inning_state = END_INNING_STATE_DETECTED;
    referee->end_of_inning_timer = 200;
    simulate_frames(ctx, 1);

    ASSERT_EQ(5, sb->period, "§8: tied Round 1 advances period 4 -> 5");
    ASSERT_EQ(1, get_batting_team_index(sb), "§8: Round 1 tasoittava team (team 1) continues batting to open Round 2");

    // Simulate Round 2 bottom half (team 0 batting), tied 1-1 in Round 2 (3-3 overall).
    sb->inning += 1;
    ASSERT_EQ(0, get_batting_team_index(sb), "§8: team 0 bats bottom half of Round 2");
    sb->pair_count = 3;
    sb->teams[0].runs = 1;
    sb->teams[1].runs = 1;
    ctx->state->rules->homerun_contest.pair_index = 3;
    ctx->state->screen = SCREEN_GAME;
    referee->end_of_inning_state = END_INNING_STATE_DETECTED;
    referee->end_of_inning_timer = 200;
    simulate_frames(ctx, 1);

    ASSERT_EQ(6, sb->period, "§8: tied Round 2 advances period 5 -> 6");
    ASSERT_EQ(
        1, get_batting_team_index(sb),
        "§8: Round 3 switches sides normally after team 0 ended Round 2 (so team 1 bats first)"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
