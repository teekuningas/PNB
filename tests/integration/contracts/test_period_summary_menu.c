#include "all_contracts.h"
#include "main_menu.h"
#include "menu_types.h"
#include "period_summary_menu.h"
#include "scenario_builder.h"
#include "test_helpers.h"
#include <string.h>

// CONTRACT: every between-period transition (INTER_PERIOD, SUPER_INNING, HOMERUN_CONTEST) opens
// MENU_STAGE_PERIOD_SUMMARY with a snapshot of the completed periods, holds until KEY_2, and then
// advances into batting-order or homerun-contest selection with the teams initialized from Scoreboard.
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

    // 1. INTER_PERIOD -> MENU_STAGE_PERIOD_SUMMARY -> MENU_STAGE_BATTING_ORDER_1
    memset(&menuData, 0, sizeof(menuData));
    memset(&keys, 0, sizeof(keys));
    sb->period = 1;
    menuInfo.mode = MENU_ENTRY_INTER_PERIOD;
    st->change_screen = 1;

    update_main_menu(st, &menuData, &menuInfo, &keys, NULL, NULL, NULL, &rng_seed);
    ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)menuData.stage, "INTER_PERIOD opens period summary first");
    ASSERT_EQ(MENU_ENTRY_INTER_PERIOD, (int)menuData.period_summary.entry_mode, "summary records INTER_PERIOD mode");
    ASSERT_EQ(3, menuData.period_summary.period0_runs[0], "summary snapshots team 0 period 1 runs");
    ASSERT_EQ(1, menuData.period_summary.period0_runs[1], "summary snapshots team 1 period 1 runs");
    ASSERT_EQ(0, menuData.period_summary.team_ids[0], "summary snapshots team 0 roster index");
    ASSERT_EQ(1, menuData.period_summary.team_ids[1], "summary snapshots team 1 roster index");

    // Without KEY_2, stays on summary screen
    update_main_menu(st, &menuData, &menuInfo, &keys, NULL, NULL, NULL, &rng_seed);
    ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)menuData.stage, "summary holds until KEY_2 is released");

    // Releasing KEY_2 advances to batting order 1
    keys.released[0][KEY_2] = 1;
    update_main_menu(st, &menuData, &menuInfo, &keys, NULL, NULL, NULL, &rng_seed);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)menuData.stage, "KEY_2 advances INTER_PERIOD to batting order 1");
    ASSERT_EQ(0, menuData.batting_order.team_index, "batting order 1 targets team 0");
    ASSERT_EQ(1, menuData.pending_game_setup.team2, "pending setup carries team 1 index for batting order 2");

    // 2. SUPER_INNING -> MENU_STAGE_PERIOD_SUMMARY -> MENU_STAGE_BATTING_ORDER_1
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
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)menuData.stage, "KEY_2 advances SUPER_INNING to batting order 1");

    // 3. HOMERUN_CONTEST (period 4: 10 picks; extra rounds period 5 & 6: 6 picks) -> MENU_STAGE_HOMERUN_CONTEST_1
    const int contest_periods[3] = {4, 5, 6};
    const int expected_picks[3] = {10, 6, 6};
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
        ASSERT_EQ(
            MENU_STAGE_HOMERUN_CONTEST_1, (int)menuData.stage,
            "KEY_2 advances HOMERUN_CONTEST to homerun contest setup 1"
        );
        ASSERT_EQ(expected_picks[c], menuData.homerun1.choice_count, "contest 1 pick count matches round");
        ASSERT_EQ(expected_picks[c], menuData.homerun2.choice_count, "contest 2 pick count matches round");
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
