#include "all_contracts.h"
#include "main_menu.h"
#include "menu_types.h"
#include "period_summary_menu.h"
#include "scenario_builder.h"
#include "test_helpers.h"
#include <string.h>

// CONTRACT: every pause inside a match (between periods, before a super inning, before a contest round) opens
// the period summary with a snapshot of the periods played, holds until Action 1, and then opens the first
// line-up the flow shows, its teams from the scoreboard. Team 2 is the AI's here, so only Team 1's screen shows.
int test_period_summary_menu_transitions(void)
{
    ScenarioContext* ctx = create_scenario();
    StateInfo* st = ctx->state;
    Scoreboard* sb = &st->rules->scoreboard;
    sb->teams[0].value = 1;
    sb->teams[1].value = 2;
    sb->teams[0].control = CONTROL_PLAYER_1;
    sb->teams[1].control = CONTROL_AI;
    sb->teams[0].period0_runs = 3;
    sb->teams[1].period0_runs = 1;
    sb->teams[0].period1_runs = 0;
    sb->teams[1].period1_runs = 2;
    sb->teams[0].period2_runs = 1;
    sb->teams[1].period2_runs = 1;
    sb->teams[0].period3_runs = 2;
    sb->teams[1].period3_runs = 2;

    MenuData menuData;
    MenuInfo menuInfo;
    KeyStates keys;
    unsigned int rng_seed = 42u;

    // 1. Between periods: the summary, then the first batting order
    memset(&menuData, 0, sizeof(menuData));
    memset(&keys, 0, sizeof(keys));
    sb->period = 1;
    menuInfo.mode = MENU_ENTRY_INTER_PERIOD;
    st->change_screen = 1;

    update_main_menu(st, &menuData, &menuInfo, &keys, NULL, NULL, NULL, &rng_seed);
    ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)menuData.stage, "INTER_PERIOD opens period summary first");
    ASSERT_EQ(MATCH_FLOW_BETWEEN_PERIODS, (int)menuData.period_summary.flow, "the summary knows what comes next");
    ASSERT_EQ(3, menuData.period_summary.period0_runs[0], "summary snapshots team 0 period 1 runs");
    ASSERT_EQ(1, menuData.period_summary.period0_runs[1], "summary snapshots team 1 period 1 runs");
    ASSERT_EQ(0, menuData.period_summary.team_ids[0], "summary snapshots team 0 roster index");
    ASSERT_EQ(1, menuData.period_summary.team_ids[1], "summary snapshots team 1 roster index");

    // Without Action 1, the summary stays
    update_main_menu(st, &menuData, &menuInfo, &keys, NULL, NULL, NULL, &rng_seed);
    ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)menuData.stage, "summary holds until KEY_2 is released");

    // Action 1 opens the first batting order
    keys.released[0][KEY_2] = 1;
    update_main_menu(st, &menuData, &menuInfo, &keys, NULL, NULL, NULL, &rng_seed);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER, (int)menuData.stage, "Action 1 opens the first batting order");
    ASSERT_EQ(0, menuData.batting_order.team, "Team 1's");
    ASSERT_EQ(1, menuData.setup.teams[1].club, "the setup carries Team 2's club from the scoreboard");

    // 2. Before a super inning: the summary, then the first batting order
    memset(&menuData, 0, sizeof(menuData));
    memset(&keys, 0, sizeof(keys));
    sb->period = 2;
    menuInfo.mode = MENU_ENTRY_SUPER_INNING;
    st->change_screen = 1;

    update_main_menu(st, &menuData, &menuInfo, &keys, NULL, NULL, NULL, &rng_seed);
    ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)menuData.stage, "SUPER_INNING opens period summary first");
    ASSERT_EQ(2, menuData.period_summary.period1_runs[1], "summary snapshots period 2 runs");

    keys.released[1][KEY_2] = 1; // Pad 2 can also dismiss
    update_main_menu(st, &menuData, &menuInfo, &keys, NULL, NULL, NULL, &rng_seed);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER, (int)menuData.stage, "Action 1 opens the super inning's first order");

    // 3. A contest round (period 4: five pairs; the extra rounds, periods 5 and 6: three) opens Team 1's line-up.
    const int contest_periods[3] = {4, 5, 6};
    const int expected_pairs[3] = {5, 3, 3};
    for (int c = 0; c < 3; c++) {
        memset(&menuData, 0, sizeof(menuData));
        memset(&keys, 0, sizeof(keys));
        sb->period = contest_periods[c];
        menuInfo.mode = MENU_ENTRY_HOMERUN_CONTEST;
        st->change_screen = 1;

        update_main_menu(st, &menuData, &menuInfo, &keys, NULL, NULL, NULL, &rng_seed);
        ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)menuData.stage, "HOMERUN_CONTEST opens period summary first");
        ASSERT_EQ(contest_periods[c], menuData.period_summary.period, "summary records contest period");

        keys.released[0][KEY_2] = 1;
        update_main_menu(st, &menuData, &menuInfo, &keys, NULL, NULL, NULL, &rng_seed);
        ASSERT_EQ(MENU_STAGE_CONTEST_LINE_UP, (int)menuData.stage, "Action 1 opens Team 1's contest line-up");
        ASSERT_EQ(expected_pairs[c], menuData.contest_line_up.pairs, "its pairs match the round");
        ASSERT_EQ(expected_pairs[c], menuData.setup.contest_pairs, "and the setup's");
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
