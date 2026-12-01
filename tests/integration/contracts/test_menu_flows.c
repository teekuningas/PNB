#include "all_contracts.h"
#include "batting_order_menu.h"
#include "front_menu.h"
#include "game_over_menu.h"
#include "game_screen.h"
#include "help_menu.h"
#include "homerun_contest_menu.h"
#include "i18n.h"
#include "menu_types.h"
#include "scenario_builder.h"
#include "team_selection_menu.h"
#include "test_helpers.h"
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
    ASSERT_EQ(MENU_STAGE_TEAM_SELECTION, (int)update_front_menu(&st, &ks), "Play opens team selection");

    // Wrap UP from 0 -> 4 (Quit)
    ks = release_key(0, KEY_UP);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_front_menu(&st, &ks), "UP keeps stage on front menu");
    ASSERT_EQ(4, st.pointer, "UP wraps to Quit");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_QUIT, (int)update_front_menu(&st, &ks), "selecting Quit returns MENU_STAGE_QUIT");

    // Step UP to Language (index 3) and toggle with KEY_RIGHT and KEY_2
    ks = release_key(0, KEY_UP);
    update_front_menu(&st, &ks);
    ASSERT_EQ(3, st.pointer, "pointer moves to Language");
    ks = release_key(0, KEY_RIGHT);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_front_menu(&st, &ks), "Language toggle stays on front menu");
    ASSERT_EQ(LANG_EN, (int)i18n_get_language(), "KEY_RIGHT toggles FI -> EN");
    ks = release_key(0, KEY_2);
    update_front_menu(&st, &ks);
    ASSERT_EQ(LANG_FI, (int)i18n_get_language(), "KEY_2 toggles EN -> FI");

    // Step UP to Help (2) and Cup (1)
    ks = release_key(0, KEY_UP);
    update_front_menu(&st, &ks);
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_HELP, (int)update_front_menu(&st, &ks), "Help opens help screen");

    ks = release_key(0, KEY_UP);
    update_front_menu(&st, &ks);
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_CUP, (int)update_front_menu(&st, &ks), "Cup opens cup menu");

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
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_team_selection_menu(&st, &ks, &setup), "KEY_1 on TEAM_1 returns to front");

    // Pick Team 1 = index 1, Control 1 = CONTROL_PLAYER_1 (0)
    ks = release_key(0, KEY_DOWN);
    update_team_selection_menu(&st, &ks, &setup);
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, &setup);
    ASSERT_EQ(TEAM_SELECTION_STAGE_CONTROL_1, (int)st.state, "advances to CONTROL_1");
    ASSERT_EQ(1, st.team1, "records team1 selection");

    ks = release_key(0, KEY_2); // keeps CONTROL_PLAYER_1 (0)
    update_team_selection_menu(&st, &ks, &setup);
    ASSERT_EQ(TEAM_SELECTION_STAGE_TEAM_2, (int)st.state, "advances to TEAM_2");
    ASSERT_EQ(CONTROL_PLAYER_1, st.team1_controller, "records CONTROL_PLAYER_1");

    // Pick Team 2 = index 2 -> enters CONTROL_2 defaulting to CONTROL_AI (2)
    ks = release_key(0, KEY_DOWN);
    update_team_selection_menu(&st, &ks, &setup);
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, &setup);
    ASSERT_EQ(TEAM_SELECTION_STAGE_CONTROL_2, (int)st.state, "advances to CONTROL_2");
    ASSERT_EQ(CONTROL_AI, st.pointer, "CONTROL_2 starts on AI");

    // Stepping DOWN from CONTROL_AI (2) must skip conflicting CONTROL_PLAYER_1 (0) and land on CONTROL_PLAYER_2 (1)
    ks = release_key(0, KEY_DOWN);
    update_team_selection_menu(&st, &ks, &setup);
    ASSERT_EQ(CONTROL_PLAYER_2, st.pointer, "human pad conflict guard skips CONTROL_PLAYER_1");

    // Step back UP to CONTROL_AI (2), confirm -> INNINGS (pointer 1 = 4 half-innings), then confirm
    ks = release_key(0, KEY_UP);
    update_team_selection_menu(&st, &ks, &setup);
    ASSERT_EQ(CONTROL_AI, st.pointer, "UP skips back to CONTROL_AI");

    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, &setup);
    ASSERT_EQ(TEAM_SELECTION_STAGE_INNINGS, (int)st.state, "advances to INNINGS");

    ks = release_key(0, KEY_DOWN); // pointer 2 -> 8 half-innings (4 full innings)
    update_team_selection_menu(&st, &ks, &setup);
    ks = release_key(0, KEY_2);
    MenuStage next = update_team_selection_menu(&st, &ks, &setup);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)next, "confirming innings advances to BATTING_ORDER_1");
    ASSERT_EQ(1, setup.team1, "GameSetup records team1");
    ASSERT_EQ(2, setup.team2, "GameSetup records team2");
    ASSERT_EQ(CONTROL_PLAYER_1, (int)setup.team1_control, "GameSetup records team1_control");
    ASSERT_EQ(CONTROL_AI, (int)setup.team2_control, "GameSetup records team2_control");
    ASSERT_EQ(8, setup.half_innings_in_period, "GameSetup records chosen half_innings_in_period");

    // Verify AI-vs-AI (CONTROL_AI on both teams) is allowed without conflict skipping
    init_team_selection_state(&st, 4);
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, &setup); // TEAM_1 -> CONTROL_1
    ks = release_key(0, KEY_UP); // pointer 0 -> 2 (CONTROL_AI)
    update_team_selection_menu(&st, &ks, &setup);
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, &setup); // CONTROL_1 (AI) -> TEAM_2
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, &setup); // TEAM_2 -> CONTROL_2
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
    init_batting_order_state(&bo, 0, CONTROL_PLAYER_1, ctx->state);
    KeyStates ks = release_key(0, KEY_DOWN); // pointer = 1 (slot 0)
    update_batting_order_menu(&bo, &ks, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, &setup);
    ks = release_key(0, KEY_2); // mark slot 0
    update_batting_order_menu(&bo, &ks, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, &setup);
    ASSERT_EQ(1, bo.mark, "first KEY_2 marks player slot");

    ks = release_key(0, KEY_DOWN); // pointer = 2 (slot 1)
    update_batting_order_menu(&bo, &ks, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, &setup);
    ks = release_key(0, KEY_2); // swap slots 0 and 1
    update_batting_order_menu(&bo, &ks, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, &setup);
    ASSERT_EQ(0, bo.mark, "second KEY_2 completes swap and clears mark");
    ASSERT_EQ(1, bo.batting_order[0], "slot 0 now holds player 1");
    ASSERT_EQ(0, bo.batting_order[1], "slot 1 now holds player 0");

    // Move back to Continue (pointer 0) and confirm
    ks = release_key(0, KEY_UP);
    update_batting_order_menu(&bo, &ks, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, &setup);
    ks = release_key(0, KEY_UP);
    update_batting_order_menu(&bo, &ks, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, &setup);
    ks = release_key(0, KEY_2);
    MenuStage next = update_batting_order_menu(&bo, &ks, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, &setup);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_2, (int)next, "Continue on team 1 advances to BATTING_ORDER_2");
    ASSERT_EQ(1, setup.team1_batting_order[0], "swapped batting order is copied to GameSetup");

    // AI auto-advances without keys: NORMAL/SUPER_INNING -> HUTUNKEITTO, INTER_PERIOD -> GO_TO_GAME
    KeyStates empty;
    memset(&empty, 0, sizeof(empty));
    init_batting_order_state(&bo, 1, CONTROL_AI, ctx->state);
    ASSERT_EQ(
        MENU_STAGE_HUTUNKEITTO,
        (int)update_batting_order_menu(&bo, &empty, MENU_STAGE_BATTING_ORDER_2, MENU_ENTRY_NORMAL, &setup),
        "AI team 2 in NORMAL advances to hutunkeitto"
    );
    ASSERT_EQ(
        MENU_STAGE_HUTUNKEITTO,
        (int)update_batting_order_menu(&bo, &empty, MENU_STAGE_BATTING_ORDER_2, MENU_ENTRY_SUPER_INNING, &setup),
        "AI team 2 in SUPER_INNING advances to hutunkeitto"
    );
    ASSERT_EQ(
        MENU_STAGE_GO_TO_GAME,
        (int)update_batting_order_menu(&bo, &empty, MENU_STAGE_BATTING_ORDER_2, MENU_ENTRY_INTER_PERIOD, &setup),
        "AI team 2 in INTER_PERIOD skips hutunkeitto and launches game"
    );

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
        (int)update_homerun_contest_menu(&hr1, &empty, MENU_STAGE_HOMERUN_CONTEST_1, &setup, ctx->state->team_data),
        "AI team 1 contest setup advances to team 2"
    );
    ASSERT_EQ(
        MENU_STAGE_GO_TO_GAME,
        (int)update_homerun_contest_menu(&hr2, &empty, MENU_STAGE_HOMERUN_CONTEST_2, &setup, ctx->state->team_data),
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
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_game_over_menu(&conclusion, &ks), "normal game-over returns to front menu");
    conclusion.is_cup_game = 1;
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_CUP, (int)update_game_over_menu(&conclusion, &ks), "cup game-over returns to cup menu");

    // 3. Help menu pagination and back exit
    HelpMenuState help;
    init_help_menu(&help);
    ASSERT_EQ(0, help.page, "help starts on page 0");
    ks = release_key(0, KEY_LEFT);
    ASSERT_EQ(MENU_STAGE_HELP, (int)update_help_menu(&help, &ks), "KEY_LEFT on page 0 stays on help");
    ASSERT_EQ(0, help.page, "page never underflows below 0");

    for (int p = 1; p < HELP_PAGE_COUNT; p++) {
        ks = release_key(0, KEY_RIGHT);
        ASSERT_EQ(MENU_STAGE_HELP, (int)update_help_menu(&help, &ks), "KEY_RIGHT advances within help pages");
        ASSERT_EQ(p, help.page, "page increments by 1");
    }
    ks = release_key(0, KEY_RIGHT);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_help_menu(&help, &ks), "advancing past final help page returns to front");

    init_help_menu(&help);
    ks = release_key(0, KEY_1);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_help_menu(&help, &ks), "KEY_1 exits help immediately to front");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_pause_overlay_navigation_and_safe_escape(void)
{
    // 1. Direct pause state-machine proof
    int pointer = 0;
    KeyStates ks = release_key(0, KEY_DOWN);
    ASSERT_EQ(PAUSE_ACTION_NONE, (int)update_pause_menu(&pointer, &ks), "DOWN stays on pause overlay");
    ASSERT_EQ(1, pointer, "DOWN moves cursor from Resume (0) to Main menu (1)");

    // Pressing Esc (KEY_HOME) must ALWAYS resume safely, never exit even when Main menu is highlighted!
    ks = release_key(0, KEY_HOME);
    ASSERT_EQ(PAUSE_ACTION_RESUME, (int)update_pause_menu(&pointer, &ks), "Esc always resumes safely");

    // Pressing Back (KEY_1) also resumes safely from either pad.
    ks = release_key(1, KEY_1);
    ASSERT_EQ(PAUSE_ACTION_RESUME, (int)update_pause_menu(&pointer, &ks), "KEY_1 resumes safely");

    // Pad 1 UP wraps cursor back to Resume (0); KEY_2 confirms Resume.
    ks = release_key(1, KEY_UP);
    ASSERT_EQ(PAUSE_ACTION_NONE, (int)update_pause_menu(&pointer, &ks), "UP stays on pause overlay");
    ASSERT_EQ(0, pointer, "UP moves cursor back to Resume (0)");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(PAUSE_ACTION_RESUME, (int)update_pause_menu(&pointer, &ks), "KEY_2 on Resume returns RESUME");

    // Moving to Main menu (1) and pressing KEY_2 exits to main menu.
    ks = release_key(0, KEY_DOWN);
    update_pause_menu(&pointer, &ks);
    ks = release_key(0, KEY_2);
    ASSERT_EQ(PAUSE_ACTION_MAIN_MENU, (int)update_pause_menu(&pointer, &ks), "KEY_2 on Main menu returns MAIN_MENU");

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
    update_game_screen(ctx->state, &hud, &camera, &players, &menu_info);
    ASSERT_EQ(1, ctx->state->paused, "first Esc pauses the match");
    ASSERT_EQ(0, hud.pause_pointer, "opening pause always focuses Resume");
    ASSERT_EQ(SCREEN_GAME, (int)ctx->state->screen, "pausing keeps screen on SCREEN_GAME");

    // Second Esc resumes instead of accidentally exiting the match.
    *ctx->state->key_states = release_key(0, KEY_HOME);
    update_game_screen(ctx->state, &hud, &camera, &players, &menu_info);
    ASSERT_EQ(0, ctx->state->paused, "second Esc resumes the match");
    ASSERT_EQ(SCREEN_GAME, (int)ctx->state->screen, "second Esc never exits to main menu");

    // Pause again, move to Main menu, confirm -> returns to main menu cleanly with paused cleared.
    *ctx->state->key_states = release_key(0, KEY_HOME);
    update_game_screen(ctx->state, &hud, &camera, &players, &menu_info);
    *ctx->state->key_states = release_key(0, KEY_DOWN);
    update_game_screen(ctx->state, &hud, &camera, &players, &menu_info);
    ASSERT_EQ(1, hud.pause_pointer, "DOWN selects Main menu in pause overlay");
    *ctx->state->key_states = release_key(0, KEY_2);
    update_game_screen(ctx->state, &hud, &camera, &players, &menu_info);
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
