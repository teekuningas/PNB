#include "all_contracts.h"
#include "app.h"
#include "batting_order_menu.h"
#include "cup.h"
#include "cup_menu.h"
#include "front_menu.h"
#include "game_over_menu.h"
#include "game_screen.h"
#include "help_menu.h"
#include "homerun_contest_menu.h"
#include "hutunkeitto_menu.h"
#include "i18n.h"
#include "input_profile.h"
#include "main_menu.h"
#include "menu_helpers.h"
#include "menu_types.h"
#include "rules_state.h"
#include "scenario_builder.h"
#include "team_selection_menu.h"
#include "test_helpers.h"
#include <stdlib.h>
#include <string.h>

static KeyStates release_key(int pad, int key)
{
    KeyStates ks;
    memset(&ks, 0, sizeof(ks));
    ks.released[pad][key] = 1;
    return ks;
}

int test_front_menu_navigation_and_language_toggle(void)
{
    Language original = i18n_get_language();
    i18n_set_language(LANG_FI);

    FrontMenuState st;
    init_front_menu_state(&st);
    ASSERT_EQ(0, st.pointer, "front menu starts on Play");

    KeyStates ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_TEAM_SELECTION, (int)update_front_menu(&st, &ks, NULL), "Play opens team selection");

    // Wrap UP from 0 -> 4 (Quit)
    ks = release_key(0, KEY_UP);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_front_menu(&st, &ks, NULL), "UP keeps stage on front menu");
    ASSERT_EQ(4, st.pointer, "UP wraps to Quit");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_QUIT, (int)update_front_menu(&st, &ks, NULL), "selecting Quit returns MENU_STAGE_QUIT");

    // Step UP to Language (index 3) and toggle with KEY_RIGHT and KEY_2
    ks = release_key(0, KEY_UP);
    update_front_menu(&st, &ks, NULL);
    ASSERT_EQ(3, st.pointer, "pointer moves to Language");
    ks = release_key(0, KEY_RIGHT);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_front_menu(&st, &ks, NULL), "Language toggle stays on front menu");
    ASSERT_EQ(LANG_EN, (int)i18n_get_language(), "KEY_RIGHT toggles FI -> EN");
    ks = release_key(0, KEY_2);
    update_front_menu(&st, &ks, NULL);
    ASSERT_EQ(LANG_FI, (int)i18n_get_language(), "KEY_2 toggles EN -> FI");

    // Step UP to Help (2) and Cup (1)
    ks = release_key(0, KEY_UP);
    update_front_menu(&st, &ks, NULL);
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_HELP, (int)update_front_menu(&st, &ks, NULL), "Help opens help screen");

    ks = release_key(0, KEY_UP);
    update_front_menu(&st, &ks, NULL);
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_CUP, (int)update_front_menu(&st, &ks, NULL), "Cup opens cup menu");

    i18n_set_language(original);
    return TEST_PASSED;
}

int test_team_selection_menu_flow_and_pad_conflict_guard(void)
{
    TeamSelectionState st;
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    init_team_selection_state(&st, 4);

    // Back from TEAM_1 returns to front menu
    KeyStates ks = release_key(0, KEY_1);
    ASSERT_EQ(
        MENU_STAGE_FRONT, (int)update_team_selection_menu(&st, &ks, NULL, &setup), "KEY_1 on TEAM_1 returns to front"
    );

    // Pick Team 1 = index 1, Control 1 = CONTROL_PLAYER_1 (0)
    ks = release_key(0, KEY_DOWN);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(TEAM_SELECTION_STAGE_CONTROL_1, (int)st.state, "advances to CONTROL_1");
    ASSERT_EQ(1, st.team1, "records team1 selection");

    ks = release_key(0, KEY_2); // keeps CONTROL_PLAYER_1 (0)
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(TEAM_SELECTION_STAGE_TEAM_2, (int)st.state, "advances to TEAM_2");
    ASSERT_EQ(CONTROL_PLAYER_1, st.team1_controller, "records CONTROL_PLAYER_1");

    // Pick Team 2 = index 2 -> enters CONTROL_2 defaulting to CONTROL_AI (2)
    ks = release_key(0, KEY_DOWN);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(TEAM_SELECTION_STAGE_CONTROL_2, (int)st.state, "advances to CONTROL_2");
    ASSERT_EQ(CONTROL_AI, st.pointer, "CONTROL_2 starts on AI");

    // Stepping DOWN from CONTROL_AI (2) must skip conflicting CONTROL_PLAYER_1 (0) and land on CONTROL_PLAYER_2 (1)
    ks = release_key(0, KEY_DOWN);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(CONTROL_PLAYER_2, st.pointer, "human pad conflict guard skips CONTROL_PLAYER_1");

    // Step back UP to CONTROL_AI (2), confirm -> INNINGS (pointer 1 = 4 half-innings), then confirm
    ks = release_key(0, KEY_UP);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(CONTROL_AI, st.pointer, "UP skips back to CONTROL_AI");

    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(TEAM_SELECTION_STAGE_INNINGS, (int)st.state, "advances to INNINGS");

    ks = release_key(0, KEY_DOWN); // pointer 2 -> 8 half-innings (4 full innings)
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ks = release_key(0, KEY_2);
    MenuStage next = update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)next, "confirming innings advances to BATTING_ORDER_1");
    ASSERT_EQ(1, setup.team1, "GameSetup records team1");
    ASSERT_EQ(2, setup.team2, "GameSetup records team2");
    ASSERT_EQ(CONTROL_PLAYER_1, (int)setup.team1_control, "GameSetup records team1_control");
    ASSERT_EQ(CONTROL_AI, (int)setup.team2_control, "GameSetup records team2_control");
    ASSERT_EQ(8, setup.half_innings_in_period, "GameSetup records chosen half_innings_in_period");

    // Verify AI-vs-AI (CONTROL_AI on both teams) is allowed without conflict skipping
    init_team_selection_state(&st, 4);
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup); // TEAM_1 -> CONTROL_1
    ks = release_key(0, KEY_UP); // pointer 0 -> 2 (CONTROL_AI)
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup); // CONTROL_1 (AI) -> TEAM_2
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup); // TEAM_2 -> CONTROL_2
    ASSERT_EQ(CONTROL_AI, st.pointer, "AI-vs-AI allows CONTROL_AI on both teams");

    return TEST_PASSED;
}

int test_batting_order_menu_swap_and_routing(void)
{
    ScenarioContext* ctx = create_scenario();
    BattingOrderState bo;
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));

    // Human swap of slot 0 and slot 1, then Continue -> BATTING_ORDER_2
    init_batting_order_state(&bo, 0, CONTROL_PLAYER_1, ctx->state, NULL);
    KeyStates ks = release_key(0, KEY_DOWN); // pointer = 1 (slot 0)
    update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
    ks = release_key(0, KEY_2); // mark slot 0
    update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
    ASSERT_EQ(1, bo.mark, "first KEY_2 marks player slot");

    // KEY_1 while marked cancels the mark without leaving the screen
    ks = release_key(0, KEY_1);
    ASSERT_EQ(
        MENU_STAGE_BATTING_ORDER_1,
        (int)update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup),
        "KEY_1 while marked stays on batting order"
    );
    ASSERT_EQ(0, bo.mark, "KEY_1 while marked clears pending mark");

    // Re-mark slot 0 and complete swap with slot 1
    ks = release_key(0, KEY_2);
    update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
    ASSERT_EQ(1, bo.mark, "re-marking slot 0 works after cancel");
    ks = release_key(0, KEY_DOWN); // pointer = 2 (slot 1)
    update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
    ks = release_key(0, KEY_2); // swap slots 0 and 1
    update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
    ASSERT_EQ(0, bo.mark, "second KEY_2 completes swap and clears mark");
    ASSERT_EQ(1, bo.batting_order[0], "slot 0 now holds player 1");
    ASSERT_EQ(0, bo.batting_order[1], "slot 1 now holds player 0");

    // Back from unmarked pre-match batting order routes cleanly:
    //   - Single match -> TEAM_SELECTION
    //   - Cup match -> CUP
    //   - Team 2 with human Team 1 -> BATTING_ORDER_1
    //   - Team 2 with AI Team 1 in Cup -> CUP (skips AI auto-advance loop)
    //   - Inter-period on Team 1 -> stays on BATTING_ORDER_1 (cannot back out of an active match)
    ks = release_key(0, KEY_1);
    ASSERT_EQ(
        MENU_STAGE_TEAM_SELECTION,
        (int)update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup),
        "KEY_1 in pre-match single batting order returns to team selection"
    );
    ASSERT_EQ(
        MENU_STAGE_CUP,
        (int)update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 1, &setup),
        "KEY_1 in pre-match cup batting order returns to cup menu"
    );
    ASSERT_EQ(
        MENU_STAGE_BATTING_ORDER_1,
        (int)update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_INTER_PERIOD, 1, &setup),
        "KEY_1 in inter-period team 1 batting order does not exit active match"
    );
    setup.team1_control = CONTROL_PLAYER_1;
    ASSERT_EQ(
        MENU_STAGE_BATTING_ORDER_1,
        (int)update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_2, MENU_ENTRY_NORMAL, 0, &setup),
        "KEY_1 on team 2 with human team 1 returns to team 1 batting order"
    );
    setup.team1_control = CONTROL_AI;
    ASSERT_EQ(
        MENU_STAGE_CUP,
        (int)update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_2, MENU_ENTRY_NORMAL, 1, &setup),
        "KEY_1 on team 2 with AI team 1 in Cup returns directly to cup menu"
    );
    ASSERT_EQ(
        MENU_STAGE_TEAM_SELECTION,
        (int)update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_2, MENU_ENTRY_NORMAL, 0, &setup),
        "KEY_1 on team 2 with AI team 1 in single match returns directly to team selection"
    );

    // Move back to Continue (pointer 0) and confirm
    ks = release_key(0, KEY_UP);
    update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
    ks = release_key(0, KEY_UP);
    update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
    ks = release_key(0, KEY_2);
    MenuStage next =
        update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_2, (int)next, "Continue on team 1 advances to BATTING_ORDER_2");
    ASSERT_EQ(1, setup.team1_batting_order[0], "swapped batting order is copied to GameSetup");

    // AI auto-advances without keys: NORMAL/SUPER_INNING -> HUTUNKEITTO, INTER_PERIOD -> GO_TO_GAME
    KeyStates empty;
    memset(&empty, 0, sizeof(empty));
    init_batting_order_state(&bo, 1, CONTROL_AI, ctx->state, NULL);
    ASSERT_EQ(
        MENU_STAGE_HUTUNKEITTO,
        (int)update_batting_order_menu(&bo, &empty, NULL, MENU_STAGE_BATTING_ORDER_2, MENU_ENTRY_NORMAL, 0, &setup),
        "AI team 2 in NORMAL advances to hutunkeitto"
    );
    ASSERT_EQ(
        MENU_STAGE_HUTUNKEITTO,
        (int)update_batting_order_menu(
            &bo, &empty, NULL, MENU_STAGE_BATTING_ORDER_2, MENU_ENTRY_SUPER_INNING, 0, &setup
        ),
        "AI team 2 in SUPER_INNING advances to hutunkeitto"
    );
    ASSERT_EQ(
        MENU_STAGE_GO_TO_GAME,
        (int)update_batting_order_menu(
            &bo, &empty, NULL, MENU_STAGE_BATTING_ORDER_2, MENU_ENTRY_INTER_PERIOD, 0, &setup
        ),
        "AI team 2 in INTER_PERIOD skips hutunkeitto and launches game"
    );

    // End-to-end update_main_menu round-trip: Cup (user as team 2) -> auto-advance to BATTING_ORDER_2 -> KEY_1 -> CUP
    {
        MenuData md;
        MenuInfo mi = {.mode = MENU_ENTRY_NORMAL};
        unsigned int rng = 99u;
        memset(&md, 0, sizeof(md));
        ctx->state->change_screen = 0;
        TeamID t_ids[4] = {0, 1, 2, 3};
        ctx->state->cup = cup_create(4, 1, 1, 2, t_ids); // user is team 1 (team_b in match 1: 0 vs 1)
        ASSERT_NOT_NULL(ctx->state->cup, "cup created for batting-order back test");
        init_cup_menu(&md.cup_menu, ctx->state);
        open_cup_ongoing_menu(&md.cup_menu, ctx->state->cup);
        md.stage = MENU_STAGE_CUP;

        ks = release_key(0, KEY_2); // Next day -> enters BATTING_ORDER_1 (AI team 0)
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)md.stage, "Cup Next day opens BATTING_ORDER_1");
        ks = empty; // AI team 0 auto-advances to BATTING_ORDER_2 (human team 1)
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_BATTING_ORDER_2, (int)md.stage, "AI team 1 auto-advances to BATTING_ORDER_2");
        ASSERT_EQ(1, md.batting_order.can_go_back, "pre-match cup BATTING_ORDER_2 advertises back");

        ks = release_key(0, KEY_1); // Back -> returns cleanly to Cup ongoing menu
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_CUP, (int)md.stage, "KEY_1 from Cup BATTING_ORDER_2 returns to Cup menu");
        ASSERT_EQ(CUP_MENU_SCREEN_ONGOING, (int)md.cup_menu.screen, "Cup menu resumes on ongoing screen");

        cup_destroy(ctx->state->cup);
        ctx->state->cup = NULL;
    }

    // End-to-end 2P single match: BATTING_ORDER_1 swap -> BATTING_ORDER_2 -> Pad 1 KEY_1 preserves swap -> Pad 0 KEY_1
    // returns to TEAM_SELECTION_STAGE_INNINGS
    {
        MenuData md;
        MenuInfo mi = {.mode = MENU_ENTRY_NORMAL};
        unsigned int rng = 101u;
        memset(&md, 0, sizeof(md));
        ctx->state->change_screen = 0;
        ctx->state->rules->scoreboard.is_cup_game = 0;
        init_team_selection_state(&md.team_selection, 4);
        md.team_selection.state = TEAM_SELECTION_STAGE_INNINGS;
        md.team_selection.pointer = 1;
        md.team_selection.rem = 3;
        md.team_selection.team1 = 0;
        md.team_selection.team2 = 1;
        md.team_selection.team1_controller = CONTROL_PLAYER_1;
        md.team_selection.team2_controller = CONTROL_PLAYER_2;
        md.stage = MENU_STAGE_TEAM_SELECTION;

        ks = release_key(0, KEY_2); // Confirm innings -> BATTING_ORDER_1
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)md.stage, "innings confirm enters BATTING_ORDER_1");
        ASSERT_EQ(1, md.batting_order.can_go_back, "pre-match BATTING_ORDER_1 advertises back");

        // Swap slot 0 and slot 1, then Continue to BATTING_ORDER_2
        ks = release_key(0, KEY_DOWN);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ks = release_key(0, KEY_2);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ks = release_key(0, KEY_DOWN);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ks = release_key(0, KEY_2);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ks = release_key(0, KEY_UP);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ks = release_key(0, KEY_UP);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ks = release_key(0, KEY_2);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_BATTING_ORDER_2, (int)md.stage, "Team 1 Continue enters BATTING_ORDER_2");

        // Pad 1 presses KEY_1 -> returns to Team 1 with swap preserved
        ks = release_key(1, KEY_1);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)md.stage, "Pad 1 KEY_1 returns to Team 1 batting order");
        ASSERT_EQ(1, md.batting_order.batting_order[0], "Team 1 swapped slot 0 preserved on back");
        ASSERT_EQ(0, md.batting_order.batting_order[1], "Team 1 swapped slot 1 preserved on back");

        // Pad 0 presses KEY_1 -> returns to TEAM_SELECTION_STAGE_INNINGS
        ks = release_key(0, KEY_1);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_TEAM_SELECTION, (int)md.stage, "Pad 0 KEY_1 returns to team selection");
        ASSERT_EQ(
            TEAM_SELECTION_STAGE_INNINGS, (int)md.team_selection.state,
            "returning to team selection restores innings choice stage"
        );
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_homerun_contest_game_over_and_help_menus(void)
{
    ScenarioContext* ctx = create_scenario();
    // Give team 0/1 realistic varied stats so AI power/speed selection has distinct priorities
    for (int t = 0; t < 2; t++) {
        for (int p = 0; p < PLAYERS_IN_TEAM + JOKER_COUNT; p++) {
            ctx->state->team_data[t].players[p].power = 1 + (p % 5);
            ctx->state->team_data[t].players[p].speed = 1 + ((p + 2) % 5);
        }
    }

    // 1. Homerun contest AI auto-selection picks 5 disjoint batter/runner pairs and advances cleanly
    HomerunContestState hr1, hr2;
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    KeyStates empty;
    memset(&empty, 0, sizeof(empty));
    init_homerun_contest_state(&hr1, 0, CONTROL_AI, 10);
    init_homerun_contest_state(&hr2, 1, CONTROL_AI, 10);

    ASSERT_EQ(
        MENU_STAGE_HOMERUN_CONTEST_2,
        (int)update_homerun_contest_menu(
            &hr1, &empty, NULL, MENU_STAGE_HOMERUN_CONTEST_1, &setup, ctx->state->team_data
        ),
        "AI team 1 contest setup advances to team 2"
    );
    ASSERT_EQ(
        MENU_STAGE_GO_TO_GAME,
        (int)update_homerun_contest_menu(
            &hr2, &empty, NULL, MENU_STAGE_HOMERUN_CONTEST_2, &setup, ctx->state->team_data
        ),
        "AI team 2 contest setup launches game"
    );
    ASSERT_EQ(5, setup.homerun_choice_count, "10-pick round sets pair count to 5");
    for (int i = 0; i < 5; i++) {
        ASSERT(setup.homerun_choices1[0][i] >= 0 && setup.homerun_choices1[1][i] >= 0, "all pair slots populated");
        for (int j = 0; j < 5; j++) {
            ASSERT_NE(
                setup.homerun_choices1[0][i], setup.homerun_choices1[1][j],
                "batter and runner pools in homerun contest must be disjoint"
            );
        }
    }

    // 2. Game-over screen dismissal: normal -> FRONT, cup -> CUP, works from either pad
    GameConclusion conclusion;
    memset(&conclusion, 0, sizeof(conclusion));
    conclusion.is_cup_game = 0;
    KeyStates ks = release_key(1, KEY_2);
    ASSERT_EQ(
        MENU_STAGE_FRONT, (int)update_game_over_menu(&conclusion, &ks, NULL), "normal game-over returns to front menu"
    );
    conclusion.is_cup_game = 1;
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_CUP, (int)update_game_over_menu(&conclusion, &ks, NULL), "cup game-over returns to cup menu");

    // 3. Help menu pagination and back exit
    HelpMenuState help;
    init_help_menu(&help);
    ASSERT_EQ(0, help.page, "help starts on page 0");
    ks = release_key(0, KEY_LEFT);
    ASSERT_EQ(MENU_STAGE_HELP, (int)update_help_menu(&help, &ks, NULL), "KEY_LEFT on page 0 stays on help");
    ASSERT_EQ(0, help.page, "page never underflows below 0");

    for (int p = 1; p < HELP_PAGE_COUNT; p++) {
        ks = release_key(0, KEY_RIGHT);
        ASSERT_EQ(MENU_STAGE_HELP, (int)update_help_menu(&help, &ks, NULL), "KEY_RIGHT advances within help pages");
        ASSERT_EQ(p, help.page, "page increments by 1");
    }
    ks = release_key(0, KEY_RIGHT);
    ASSERT_EQ(
        MENU_STAGE_FRONT, (int)update_help_menu(&help, &ks, NULL), "advancing past final help page returns to front"
    );

    init_help_menu(&help);
    ks = release_key(0, KEY_1);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_help_menu(&help, &ks, NULL), "KEY_1 exits help immediately to front");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_pause_overlay_navigation_and_safe_escape(void)
{
    // 1. Direct pause state-machine proof
    int pointer = 0;
    KeyStates ks = release_key(0, KEY_DOWN);
    ASSERT_EQ(PAUSE_ACTION_NONE, (int)update_pause_menu(&pointer, &ks, NULL), "DOWN stays on pause overlay");
    ASSERT_EQ(1, pointer, "DOWN moves cursor from Resume (0) to Main menu (1)");

    // Pressing Esc (KEY_HOME) must ALWAYS resume safely, never exit even when Main menu is highlighted!
    ks = release_key(0, KEY_HOME);
    ASSERT_EQ(PAUSE_ACTION_RESUME, (int)update_pause_menu(&pointer, &ks, NULL), "Esc always resumes safely");

    // Pressing Back (KEY_1) also resumes safely from either pad.
    ks = release_key(1, KEY_1);
    ASSERT_EQ(PAUSE_ACTION_RESUME, (int)update_pause_menu(&pointer, &ks, NULL), "KEY_1 resumes safely");

    // Pad 1 UP wraps cursor back to Resume (0); KEY_2 confirms Resume.
    ks = release_key(1, KEY_UP);
    ASSERT_EQ(PAUSE_ACTION_NONE, (int)update_pause_menu(&pointer, &ks, NULL), "UP stays on pause overlay");
    ASSERT_EQ(0, pointer, "UP moves cursor back to Resume (0)");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(PAUSE_ACTION_RESUME, (int)update_pause_menu(&pointer, &ks, NULL), "KEY_2 on Resume returns RESUME");

    // Moving to Main menu (1) and pressing KEY_2 exits to main menu.
    ks = release_key(0, KEY_DOWN);
    update_pause_menu(&pointer, &ks, NULL);
    ks = release_key(0, KEY_2);
    ASSERT_EQ(
        PAUSE_ACTION_MAIN_MENU, (int)update_pause_menu(&pointer, &ks, NULL), "KEY_2 on Main menu returns MAIN_MENU"
    );

    // 2. End-to-end game-screen pause flow: Esc pauses -> Esc resumes (never quits) -> Main menu exits cleanly
    ScenarioContext* ctx = create_scenario();
    HudState hud = {.info_event = EVENT_NONE, .info_event_timer = -1, .pause_pointer = 1};
    CameraView camera = {.home_run = {.hold_ticks = -1}};
    PlayerView players;
    player_view_init(&players, ctx->state->match);
    MenuInfo menu_info = {.mode = MENU_ENTRY_INTER_PERIOD};

    ctx->state->screen = SCREEN_GAME;
    ctx->state->change_screen = 0;
    ctx->state->updated = 1;
    ctx->state->paused = 0;

    // First Esc pauses and resets pause_pointer to 0 (Resume).
    *ctx->state->key_states = release_key(0, KEY_HOME);
    update_game_screen(ctx->state, &hud, &camera, &players, &menu_info, NULL);
    ASSERT_EQ(1, ctx->state->paused, "first Esc pauses the match");
    ASSERT_EQ(0, hud.pause_pointer, "opening pause always focuses Resume");
    ASSERT_EQ(SCREEN_GAME, (int)ctx->state->screen, "pausing keeps screen on SCREEN_GAME");

    // Second Esc resumes instead of accidentally exiting the match.
    *ctx->state->key_states = release_key(0, KEY_HOME);
    update_game_screen(ctx->state, &hud, &camera, &players, &menu_info, NULL);
    ASSERT_EQ(0, ctx->state->paused, "second Esc resumes the match");
    ASSERT_EQ(SCREEN_GAME, (int)ctx->state->screen, "second Esc never exits to main menu");

    // Pause again, move to Main menu, confirm -> returns to main menu cleanly with paused cleared.
    *ctx->state->key_states = release_key(0, KEY_HOME);
    update_game_screen(ctx->state, &hud, &camera, &players, &menu_info, NULL);
    *ctx->state->key_states = release_key(0, KEY_DOWN);
    update_game_screen(ctx->state, &hud, &camera, &players, &menu_info, NULL);
    ASSERT_EQ(1, hud.pause_pointer, "DOWN selects Main menu in pause overlay");
    *ctx->state->key_states = release_key(0, KEY_2);
    update_game_screen(ctx->state, &hud, &camera, &players, &menu_info, NULL);
    ASSERT_EQ(0, ctx->state->paused, "exiting pause clears paused flag");
    ASSERT_EQ(SCREEN_MAIN_MENU, (int)ctx->state->screen, "selecting Main menu transitions to SCREEN_MAIN_MENU");
    ASSERT_EQ(MENU_ENTRY_NORMAL, (int)menu_info.mode, "returning to main menu sets MENU_ENTRY_NORMAL");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_game_over_headline_normal_and_mirror(void)
{
    TeamData teams[2] = {
        {.id = "t1", .name = "Vankkurit", .num_players = 0, .players = NULL},
        {.id = "t2", .name = "Huti", .num_players = 0, .players = NULL},
    };
    GameConclusion conclusion;
    memset(&conclusion, 0, sizeof(conclusion));
    char buf[128];

    // Normal match: leads with winning team's name, no team number.
    conclusion.team_ids[0] = 0;
    conclusion.team_ids[1] = 1;
    conclusion.winner = 1;
    game_over_format_headline(&conclusion, teams, 2, LANG_FI, buf, sizeof(buf));
    ASSERT_STR_EQ("Huti voitti!", buf, "FI normal match leads with team name only");
    game_over_format_headline(&conclusion, teams, 2, LANG_EN, buf, sizeof(buf));
    ASSERT_STR_EQ("Huti wins!", buf, "EN normal match leads with team name only");

    // Mirror match: appends team number to disambiguate.
    conclusion.team_ids[0] = 1;
    conclusion.team_ids[1] = 1;
    conclusion.winner = 1;
    game_over_format_headline(&conclusion, teams, 2, LANG_FI, buf, sizeof(buf));
    ASSERT_STR_EQ("Huti (Joukkue 2) voitti!", buf, "FI mirror match includes team number");
    game_over_format_headline(&conclusion, teams, 2, LANG_EN, buf, sizeof(buf));
    ASSERT_STR_EQ("Huti (Team 2) wins!", buf, "EN mirror match includes team number");

    // Out-of-range fallback.
    conclusion.team_ids[0] = -1;
    conclusion.team_ids[1] = -1;
    conclusion.winner = 0;
    game_over_format_headline(&conclusion, teams, 2, LANG_FI, buf, sizeof(buf));
    ASSERT_STR_EQ("Joukkue 1 voitti!", buf, "FI out-of-range falls back to team number");
    game_over_format_headline(&conclusion, teams, 2, LANG_EN, buf, sizeof(buf));
    ASSERT_STR_EQ("Team 1 wins!", buf, "EN out-of-range falls back to team number");

    return TEST_PASSED;
}

int test_team_selection_simultaneous_keys_never_corrupt_control_mode(void)
{
    TeamSelectionState st;
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    init_team_selection_state(&st, 8);

    // Move to team1 = 5, enter CONTROL_1
    st.team1 = 5;
    st.state = TEAM_SELECTION_STAGE_CONTROL_1;
    st.pointer = CONTROL_PLAYER_1;
    st.rem = 3;

    // Simultaneous KEY_1 (back) + KEY_2 (confirm) must be exclusive, never copying team1 (5) into team1_controller
    KeyStates both;
    memset(&both, 0, sizeof(both));
    both.released[0][KEY_1] = 1;
    both.released[0][KEY_2] = 1;
    update_team_selection_menu(&st, &both, NULL, &setup);

    ASSERT_EQ(TEAM_SELECTION_STAGE_TEAM_1, (int)st.state, "KEY_1 takes exclusive precedence over KEY_2");
    ASSERT(st.team1_controller >= 0 && st.team1_controller <= 2, "team1_controller stays in valid TeamControlMode");

    // Same check on CONTROL_2
    st.team2 = 7;
    st.state = TEAM_SELECTION_STAGE_CONTROL_2;
    st.pointer = CONTROL_AI;
    st.rem = 3;
    update_team_selection_menu(&st, &both, NULL, &setup);

    ASSERT_EQ(TEAM_SELECTION_STAGE_TEAM_2, (int)st.state, "KEY_1 takes exclusive precedence on CONTROL_2");
    ASSERT(st.team2_controller >= 0 && st.team2_controller <= 2, "team2_controller stays in valid TeamControlMode");

    return TEST_PASSED;
}

int test_cup_menu_state_machines_and_safety(void)
{
    ScenarioContext* ctx = create_scenario();
    CupMenuState cm;
    CupMenuOutput out;
    memset(&out, 0, sizeof(out));
    unsigned int seed = 0x123456u;

    // 1. CUP_MENU_SCREEN_ONGOING with cup == NULL falls back safely to INITIAL
    ctx->state->cup = NULL;
    init_cup_menu(&cm, ctx->state);
    cm.screen = CUP_MENU_SCREEN_ONGOING;
    cm.ongoing.rem = 5;
    KeyStates empty;
    memset(&empty, 0, sizeof(empty));
    update_cup_menu(&cm, ctx->state, &empty, NULL, &out, &seed);
    ASSERT_EQ(CUP_MENU_SCREEN_INITIAL, (int)cm.screen, "ongoing cup with NULL cup falls back to INITIAL");

    // 2. AI final simulation updates ongoing.rem from 5 to 3 and resets pointer to 0
    int teams4[] = {0, 1, 2, 3};
    Cup* cup = cup_create(4, 1, 0, 4, teams4);
    ASSERT_NOT_NULL(cup, "4-team cup created");
    // Eliminate user (team 0) in SF1 (team 1 advances), team 2 wins SF2; advance to day 1 (Final: 1 vs 2)
    cup_update_match_result(cup, 1, 1);
    cup_update_match_result(cup, 2, 2);
    cup_advance_to_next_match_day(cup);
    ASSERT_EQ(1, cup->current_day, "final is on day 1");
    ctx->state->cup = cup;
    init_cup_menu(&cm, ctx->state);
    cm.screen = CUP_MENU_SCREEN_ONGOING;
    cm.ongoing.pointer = 0; // Next day
    cm.ongoing.rem = 5;

    KeyStates confirm = release_key(0, KEY_2);
    update_cup_menu(&cm, ctx->state, &confirm, NULL, &out, &seed);
    ASSERT_NE(CUP_MATCH_NO_WINNER, cup->matches[0].winner_id, "AI final was simulated");
    ASSERT_EQ(3, cm.ongoing.rem, "finished AI final updates ongoing.rem from 5 to 3");
    ASSERT_EQ(0, cm.ongoing.pointer, "finished AI final resets ongoing.pointer to 0");

    // 3. KEY_1 on CUP_MENU_SCREEN_ONGOING returns cleanly to CUP_MENU_SCREEN_INITIAL
    KeyStates back = release_key(0, KEY_1);
    update_cup_menu(&cm, ctx->state, &back, NULL, &out, &seed);
    ASSERT_EQ(CUP_MENU_SCREEN_INITIAL, (int)cm.screen, "KEY_1 on ongoing cup returns to cup initial screen");
    ASSERT_EQ(3, cm.initial.rem, "cup initial screen shows Resume/New/Load when cup exists");

    // 4. Failed load (empty slot) must NOT jump to ONGOING even when an existing cup is active
    cm.screen = CUP_MENU_SCREEN_LOAD_CUP;
    cm.load_save.rem = 5;
    cm.load_save.pointer = 4; // empty slot in test HOME
    const char* prev_home = getenv("HOME");
    setenv("HOME", "/tmp/pnb_empty_save_home_test", 1);
    update_cup_menu(&cm, ctx->state, &confirm, NULL, &out, &seed);
    if (prev_home) setenv("HOME", prev_home, 1);
    ASSERT_EQ(CUP_MENU_SCREEN_LOAD_CUP, (int)cm.screen, "failed load_cup stays on LOAD_CUP screen");
    ASSERT(ctx->state->cup == cup, "failed load_cup preserves existing active cup");

    // 5. New Cup creates before destroying old cup AND advances rng_seed on shuffle
    int orig_num_teams = ctx->state->num_teams;
    ctx->state->num_teams = 3; // invalid non-power-of-two -> cup_create fails
    cm.screen = CUP_MENU_SCREEN_NEW_CUP;
    cm.new_cup.new_cup_stage = NEW_CUP_STAGE_INNINGS;
    cm.new_cup.wins_to_advance = 1;
    cm.new_cup.team_selection = 0;
    cm.new_cup.pointer = 0;
    cm.new_cup.rem = 3;
    update_cup_menu(&cm, ctx->state, &confirm, NULL, &out, &seed);
    ASSERT(ctx->state->cup == cup, "failed cup_create in New Cup must not destroy existing cup");

    // Now with valid power-of-two team count, creating two cups advances rng_seed each time
    ctx->state->num_teams = 4;
    unsigned int seed_before = seed;
    update_cup_menu(&cm, ctx->state, &confirm, NULL, &out, &seed);
    ASSERT(ctx->state->cup != NULL && ctx->state->cup != cup, "valid New Cup replaces old cup");
    ASSERT_NE((int)seed_before, (int)seed, "New Cup advances rng_seed for fresh bracket shuffle");
    ASSERT_EQ(CUP_MENU_SCREEN_ONGOING, (int)cm.screen, "successful New Cup enters ongoing screen");

    cup_destroy(ctx->state->cup);
    ctx->state->cup = NULL;
    ctx->state->num_teams = orig_num_teams;
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_homerun_contest_ai_scans_low_stats_and_batting_order_persists_across_periods(void)
{
    ScenarioContext* ctx = create_scenario();

    // 1. Extra-round homerun contest (3 pairs) on a roster whose players all have low stats (power=1, speed=0)
    for (int p = 0; p < PLAYERS_IN_TEAM + JOKER_COUNT; p++) {
        ctx->state->team_data[0].players[p].power = 1;
        ctx->state->team_data[0].players[p].speed = 0;
    }
    HomerunContestState hr;
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    KeyStates empty;
    memset(&empty, 0, sizeof(empty));
    init_homerun_contest_state(&hr, 0, CONTROL_AI, 6); // 3 pairs (extra contest round)
    ASSERT_EQ(
        MENU_STAGE_HOMERUN_CONTEST_2,
        (int)
            update_homerun_contest_menu(&hr, &empty, NULL, MENU_STAGE_HOMERUN_CONTEST_1, &setup, ctx->state->team_data),
        "AI advances cleanly on low-stat extra contest round"
    );
    ASSERT_EQ(3, setup.homerun_choice_count, "pair count is 3");
    for (int i = 0; i < 3; i++) {
        ASSERT(setup.homerun_choices1[0][i] >= 0, "all 3 AI batters populated even with power=1");
        ASSERT(setup.homerun_choices1[1][i] >= 0, "all 3 AI runners populated even with speed=0");
        for (int j = 0; j < 3; j++) {
            ASSERT_NE(
                setup.homerun_choices1[0][i], setup.homerun_choices1[1][j],
                "low-stat AI batter and runner pools stay disjoint"
            );
        }
    }

    // 2. Inter-period & super-inning return preserves Period 1 custom batting order for both teams
    MenuData menu_data;
    MenuInfo menu_info;
    memset(&menu_data, 0, sizeof(menu_data));
    menu_info.mode = MENU_ENTRY_INTER_PERIOD;
    ctx->state->change_screen = 1;
    ctx->state->rules->scoreboard.period = 1;
    ctx->state->rules->scoreboard.teams[0].value = 1;
    ctx->state->rules->scoreboard.teams[1].value = 2;
    ctx->state->rules->scoreboard.teams[0].control = CONTROL_PLAYER_1;
    ctx->state->rules->scoreboard.teams[1].control = CONTROL_PLAYER_2;

    const int custom_t1[12] = {3, 1, 2, 0, 4, 5, 6, 7, 8, 9, 10, 11};
    const int custom_t2[12] = {8, 7, 6, 5, 4, 3, 2, 1, 0, 11, 10, 9};
    memcpy(ctx->state->rules->scoreboard.teams[0].batter_order, custom_t1, sizeof(custom_t1));
    memcpy(ctx->state->rules->scoreboard.teams[1].batter_order, custom_t2, sizeof(custom_t2));

    unsigned int rng = 42u;
    KeyStates ks = release_key(0, KEY_2);
    // Tick 1: enters PERIOD_SUMMARY and swallows the stale release edge so it renders at least once
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, &rng);
    ASSERT_EQ(
        MENU_STAGE_PERIOD_SUMMARY, (int)menu_data.stage,
        "stale KEY_2 release on transition tick must not dismiss period summary unseen"
    );
    ASSERT_EQ(0, ks.released[0][KEY_2], "transition tick clears released keys");

    // Tick 2: deliberate KEY_2 release dismisses PERIOD_SUMMARY -> BATTING_ORDER_1
    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)menu_data.stage, "period summary advances to BATTING_ORDER_1");
    for (int i = 0; i < 12; i++) {
        ASSERT_EQ(custom_t1[i], menu_data.batting_order.batting_order[i], "Team 1 custom Period 1 order preserved");
    }

    // Tick 3: Pad 0 presses Continue (pointer == 0) -> BATTING_ORDER_2
    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_2, (int)menu_data.stage, "Team 1 Continue advances to BATTING_ORDER_2");
    for (int i = 0; i < 12; i++) {
        ASSERT_EQ(custom_t2[i], menu_data.batting_order.batting_order[i], "Team 2 custom Period 1 order preserved");
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_game_over_resets_menu_mode_for_second_match_and_cup(void)
{
    ScenarioContext* ctx = create_scenario();
    MenuData menu_data;
    MenuInfo menu_info;
    unsigned int rng = 1234u;

    // 1. Quick Match GAME_OVER exit resets menuInfo.mode to MENU_ENTRY_NORMAL so Match #2 runs Hutunkeitto.
    memset(&menu_data, 0, sizeof(menu_data));
    menu_info.mode = MENU_ENTRY_GAME_OVER;
    ctx->state->change_screen = 1;
    ctx->state->game_conclusion->is_cup_game = 0;
    ctx->state->game_conclusion->winner = 0;

    KeyStates ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_GAME_OVER, (int)menu_data.stage, "frame 0 of GAME_OVER must not dismiss unseen");

    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)menu_data.stage, "GAME_OVER exits to Front menu");
    ASSERT_EQ(MENU_ENTRY_NORMAL, (int)menu_info.mode, "exiting Quick Match GAME_OVER resets menuInfo.mode");

    // Verify a 2nd match's Batting Order 2 routes to HUTUNKEITTO, never straight to GO_TO_GAME.
    BattingOrderState bo2;
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    init_batting_order_state(&bo2, 1, CONTROL_PLAYER_1, ctx->state, NULL);
    ks = release_key(0, KEY_2);
    ASSERT_EQ(
        MENU_STAGE_HUTUNKEITTO,
        (int)update_batting_order_menu(&bo2, &ks, NULL, MENU_STAGE_BATTING_ORDER_2, menu_info.mode, 0, &setup),
        "Match #2 must enter HUTUNKEITTO after GAME_OVER reset"
    );

    // 2. Cup Match GAME_OVER exit resets menuInfo.mode, clears stale plays_first, and initializes bracket coords.
    TeamID team_ids[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    ctx->state->cup = cup_create(8, 2, 0, 2, team_ids);
    ASSERT_NOT_NULL(ctx->state->cup, "cup created");
    ctx->state->rules->scoreboard.is_cup_game = 1;
    ctx->state->rules->scoreboard.teams[0].value = 1;
    ctx->state->rules->scoreboard.teams[1].value = 2;
    ctx->state->rules->scoreboard.teams[0].control = CONTROL_PLAYER_1;
    ctx->state->rules->scoreboard.teams[1].control = CONTROL_AI;
    ctx->state->currently_played_cup_match_index = cup_get_user_match_index(ctx->state->cup);
    ctx->state->game_conclusion->is_cup_game = 1;
    ctx->state->game_conclusion->winner = 0;

    memset(&menu_data, 0, sizeof(menu_data));
    menu_data.pending_game_setup.plays_first = 1;
    menu_info.mode = MENU_ENTRY_GAME_OVER;
    ctx->state->change_screen = 1;

    ks = (KeyStates){0};
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_GAME_OVER, (int)menu_data.stage, "Cup GAME_OVER entered");

    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_CUP, (int)menu_data.stage, "Cup GAME_OVER exits to Cup menu");
    ASSERT_EQ(MENU_ENTRY_NORMAL, (int)menu_info.mode, "exiting Cup GAME_OVER resets menuInfo.mode");
    ASSERT_EQ(0, menu_data.pending_game_setup.plays_first, "stale plays_first cleared on Cup GAME_OVER exit");
    ASSERT(
        menu_data.cup_menu.view_tree.tree_coordinates[0].x != 0.0f,
        "reset_menu_for_new_game initializes Cup bracket coordinates"
    );

    cup_destroy(ctx->state->cup);
    ctx->state->cup = NULL;
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_hutunkeitto_menu_1p_2p_grip_freeze_and_choice(void)
{
    HutunkeittoState st;
    GameSetup setup;
    unsigned int rng = 777u;

    // 2P Hutunkeitto: advance to grip adjustment
    memset(&setup, 0, sizeof(setup));
    setup.hutunkeitto_winner = -1; // no slot: the toss must write its winner
    init_hutunkeitto_state(&st);
    KeyStates empty = {0};
    for (int f = 0; f < 100 && st.phase < HUTUNKEITTO_GRIP; f++) {
        update_hutunkeitto_menu(&st, &empty, NULL, CONTROL_PLAYER_1, CONTROL_PLAYER_2, &setup, &rng);
    }
    ASSERT_EQ(HUTUNKEITTO_GRIP, st.phase, "hutunkeitto reaches the grip phase");

    // Pad 0 adjusts grip up, then locks ready; subsequent Up presses must not move a locked grip.
    KeyStates hold_up = {0};
    hold_up.down[0][KEY_UP] = 1;
    update_hutunkeitto_menu(&st, &hold_up, NULL, CONTROL_PLAYER_1, CONTROL_PLAYER_2, &setup, &rng);
    int locked_scale = st.left_scale_count;
    ASSERT(locked_scale > 0, "Pad 0 adjusts grip before Ready");

    KeyStates p1_ready = release_key(0, KEY_2);
    update_hutunkeitto_menu(&st, &p1_ready, NULL, CONTROL_PLAYER_1, CONTROL_PLAYER_2, &setup, &rng);
    ASSERT_EQ(1, st.left_ready, "Pad 0 Ready locks left_ready");
    ASSERT_EQ(HUTUNKEITTO_GRIP, st.phase, "still waiting for Pad 1 in 2P mode");

    update_hutunkeitto_menu(&st, &hold_up, NULL, CONTROL_PLAYER_1, CONTROL_PLAYER_2, &setup, &rng);
    ASSERT_EQ(locked_scale, st.left_scale_count, "locked grip must not change while waiting for other player");

    // Pad 1 confirms ready -> advances into the bat climb -> the winner's choice
    KeyStates p2_ready = release_key(1, KEY_2);
    update_hutunkeitto_menu(&st, &p2_ready, NULL, CONTROL_PLAYER_1, CONTROL_PLAYER_2, &setup, &rng);
    ASSERT_EQ(HUTUNKEITTO_CLIMB, st.phase, "both players ready starts bat climb");

    for (int f = 0; f < 2000 && st.phase < HUTUNKEITTO_CHOICE; f++) {
        update_hutunkeitto_menu(&st, &empty, NULL, CONTROL_PLAYER_1, CONTROL_PLAYER_2, &setup, &rng);
    }
    ASSERT_EQ(HUTUNKEITTO_CHOICE, st.phase, "bat climb completes and opens winner side choice");

    int winner_pad = (st.turn_count % 2 == 0) ? CONTROL_PLAYER_1 : CONTROL_PLAYER_2;
    KeyStates choose_right = release_key(winner_pad, KEY_RIGHT);
    update_hutunkeitto_menu(&st, &choose_right, NULL, CONTROL_PLAYER_1, CONTROL_PLAYER_2, &setup, &rng);
    ASSERT_EQ(1, st.pointer, "winner can toggle side choice with Right");

    KeyStates confirm = release_key(winner_pad, KEY_2);
    MenuStage next = update_hutunkeitto_menu(&st, &confirm, NULL, CONTROL_PLAYER_1, CONTROL_PLAYER_2, &setup, &rng);
    ASSERT_EQ(MENU_STAGE_GO_TO_GAME, (int)next, "confirming winner choice launches match");
    ASSERT_EQ(1, setup.plays_first, "confirmed team choice written to setup.plays_first");
    ASSERT_EQ(winner_pad == CONTROL_PLAYER_1 ? 0 : 1, setup.hutunkeitto_winner, "the toss's winner is remembered");

    return TEST_PASSED;
}

// §11: the opening toss's winner chooses the super inning's batting side, with no new toss. The match
// remembers the winner from its launch; before a super inning the dispatcher opens Hutunkeitto straight
// at the choice, and only the winner's pad (or the winner's AI) may make it.
int test_super_inning_side_is_chosen_by_the_opening_hutunkeitto_winner(void)
{
    ScenarioContext* ctx = create_scenario();
    unsigned int rng = 4321u;

    // A new match remembers who won its toss.
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    setup.launch_type = GAME_LAUNCH_NEW;
    setup.game_mode = GAME_MODE_NORMAL;
    setup.team2 = 1;
    setup.half_innings_in_period = 2;
    setup.hutunkeitto_winner = 1;
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        setup.team1_batting_order[i] = i;
        setup.team2_batting_order[i] = i;
    }
    launch_game_from_menu(ctx->state, &setup, &rng);
    ASSERT_EQ(1, ctx->state->rules->scoreboard.hutunkeitto_winner, "the match keeps its toss winner");
    ctx->state->change_screen = 0; // the game screen consumes the launch; the periods are played out

    // Before the super inning, team 2's batting order hands over to Hutunkeitto: no toss, team 2 chooses.
    MenuData menu_data;
    memset(&menu_data, 0, sizeof(menu_data));
    MenuInfo menu_info = {.mode = MENU_ENTRY_SUPER_INNING};
    menu_data.stage = MENU_STAGE_BATTING_ORDER_2;
    menu_data.pending_game_setup.team1_control = CONTROL_PLAYER_1;
    menu_data.pending_game_setup.team2_control = CONTROL_PLAYER_2;
    init_batting_order_state(&menu_data.batting_order, 1, CONTROL_PLAYER_2, ctx->state, NULL);
    KeyStates ks = release_key(1, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_HUTUNKEITTO, (int)menu_data.stage, "the super inning's batting orders lead to the choice");
    const HutunkeittoState* hk = &menu_data.hutunkeitto;
    ASSERT_EQ(HUTUNKEITTO_CHOICE, hk->phase, "no new toss: the super inning opens at the choice");
    ASSERT_EQ(0, hk->toss_held, "no bat is gripped before a super inning");
    ASSERT_EQ(1, hk->chooser, "the opening toss's winner chooses");

    // The loser's pad cannot choose; the winner's can.
    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_HUTUNKEITTO, (int)menu_data.stage, "the toss's loser cannot make the choice");
    ks = release_key(1, KEY_RIGHT);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, &rng);
    ASSERT_EQ(1, menu_data.hutunkeitto.pointer, "the winner moves the choice");
    ks = release_key(1, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, &rng);
    ASSERT_EQ(1, ctx->state->rules->scoreboard.plays_first, "the winner's choice decides who bats first");
    ASSERT_EQ(1, ctx->state->rules->scoreboard.hutunkeitto_winner, "the super inning does not change the winner");

    // An AI winner fields first, as it does after a toss.
    HutunkeittoState ai_choice;
    GameSetup ai_setup;
    memset(&ai_setup, 0, sizeof(ai_setup));
    init_hutunkeitto_winner_choice(&ai_choice, 0);
    KeyStates empty;
    memset(&empty, 0, sizeof(empty));
    ASSERT_EQ(
        MENU_STAGE_GO_TO_GAME,
        (int)update_hutunkeitto_menu(&ai_choice, &empty, NULL, CONTROL_AI, CONTROL_PLAYER_1, &ai_setup, &rng),
        "an AI winner decides at once"
    );
    ASSERT_EQ(1, ai_setup.plays_first, "an AI winner (team 1) fields first, so team 2 bats first");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_team_selection_single_pad_profile_and_live_switch(void)
{
    InputProfile saved = *input_profile_get_active();
    InputProfile touch1;
    input_profile_configure(&touch1, 1, INPUT_DEVICE_TOUCH);
    input_profile_set_active(&touch1);

    TeamSelectionState st;
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    init_team_selection_state(&st, 4);

    // Confirm Team 1 -> CONTROL_1 should have 2 options (Player 1, AI)
    KeyStates ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(TEAM_SELECTION_STAGE_CONTROL_1, (int)st.state, "enters CONTROL_1");
    ASSERT_EQ(2, st.rem, "1-pad mode offers only Player 1 and AI");
    ASSERT_EQ(0, st.pointer, "starts on Player 1");

    // Step DOWN once -> index 1 is AI (Player 2 omitted)
    ks = release_key(0, KEY_DOWN);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(1, st.pointer, "step down lands on AI");
    // Step back UP to Player 1 and confirm
    ks = release_key(0, KEY_UP);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(CONTROL_PLAYER_1, st.team1_controller, "team 1 controlled by Player 1");

    // Confirm Team 2 -> CONTROL_2 defaults to AI (index 1); UP/DOWN cannot leave AI because Player 1 conflicts
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(TEAM_SELECTION_STAGE_CONTROL_2, (int)st.state, "enters CONTROL_2");
    ASSERT_EQ(1, st.pointer, "CONTROL_2 starts on AI (index 1)");

    ks = release_key(0, KEY_DOWN);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(1, st.pointer, "DOWN stays pinned on AI when Player 1 conflicts and Player 2 is absent");

    ks = release_key(0, KEY_UP);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(1, st.pointer, "UP stays pinned on AI when Player 1 conflicts and Player 2 is absent");

    // Live switch to 2-pad keyboard mid-screen -> Player 2 becomes selectable immediately
    InputProfile kb2;
    input_profile_set_defaults(&kb2);
    input_profile_set_active(&kb2);
    ks = release_key(0, KEY_UP);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(3, st.rem, "hot-switching to 2-pad keyboard restores 3 options");
    ASSERT_EQ(2, st.pointer, "UP from Player 2 (index 1) wraps cleanly to AI (index 2)");
    ks = release_key(0, KEY_UP);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(1, st.pointer, "UP from AI selects Player 2");

    // Hot-switch back to 1-pad touch while pointer was on Player 2 -> clamps safely to AI
    input_profile_set_active(&touch1);
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup);
    ASSERT_EQ(TEAM_SELECTION_STAGE_INNINGS, (int)st.state, "confirming after hot-switch back advances cleanly");
    ASSERT_EQ(CONTROL_AI, st.team2_controller, "team 2 resolves to AI, never unavailable Player 2");

    // When Team 1 is AI on 1-pad touch, Team 2 can still choose Player 1
    init_team_selection_state(&st, 4);
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup); // TEAM_1 -> CONTROL_1
    ks = release_key(0, KEY_DOWN);
    update_team_selection_menu(&st, &ks, NULL, &setup); // pointer 1 -> AI
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup); // CONTROL_1 (AI) -> TEAM_2
    ASSERT_EQ(CONTROL_AI, st.team1_controller, "team 1 can be AI on 1-pad touch");
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup); // TEAM_2 -> CONTROL_2 (default AI index 1)
    ks = release_key(0, KEY_UP);
    update_team_selection_menu(&st, &ks, NULL, &setup); // index 0 -> Player 1
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &setup); // CONTROL_2 -> INNINGS
    ASSERT_EQ(CONTROL_PLAYER_1, st.team2_controller, "team 2 can be Player 1 when team 1 is AI");

    input_profile_set_active(&saved);
    return TEST_PASSED;
}

int test_app_get_ui_context_covers_all_phases(void)
{
    AppContext app;
    memset(&app, 0, sizeof(app));

    ASSERT_EQ(APP_UI_CTX_MENU, (int)app_get_ui_context(NULL), "NULL app yields MENU");

    app.state_info.screen = SCREEN_LOADING;
    ASSERT_EQ(APP_UI_CTX_MENU, (int)app_get_ui_context(&app), "loading screen yields MENU");

    app.state_info.screen = SCREEN_MAIN_MENU;
    app.menu_data.stage = MENU_STAGE_FRONT;
    ASSERT_EQ(APP_UI_CTX_MENU, (int)app_get_ui_context(&app), "front menu yields MENU");

    app.menu_data.stage = MENU_STAGE_HUTUNKEITTO;
    app.menu_data.hutunkeitto.phase = HUTUNKEITTO_BAT_FALLING;
    ASSERT_EQ(APP_UI_CTX_MENU, (int)app_get_ui_context(&app), "hutunkeitto drop animation yields MENU");
    app.menu_data.hutunkeitto.phase = HUTUNKEITTO_GRIP;
    ASSERT_EQ(APP_UI_CTX_HUTUNKEITTO_GRIP, (int)app_get_ui_context(&app), "hutunkeitto grip yields GRIP");
    app.menu_data.hutunkeitto.phase = HUTUNKEITTO_CHOICE;
    ASSERT_EQ(APP_UI_CTX_HUTUNKEITTO_CHOICE, (int)app_get_ui_context(&app), "hutunkeitto choice yields CHOICE");

    // In-game contexts
    app.state_info.screen = SCREEN_GAME;
    app.state_info.paused = 1;
    ASSERT_EQ(APP_UI_CTX_PAUSED, (int)app_get_ui_context(&app), "paused game yields PAUSED");
    app.state_info.paused = 0;

    // AI vs AI -> WATCHING
    app.rules.scoreboard.plays_first = 0;
    app.rules.scoreboard.inning = 0;
    app.rules.scoreboard.teams[0].control = CONTROL_AI;
    app.rules.scoreboard.teams[1].control = CONTROL_AI;
    ASSERT_EQ(APP_UI_CTX_WATCHING, (int)app_get_ui_context(&app), "AI vs AI yields WATCHING");

    // Human batting (team 0 bats at inning 0 when plays_first == 0)
    app.rules.scoreboard.teams[0].control = CONTROL_PLAYER_1;
    app.match.offers.free_walk = 0;
    app.match.offers.batter_seat = 0;
    ASSERT_EQ(APP_UI_CTX_BATTING, (int)app_get_ui_context(&app), "human batting yields BATTING");

    app.match.offers.batter_seat = 1;
    ASSERT_EQ(APP_UI_CTX_BATTING_SELECT, (int)app_get_ui_context(&app), "batter offer yields BATTING_SELECT");

    app.match.offers.free_walk = 1;
    ASSERT_EQ(APP_UI_CTX_BATTING_WALK, (int)app_get_ui_context(&app), "free walk offer takes priority -> BATTING_WALK");

    // Human fielding (team 0 catches when inning == 1)
    app.rules.scoreboard.inning = 1;
    app.match.ball.holder = -1;
    ASSERT_EQ(APP_UI_CTX_FIELDING_CHASE, (int)app_get_ui_context(&app), "loose ball fielding yields FIELDING_CHASE");

    app.match.ball.holder = 5;
    app.match.fielding_posts.baseman[0] = 5;
    app.match.catching.controlled_fielder = 5;
    app.rules.referee.wounding_evaluation_active = 0;
    ASSERT_EQ(APP_UI_CTX_FIELDING_PITCH, (int)app_get_ui_context(&app), "lukkari holding ball yields FIELDING_PITCH");

    app.match.catching.controlled_fielder = 6;
    ASSERT_EQ(
        APP_UI_CTX_FIELDING_THROW, (int)app_get_ui_context(&app), "non-lukkari ball holder yields FIELDING_THROW"
    );

    app.rules.referee.wounding_evaluation_active = 1;
    ASSERT_EQ(
        APP_UI_CTX_FIELDING_DROP, (int)app_get_ui_context(&app),
        "ball holder during koppi evaluation yields FIELDING_DROP"
    );

    // Per-pad cardinal preference: fielding pad moves 8-way (0), batting/menu/paused pads snap 4-way (1).
    app.rules.scoreboard.teams[0].control = CONTROL_PLAYER_1;
    app.rules.scoreboard.teams[1].control = CONTROL_PLAYER_2;
    app.rules.scoreboard.inning = 0; // team 0 (P1) bats, team 1 (P2) fields
    ASSERT_EQ(1, app_pad_prefers_cardinal(&app, 0), "batting P1 prefers cardinal stick snapping");
    ASSERT_EQ(0, app_pad_prefers_cardinal(&app, 1), "fielding P2 allows 8-way diagonal stick movement");
    app.rules.scoreboard.inning = 1; // sides swap: team 1 (P2) bats, team 0 (P1) fields
    ASSERT_EQ(0, app_pad_prefers_cardinal(&app, 0), "after side swap, fielding P1 moves 8-way");
    ASSERT_EQ(1, app_pad_prefers_cardinal(&app, 1), "after side swap, batting P2 snaps 4-way");
    app.state_info.paused = 1;
    ASSERT_EQ(1, app_pad_prefers_cardinal(&app, 0), "paused game snaps all pads 4-way");

    return TEST_PASSED;
}

static PointerState make_click(float x, float y, PointerKind kind)
{
    PointerState p = {0};
    p.active = 1;
    p.kind = kind;
    p.x = x;
    p.y = y;
    p.start_x = x;
    p.start_y = y;
    p.clicked = 1;
    p.released = 1;
    return p;
}

int test_menus_pointer_click_hover_scroll_and_pause_overlay(void)
{
    ScenarioContext* ctx = create_scenario();
    KeyStates empty = {0};

    // 1. Front menu: mouse hover only moves focus when moved=1; click activates Play and Language
    {
        Language orig_lang = i18n_get_language();
        i18n_set_language(LANG_FI);

        FrontMenuState fm;
        init_front_menu_state(&fm);

        // Stationary mouse over Cup (y ~ 485) must not steal focus when moved=0
        PointerState hover_idle = {.active = 1, .kind = POINTER_KIND_MOUSE, .x = 960.0f, .y = 485.0f, .moved = 0};
        update_front_menu(&fm, &empty, &hover_idle);
        ASSERT_EQ(0, fm.pointer, "stationary mouse does not hijack front menu cursor");

        // Moving mouse over Cup updates focus to 1
        PointerState hover_move = {.active = 1, .kind = POINTER_KIND_MOUSE, .x = 960.0f, .y = 485.0f, .moved = 1};
        update_front_menu(&fm, &empty, &hover_move);
        ASSERT_EQ(1, fm.pointer, "moving mouse hovers Cup button");

        // Clicking Language (index 3 -> y = 356 + 3*92 + 37 = 669) toggles FI -> EN
        PointerState click_lang = make_click(960.0f, 669.0f, POINTER_KIND_TOUCH);
        ASSERT_EQ(MENU_STAGE_FRONT, (int)update_front_menu(&fm, &empty, &click_lang), "Language click stays on front");
        ASSERT_EQ(LANG_EN, (int)i18n_get_language(), "clicking Language toggles locale");

        // Clicking Play (index 0 -> y = 356 + 37 = 393) enters Team Selection
        PointerState click_play = make_click(960.0f, 393.0f, POINTER_KIND_TOUCH);
        ASSERT_EQ(
            MENU_STAGE_TEAM_SELECTION, (int)update_front_menu(&fm, &empty, &click_play),
            "clicking Play enters team selection"
        );

        i18n_set_language(orig_lang);
    }

    // 2. Team selection with 12 clubs: wheel scroll reveals club #11, click selects it, Back returns
    {
        TeamSelectionState ts;
        GameSetup setup;
        memset(&setup, 0, sizeof(setup));
        init_team_selection_state(&ts, 12);

        // Scroll down to bottom of the 12-team list
        PointerState wheel = {.active = 1, .kind = POINTER_KIND_MOUSE, .x = 400.0f, .y = 450.0f, .scroll_y = 600.0f};
        update_team_selection_menu(&ts, &empty, &wheel, &setup);
        ASSERT(ts.scroll.scroll_y > 200.0f, "wheel scrolls 12-team list");

        // Click bottom visible row (club index 11: viewport bottom = 286 + 580 = 866, row center ~ 834)
        PointerState click_last = make_click(400.0f, 834.0f, POINTER_KIND_TOUCH);
        update_team_selection_menu(&ts, &empty, &click_last, &setup);
        ASSERT_EQ(TEAM_SELECTION_STAGE_CONTROL_1, (int)ts.state, "clicking scrolled team advances to CONTROL_1");
        ASSERT_EQ(11, ts.team1, "clicked scrolled row selects exact team index 11");

        // Click Back button -> returns to TEAM_1, then Back again -> returns to FRONT
        UiRect back = ui_back_button_rect();
        PointerState click_back = make_click(back.x + back.w * 0.5f, back.y + back.h * 0.5f, POINTER_KIND_TOUCH);
        update_team_selection_menu(&ts, &empty, &click_back, &setup);
        ASSERT_EQ(TEAM_SELECTION_STAGE_TEAM_1, (int)ts.state, "Back button returns from CONTROL_1 to TEAM_1");
        ASSERT_EQ(
            MENU_STAGE_FRONT, (int)update_team_selection_menu(&ts, &empty, &click_back, &setup),
            "Back button from TEAM_1 returns to Front menu"
        );
    }

    // 3. Batting order: tap marks, tap same unmarks, tap other swaps, tap Continue advances
    {
        BattingOrderState bo;
        GameSetup setup;
        memset(&setup, 0, sizeof(setup));
        init_batting_order_state(&bo, 0, CONTROL_PLAYER_1, ctx->state, NULL);

        // Row 0 center y = 260 + 20 = 280; Row 2 center y = 260 + 2*45 + 20 = 370
        PointerState tap0 = make_click(500.0f, 280.0f, POINTER_KIND_TOUCH);
        update_batting_order_menu(&bo, &empty, &tap0, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
        ASSERT_EQ(1, bo.mark, "tapping row 0 marks slot 1");

        // Tapping row 0 again unmarks cleanly
        update_batting_order_menu(&bo, &empty, &tap0, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
        ASSERT_EQ(0, bo.mark, "tapping marked row again cancels mark");

        // Tap row 0 then row 2 -> swaps player 0 and player 2
        update_batting_order_menu(&bo, &empty, &tap0, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
        PointerState tap2 = make_click(500.0f, 370.0f, POINTER_KIND_TOUCH);
        update_batting_order_menu(&bo, &empty, &tap2, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup);
        ASSERT_EQ(0, bo.mark, "second tap completes swap and clears mark");
        ASSERT_EQ(2, bo.batting_order[0], "slot 0 holds player 2");
        ASSERT_EQ(0, bo.batting_order[2], "slot 2 holds player 0");

        // Tap Continue button (center 960, 876) -> advances to BATTING_ORDER_2
        PointerState tap_cont = make_click(960.0f, 876.0f, POINTER_KIND_TOUCH);
        ASSERT_EQ(
            MENU_STAGE_BATTING_ORDER_2,
            (int)update_batting_order_menu(
                &bo, &empty, &tap_cont, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup
            ),
            "tapping Continue advances to BATTING_ORDER_2"
        );
    }

    // 4. Help menu tabs & Back button
    {
        HelpMenuState help;
        init_help_menu(&help);
        UiTabStripSpec tabs = {.bounds = {316.0f, 36.0f, 1556.0f, 62.0f}, .count = HELP_PAGE_COUNT, .gap = 10.0f};
        UiRect tab3 = ui_tab_strip_item_rect(&tabs, 3);
        PointerState click_tab3 = make_click(tab3.x + tab3.w * 0.5f, tab3.y + tab3.h * 0.5f, POINTER_KIND_MOUSE);
        ASSERT_EQ(MENU_STAGE_HELP, (int)update_help_menu(&help, &empty, &click_tab3), "clicking tab stays on Help");
        ASSERT_EQ(3, help.page, "clicking tab 3 jumps straight to Pitching page");

        UiRect back = ui_back_button_rect();
        PointerState click_back = make_click(back.x + back.w * 0.5f, back.y + back.h * 0.5f, POINTER_KIND_TOUCH);
        ASSERT_EQ(MENU_STAGE_FRONT, (int)update_help_menu(&help, &empty, &click_back), "Help Back returns to Front");
    }

    // 5. Hutunkeitto pointer grip (+) / Ready and choice click
    {
        HutunkeittoState hk;
        GameSetup setup;
        memset(&setup, 0, sizeof(setup));
        unsigned int rng = 55u;
        init_hutunkeitto_state(&hk);
        for (int f = 0; f < 100 && hk.phase < HUTUNKEITTO_GRIP; f++) {
            update_hutunkeitto_menu(&hk, &empty, NULL, CONTROL_PLAYER_1, CONTROL_AI, &setup, &rng);
        }
        ASSERT_EQ(HUTUNKEITTO_GRIP, (int)hk.phase, "hutunkeitto reaches grip phase");

        // Hold '+' button for side 0 (cx=460 -> + at 586..674, y 266..334)
        PointerState hold_plus = {
            .active = 1,
            .kind = POINTER_KIND_TOUCH,
            .x = 630.0f,
            .y = 300.0f,
            .start_x = 630.0f,
            .start_y = 300.0f,
            .down = 1
        };
        update_hutunkeitto_menu(&hk, &empty, &hold_plus, CONTROL_PLAYER_1, CONTROL_AI, &setup, &rng);
        ASSERT(hk.left_scale_count > 0, "holding '+' widens grip");

        // Click Ready button (cx=460 -> Ready at 350..570, y 266..334)
        PointerState click_ready = make_click(460.0f, 300.0f, POINTER_KIND_TOUCH);
        update_hutunkeitto_menu(&hk, &empty, &click_ready, CONTROL_PLAYER_1, CONTROL_AI, &setup, &rng);
        ASSERT_EQ(1, hk.left_ready, "tapping Ready locks grip");

        // Winner choice: click Team 2 card (1140..1740, 294..382)
        init_hutunkeitto_winner_choice(&hk, 0);
        PointerState click_t2 = make_click(1440.0f, 338.0f, POINTER_KIND_TOUCH);
        ASSERT_EQ(
            MENU_STAGE_GO_TO_GAME,
            (int)update_hutunkeitto_menu(&hk, &empty, &click_t2, CONTROL_PLAYER_1, CONTROL_AI, &setup, &rng),
            "clicking Team 2 card launches game"
        );
        ASSERT_EQ(1, setup.plays_first, "clicking Team 2 card sets Team 2 to bat first");
    }

    // 6. Pause overlay direct pointer click
    {
        int pause_ptr = 0;
        PointerState click_exit = make_click(960.0f, 444.0f, POINTER_KIND_MOUSE);
        ASSERT_EQ(
            PAUSE_ACTION_MAIN_MENU, (int)update_pause_menu(&pause_ptr, &empty, &click_exit),
            "clicking Main menu button on pause overlay exits"
        );
        PointerState click_resume = make_click(960.0f, 360.0f, POINTER_KIND_TOUCH);
        ASSERT_EQ(
            PAUSE_ACTION_RESUME, (int)update_pause_menu(&pause_ptr, &empty, &click_resume),
            "tapping Resume button on pause overlay resumes"
        );
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
