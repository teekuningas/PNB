#include "test_frames.h"
#include "all_contracts.h"
#include "game_frame.h"
#include "main_menu.h"
#include "menu_types.h"
#include "period_summary_menu.h"
#include "return_play.h"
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
    test_record_completed_score(&ctx->state->rules->record, 0, 3, 1);
    RecordPhase* last = &ctx->state->rules->record.phases[0];
    last->complete = 0;
    sb->inning = sb->half_innings_in_period - 1;
    PeriodSummaryState during_walk;
    ASSERT(period_summary_during_break(&during_walk, st->rules), "the period result is visible during the walk");
    ASSERT(!last->complete, "the preview does not close the live phase");
    last->complete = 1;

    MenuData menuData;
    MenuInfo menuInfo = {0};
    KeyStates keys;
    KeyBindings bindings;
    key_config_set_defaults(&bindings);
    Language lang = LANG_FI;
    unsigned int rng_seed = 42u;

    // 1. Between periods: the summary, then the first batting order
    memset(&menuData, 0, sizeof(menuData));
    memset(&keys, 0, sizeof(keys));
    sb->period = 1;
    menuInfo.mode = MENU_ENTRY_INTER_PERIOD;
    st->change_screen = 1;

    update_main_menu(
        st, &menuData, &menuInfo, &keys, NULL, test_desktop_frame(), NULL, NULL, &bindings, &lang, &rng_seed
    );
    ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)menuData.stage, "INTER_PERIOD opens period summary first");
    ASSERT_EQ(MATCH_FLOW_BETWEEN_PERIODS, (int)menuData.period_summary.flow, "the summary knows what comes next");
    ASSERT_EQ(3, during_walk.phase_runs[0][0], "the preview already shows the first team's score");
    ASSERT_EQ(1, during_walk.phase_runs[0][1], "the preview already shows the other team's score");
    ASSERT_EQ(during_walk.phase_runs[0][0], menuData.period_summary.phase_runs[0][0], "the score survives the walk");
    ASSERT_EQ(during_walk.phase_runs[0][1], menuData.period_summary.phase_runs[0][1], "for both teams");
    ASSERT_EQ(0, menuData.period_summary.team_ids[0], "summary snapshots team 0 roster index");
    ASSERT_EQ(1, menuData.period_summary.team_ids[1], "summary snapshots team 1 roster index");

    // Without Action 1, the summary stays
    update_main_menu(
        st, &menuData, &menuInfo, &keys, NULL, test_desktop_frame(), NULL, NULL, &bindings, &lang, &rng_seed
    );
    ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)menuData.stage, "summary holds until KEY_2 is released");

    // Action 1 opens the first batting order
    keys.released[0][KEY_2] = 1;
    update_main_menu(
        st, &menuData, &menuInfo, &keys, NULL, test_desktop_frame(), NULL, NULL, &bindings, &lang, &rng_seed
    );
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER, (int)menuData.stage, "Action 1 opens the first batting order");
    ASSERT_EQ(0, menuData.batting_order.team, "Team 1's");
    ASSERT_EQ(1, menuData.setup.teams[1].club, "the setup carries Team 2's club from the scoreboard");

    MenuMode modes[] = {MENU_ENTRY_INTER_PERIOD, MENU_ENTRY_SUPER_INNING, MENU_ENTRY_HOMERUN_CONTEST};
    for (int i = 0; i < 3; i++) {
        memset(&menuData, 0, sizeof(menuData));
        sb->period = (i == 2) ? 4 : i + 1;
        menuInfo = (MenuInfo){.mode = modes[i], .period_break_skipped = true};
        st->change_screen = 1;
        keys.released[0][KEY_2] = 1;
        update_main_menu(
            st, &menuData, &menuInfo, &keys, NULL, test_desktop_frame(), NULL, NULL, &bindings, &lang, &rng_seed
        );
        const MenuStage lineup = (i == 2) ? MENU_STAGE_CONTEST_LINE_UP : MENU_STAGE_BATTING_ORDER;
        ASSERT_EQ(lineup, menuData.stage, "a skipped break opens the next lineup directly");
        ASSERT(!menuInfo.period_break_skipped, "only this menu entry consumes the skip");
        ASSERT(!keys.released[0][KEY_2], "the skip cannot act in the lineup");
        keys.released[0][KEY_1] = 1;
        update_main_menu(
            st, &menuData, &menuInfo, &keys, NULL, test_desktop_frame(), NULL, NULL, &bindings, &lang, &rng_seed
        );
        ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, menuData.stage, "Back can still show the settled scorecard");
        keys.released[0][KEY_2] = 1;
        update_main_menu(
            st, &menuData, &menuInfo, &keys, NULL, test_desktop_frame(), NULL, NULL, &bindings, &lang, &rng_seed
        );
        ASSERT_EQ(lineup, menuData.stage, "the settled card continues normally");
    }

    // 2. Before a super inning: during the break walk after Period 2, last_period must include Period 2.
    memset(&menuData, 0, sizeof(menuData));
    memset(&keys, 0, sizeof(keys));
    test_record_completed_score(&ctx->state->rules->record, 1, 0, 2);
    ctx->state->rules->record.phases[1].complete = 0;
    sb->period = 1;
    sb->inning = 2 * sb->half_innings_in_period - 1;
    PeriodSummaryState p2_walk;
    ASSERT(period_summary_during_break(&p2_walk, st->rules), "period 2 result is visible during the break walk");
    ASSERT_EQ(1, p2_walk.last_period, "break preview includes just-finished period 2");
    ctx->state->rules->record.phases[1].complete = 1;
    sb->period = 2;
    menuInfo.mode = MENU_ENTRY_SUPER_INNING;
    st->change_screen = 1;

    update_main_menu(
        st, &menuData, &menuInfo, &keys, NULL, test_desktop_frame(), NULL, NULL, &bindings, &lang, &rng_seed
    );
    ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)menuData.stage, "SUPER_INNING opens period summary first");
    ASSERT_EQ(2, menuData.period_summary.phase_runs[1][1], "summary snapshots period 2 runs");

    keys.released[1][KEY_2] = 1; // Pad 2 can also dismiss
    update_main_menu(
        st, &menuData, &menuInfo, &keys, NULL, test_desktop_frame(), NULL, NULL, &bindings, &lang, &rng_seed
    );
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER, (int)menuData.stage, "Action 1 opens the super inning's first order");

    // 3. A contest round (period 4: five pairs; the extra rounds, periods 5 and 6: three) opens Team 1's line-up.
    test_record_completed_score(&ctx->state->rules->record, 2, 1, 1);
    const int contest_periods[3] = {4, 5, 6};
    const int expected_pairs[3] = {5, 3, 3};
    for (int c = 0; c < 3; c++) {
        memset(&menuData, 0, sizeof(menuData));
        memset(&keys, 0, sizeof(keys));
        sb->period = contest_periods[c];
        menuInfo.mode = MENU_ENTRY_HOMERUN_CONTEST;
        st->change_screen = 1;

        update_main_menu(
            st, &menuData, &menuInfo, &keys, NULL, test_desktop_frame(), NULL, NULL, &bindings, &lang, &rng_seed
        );
        ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)menuData.stage, "HOMERUN_CONTEST opens period summary first");
        ASSERT_EQ(
            c ? contest_periods[c - 1] : 2, menuData.period_summary.last_period, "summary records the last phase"
        );

        keys.released[0][KEY_2] = 1;
        update_main_menu(
            st, &menuData, &menuInfo, &keys, NULL, test_desktop_frame(), NULL, NULL, &bindings, &lang, &rng_seed
        );
        ASSERT_EQ(MENU_STAGE_CONTEST_LINE_UP, (int)menuData.stage, "Action 1 opens Team 1's contest line-up");
        ASSERT_EQ(expected_pairs[c], menuData.contest_line_up.pairs, "its pairs match the round");
        ASSERT_EQ(expected_pairs[c], menuData.setup.contest_pairs, "and the setup's");
        test_record_completed_score(&ctx->state->rules->record, contest_periods[c], 2, 2);
    }

    // 4. Two AIs do not stall at the between-periods summary: the flow advances directly into the next period.
    memset(&menuData, 0, sizeof(menuData));
    memset(&keys, 0, sizeof(keys));
    sb->teams[0].control = CONTROL_AI;
    sb->teams[1].control = CONTROL_AI;
    sb->period = 1;
    menuInfo = (MenuInfo){.mode = MENU_ENTRY_INTER_PERIOD};
    st->change_screen = 1;
    st->screen = SCREEN_MAIN_MENU;
    update_main_menu(
        st, &menuData, &menuInfo, &keys, NULL, test_desktop_frame(), NULL, NULL, &bindings, &lang, &rng_seed
    );
    ASSERT_EQ(SCREEN_GAME, (int)st->screen, "AI vs AI resumes directly into the next period without pausing");

    cleanup_scenario(ctx);

    ctx = create_scenario();
    st = ctx->state;
    sb = &st->rules->scoreboard;
    sb->inning = sb->half_innings_in_period - 1;
    st->rules->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
    return_play_begin_if_needed(st->match, st->field_positions, st->rules);
    ASSERT_EQ(RETURN_BREAK_EXIT, st->match->return_play.kind, "the live period break has begun");
    st->key_states->pressed[CONTROL_PLAYER_1][KEY_2] = 1; // a whole tap, made in the walk
    st->key_states->released[CONTROL_PLAYER_1][KEY_2] = 1;
    menuInfo = (MenuInfo){0};
    update_game_frame(st, &menuInfo);
    ASSERT_EQ(MENU_ENTRY_INTER_PERIOD, menuInfo.mode, "the engine still settles the skipped period");
    ASSERT(menuInfo.period_break_skipped, "the accepted live skip survives return state retirement");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}
