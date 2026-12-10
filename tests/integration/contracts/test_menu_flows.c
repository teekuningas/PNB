#include "all_contracts.h"
#include "app.h"
#include "batting_order_menu.h"
#include "clubs_menu.h"
#include "controls_menu.h"
#include "fill_player_data.h"
#include "front_menu.h"
#include "game_over_menu.h"
#include "game_reset.h"
#include "game_screen.h"
#include "help_menu.h"
#include "homerun_contest_menu.h"
#include "hutunkeitto_menu.h"
#include "i18n.h"
#include "input_profile.h"
#include "input_router.h"
#include "key_config.h"
#include "main_menu.h"
#include "menu_helpers.h"
#include "menu_types.h"
#include "raw_input.h"
#include "rules_state.h"
#include "scenario_builder.h"
#include "season.h"
#include "season_menu.h"
#include "team_selection_menu.h"
#include "test_helpers.h"
#include "ui_keyboard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

// Loads the shipped clubs as this machine's catalog and plays from it, as the Front menu does; the
// fixture's synthetic clubs come back afterwards.
static void swap_to_real_catalog(StateInfo* st, TeamData** out_orig_td, int* out_orig_nt)
{
    *out_orig_td = st->catalog.teams;
    *out_orig_nt = st->catalog.count;
    st->catalog = (TeamCatalog){NULL, 0};
    fill_player_data(&st->catalog, "data/teams.xml");
    match_rosters_from_catalog(st);
}

static void restore_synth_catalog(StateInfo* st, TeamData* orig_td, int orig_nt)
{
    clean_player_data(&st->catalog);
    st->catalog = (TeamCatalog){orig_td, orig_nt};
    match_rosters_from_catalog(st);
}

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
    ASSERT_EQ(0, st.pointer, "front menu starts on Quick Match");

    KeyStates ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_TEAM_SELECTION, (int)update_front_menu(&st, &ks, NULL), "Quick Match opens team selection");

    // Step DOWN to Season (1) and Home-Run Contest (2)
    ks = release_key(0, KEY_DOWN);
    update_front_menu(&st, &ks, NULL);
    ASSERT_EQ(1, st.pointer, "DOWN moves to Season");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_SEASON, (int)update_front_menu(&st, &ks, NULL), "Season opens competition menu");

    ks = release_key(0, KEY_DOWN);
    update_front_menu(&st, &ks, NULL);
    ASSERT_EQ(2, st.pointer, "DOWN moves to Home-Run Contest");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(
        MENU_STAGE_CONTEST_SELECTION, (int)update_front_menu(&st, &ks, NULL),
        "Home-Run Contest returns MENU_STAGE_CONTEST_SELECTION"
    );

    // Step DOWN to Clubs (3)
    ks = release_key(0, KEY_DOWN);
    update_front_menu(&st, &ks, NULL);
    ASSERT_EQ(3, st.pointer, "DOWN moves to Clubs");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_CLUBS, (int)update_front_menu(&st, &ks, NULL), "Clubs opens clubs editor");

    // The menu is a 4 + 2x2 grid navigated spatially: nothing lies above Quick Match, so UP stays put.
    st.pointer = 0;
    ks = release_key(0, KEY_UP);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_front_menu(&st, &ks, NULL), "UP keeps stage on front menu");
    ASSERT_EQ(0, st.pointer, "UP from the top item stays on Quick Match");

    // From Clubs (3): DOWN reaches Controls (4), RIGHT crosses to Help (5), DOWN reaches Quit (7).
    st.pointer = 3;
    ks = release_key(0, KEY_DOWN);
    update_front_menu(&st, &ks, NULL);
    ASSERT_EQ(4, st.pointer, "DOWN from Clubs lands on Controls");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_CONTROLS, (int)update_front_menu(&st, &ks, NULL), "Controls opens controls screen");
    ks = release_key(0, KEY_RIGHT);
    update_front_menu(&st, &ks, NULL);
    ASSERT_EQ(5, st.pointer, "RIGHT from Controls crosses to Help");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_HELP, (int)update_front_menu(&st, &ks, NULL), "Help opens help screen");
    ks = release_key(0, KEY_DOWN);
    update_front_menu(&st, &ks, NULL);
    ASSERT_EQ(7, st.pointer, "DOWN from Help lands on Quit");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_QUIT, (int)update_front_menu(&st, &ks, NULL), "selecting Quit returns MENU_STAGE_QUIT");

    // LEFT reaches Language (6); Action 1 toggles it both ways.
    ks = release_key(0, KEY_LEFT);
    update_front_menu(&st, &ks, NULL);
    ASSERT_EQ(6, st.pointer, "LEFT from Quit moves to Language");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_front_menu(&st, &ks, NULL), "Language toggle stays on front menu");
    ASSERT_EQ(LANG_EN, (int)i18n_get_language(), "KEY_2 toggles FI -> EN");
    ks = release_key(0, KEY_2);
    update_front_menu(&st, &ks, NULL);
    ASSERT_EQ(LANG_FI, (int)i18n_get_language(), "KEY_2 toggles EN -> FI");

    // Shared screens answer to every human pad: Keyboard 2 / a second gamepad drives the front menu too.
    st.pointer = 0;
    ks = release_key(1, KEY_DOWN);
    update_front_menu(&st, &ks, NULL);
    ASSERT_EQ(1, st.pointer, "pad 2's DOWN moves the shared front menu");

    i18n_set_language(original);
    return TEST_PASSED;
}

static void router_release_src(InputRouter* r, InputSource src, int key)
{
    memset(r->released, 0, sizeof(r->released));
    r->released[src][key] = 1;
}

int test_team_selection_menu_flow_and_pad_conflict_guard(void)
{
    InputProfile saved = *input_profile_get_active();
    TeamSelectionState st;
    GameSetup setup;
    InputRouter router;
    unsigned int rng = 77u;
    memset(&setup, 0, sizeof(setup));
    input_router_init(&router);
    router.present[INPUT_SRC_KEYBOARD_1] = 1;
    router.present[INPUT_SRC_KEYBOARD_2] = 1;
    router.present[INPUT_SRC_GAMEPAD_0] = 1;
    router.last_active_source = INPUT_SRC_KEYBOARD_1;

    init_team_selection_state(&st, 4, QUICK_MATCH_NORMAL);

    // Back from MATCHUP returns to front menu
    KeyStates ks = release_key(0, KEY_1);
    ASSERT_EQ(
        MENU_STAGE_FRONT, (int)update_team_selection_menu(&st, &ks, NULL, &router, &setup, &rng),
        "KEY_1 on MATCHUP returns to front"
    );

    // Pick Team 1 = 1, jump focus to Team 2, pick Team 2 = 2, cycle innings 2 -> 4 (8 half-innings), advance to Side
    // Select
    ks = release_key(0, KEY_DOWN);
    update_team_selection_menu(&st, &ks, NULL, &router, &setup, &rng);
    ASSERT_EQ(1, st.team1, "DOWN on Team 1 moves to club 1");

    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &router, &setup, &rng);
    ASSERT_EQ(MATCHUP_FOCUS_TEAM_2, (int)st.focus, "KEY_2 on Team 1 moves focus to Team 2");

    ks = release_key(0, KEY_DOWN);
    update_team_selection_menu(&st, &ks, NULL, &router, &setup, &rng);
    ASSERT_EQ(2, st.team2, "DOWN on Team 2 moves to club 2");

    // Enter on Team 2 focuses the bottom Rules bar (keyboard-only players can change innings with Left/Right)
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &router, &setup, &rng);
    ASSERT_EQ(MATCHUP_FOCUS_RULES, (int)st.focus, "KEY_2 on Team 2 moves focus to Rules bar");

    ks = release_key(0, KEY_RIGHT); // 2 -> 4 innings via arrow key on Rules bar
    update_team_selection_menu(&st, &ks, NULL, &router, &setup, &rng);
    ASSERT_EQ(4, st.innings, "RIGHT on Rules bar cycles innings from 2 to 4");

    // Symmetric Back from Rules -> Team 2, then Enter -> Rules -> Enter -> Side Select
    ks = release_key(0, KEY_1);
    update_team_selection_menu(&st, &ks, NULL, &router, &setup, &rng);
    ASSERT_EQ(MATCHUP_FOCUS_TEAM_2, (int)st.focus, "KEY_1 on Rules steps back to Team 2");
    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &router, &setup, &rng);
    ASSERT_EQ(MATCHUP_FOCUS_RULES, (int)st.focus, "KEY_2 returns to Rules bar");

    ks = release_key(0, KEY_2);
    update_team_selection_menu(&st, &ks, NULL, &router, &setup, &rng);
    ASSERT_EQ(TEAM_SELECTION_STAGE_SIDE_SELECT, (int)st.state, "KEY_2 on Rules bar enters Side Select");

    // Tick once with empty edges to initialize pre-slotting (Keyboard 1 -> Left / Team 1)
    KeyStates empty = {0};
    memset(router.released, 0, sizeof(router.released));
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(SIDE_SELECT_LEFT, (int)st.source_side[INPUT_SRC_KEYBOARD_1], "navigating Keyboard 1 pre-slots on Team 1");
    ASSERT_EQ(SIDE_SELECT_CENTER, (int)st.source_side[INPUT_SRC_GAMEPAD_0], "Gamepad 0 starts unassigned in center");

    // Conflict guard: Gamepad 0 pressing LEFT is blocked because Keyboard 1 already holds Team 1
    router_release_src(&router, INPUT_SRC_GAMEPAD_0, KEY_LEFT);
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(SIDE_SELECT_CENTER, (int)st.source_side[INPUT_SRC_GAMEPAD_0], "Gamepad 0 cannot steal occupied Team 1");

    // Mixed-device 2P: Gamepad 0 presses RIGHT -> claims Team 2 while Keyboard 1 holds Team 1!
    router_release_src(&router, INPUT_SRC_GAMEPAD_0, KEY_RIGHT);
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(SIDE_SELECT_RIGHT, (int)st.source_side[INPUT_SRC_GAMEPAD_0], "Gamepad 0 claims Team 2");

    // Pause steps back to Matchup, as on every menu, and Action 1 there comes straight back to the claims.
    memset(router.released, 0, sizeof(router.released));
    KeyStates pause = release_key(0, KEY_HOME);
    update_team_selection_menu(&st, &pause, NULL, &router, &setup, &rng);
    ASSERT_EQ(TEAM_SELECTION_STAGE_MATCHUP, (int)st.state, "Pause steps back from Side Select to Matchup");
    st.state = TEAM_SELECTION_STAGE_SIDE_SELECT;
    ASSERT_EQ(SIDE_SELECT_RIGHT, (int)st.source_side[INPUT_SRC_GAMEPAD_0], "stepping back keeps the claims");

    // Confirm -> BATTING_ORDER_1 with Keyboard 1 on Pad 0 (Team 1) and Gamepad 0 on Pad 1 (Team 2)
    router_release_src(&router, INPUT_SRC_KEYBOARD_1, KEY_2);
    MenuStage next = update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)next, "confirming Side Select advances to BATTING_ORDER_1");
    ASSERT_EQ(1, setup.team1, "GameSetup records team1");
    ASSERT_EQ(2, setup.team2, "GameSetup records team2");
    ASSERT_EQ(CONTROL_PLAYER_1, (int)setup.team1_control, "Team 1 controlled by P1");
    ASSERT_EQ(CONTROL_PLAYER_2, (int)setup.team2_control, "Team 2 controlled by P2");
    ASSERT_EQ(8, setup.half_innings_in_period, "GameSetup converts 4 innings to 8 half-innings");
    ASSERT_EQ(1, router.routing_active, "InputRouter activated match routing");
    ASSERT_EQ(INPUT_SRC_KEYBOARD_1, (int)router.pad_source[0], "Pad 0 routed to Keyboard 1");
    ASSERT_EQ(INPUT_SRC_GAMEPAD_0, (int)router.pad_source[1], "Pad 1 routed to Gamepad 0");

    // Solo human on Team 2 gets CONTROL_PLAYER_1 (Pad 0) and Team 1 becomes AI; sliding all to center -> AI vs AI
    router_release_src(&router, INPUT_SRC_KEYBOARD_1, KEY_RIGHT); // KB1 Left -> Center
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    router_release_src(&router, INPUT_SRC_GAMEPAD_0, KEY_2); // confirm with only GP0 on Right
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(CONTROL_AI, (int)setup.team1_control, "unclaimed Team 1 defaults to AI");
    ASSERT_EQ(CONTROL_PLAYER_1, (int)setup.team2_control, "solo human on Team 2 receives P1");
    ASSERT_EQ(INPUT_SRC_GAMEPAD_0, (int)router.pad_source[0], "solo Team 2 device routes to Pad 0");

    router_release_src(&router, INPUT_SRC_GAMEPAD_0, KEY_LEFT); // GP0 Right -> Center
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    router_release_src(&router, INPUT_SRC_KEYBOARD_1, KEY_2);
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(CONTROL_AI, (int)setup.team1_control, "all-center Side Select gives AI Team 1");
    ASSERT_EQ(CONTROL_AI, (int)setup.team2_control, "all-center Side Select gives AI Team 2");
    ASSERT_EQ(0, router.routing_active, "AI-vs-AI clears match routing so any device can pause");

    input_profile_set_active(&saved);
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
    //   - Season match -> SEASON
    //   - Team 2 with human Team 1 -> BATTING_ORDER_1
    //   - Team 2 with AI Team 1 in a Season -> SEASON (skips AI auto-advance loop)
    //   - Inter-period on Team 1 -> stays on BATTING_ORDER_1 (cannot back out of an active match)
    ks = release_key(0, KEY_1);
    ASSERT_EQ(
        MENU_STAGE_TEAM_SELECTION,
        (int)update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 0, &setup),
        "KEY_1 in pre-match single batting order returns to team selection"
    );
    ASSERT_EQ(
        MENU_STAGE_SEASON,
        (int)update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_1, MENU_ENTRY_NORMAL, 1, &setup),
        "KEY_1 in pre-match season batting order returns to season menu"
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
        MENU_STAGE_SEASON,
        (int)update_batting_order_menu(&bo, &ks, NULL, MENU_STAGE_BATTING_ORDER_2, MENU_ENTRY_NORMAL, 1, &setup),
        "KEY_1 on team 2 with AI team 1 in Season returns directly to season menu"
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

    // End-to-end update_main_menu round-trip: Season (user as team 2) -> auto-advance to BATTING_ORDER_2 -> KEY_1 ->
    // SEASON
    {
        TeamData* orig_td = NULL;
        int orig_nt = 0;
        swap_to_real_catalog(ctx->state, &orig_td, &orig_nt);

        MenuData md;
        MenuInfo mi = {.mode = MENU_ENTRY_NORMAL};
        unsigned int rng = 99u;
        memset(&md, 0, sizeof(md));
        ctx->state->change_screen = 0;
        SeasonConfig cfg = {
            .has_regular_season = 0,
            .rounds_multiplier = 1,
            .playoff_teams = 2,
            .wins_to_advance = 1,
            .innings_per_period = 2
        };
        int t_ids[2] = {0, 1};
        ctx->state->season = season_create(&cfg, ctx->state->team_data, ctx->state->num_teams, t_ids, 2, 1, &rng);
        ASSERT_NOT_NULL(ctx->state->season, "season created for batting-order back test");
        // Ensure user (club 1) is club_b so Team 1 is AI and auto-advances to BATTING_ORDER_2.
        ctx->state->season->series[SEASON_SERIES_FINAL].club_a = 0;
        ctx->state->season->series[SEASON_SERIES_FINAL].club_b = 1;
        init_season_menu(&md.season_menu, &ctx->state->catalog);
        open_season_hub(&md.season_menu, ctx->state->season);
        md.stage = MENU_STAGE_SEASON;

        ks = release_key(0, KEY_2); // Play Match -> enters BATTING_ORDER_1 (AI team 0)
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)md.stage, "Season Play Match opens BATTING_ORDER_1");
        ks = empty; // AI team 0 auto-advances to BATTING_ORDER_2 (human team 1)
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_BATTING_ORDER_2, (int)md.stage, "AI team 1 auto-advances to BATTING_ORDER_2");
        ASSERT_EQ(1, md.batting_order.can_go_back, "pre-match season BATTING_ORDER_2 advertises back");

        ks = release_key(0, KEY_1); // Back -> returns cleanly to Season Hub
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_SEASON, (int)md.stage, "KEY_1 from Season BATTING_ORDER_2 returns to Season menu");
        ASSERT_EQ(SEASON_SCREEN_HUB, (int)md.season_menu.screen, "Season menu resumes on Hub");
        ASSERT(ctx->state->catalog.teams != ctx->state->season->clubs, "the catalog is never the season's snapshot");

        season_destroy(ctx->state->season);
        ctx->state->season = NULL;
        restore_synth_catalog(ctx->state, orig_td, orig_nt);
    }

    // End-to-end 2P single match: BATTING_ORDER_1 swap -> BATTING_ORDER_2 -> Pad 1 KEY_1 preserves swap -> Pad 0 KEY_1
    // returns to TEAM_SELECTION_STAGE_SIDE_SELECT
    {
        MenuData md;
        MenuInfo mi = {.mode = MENU_ENTRY_NORMAL};
        unsigned int rng = 101u;
        memset(&md, 0, sizeof(md));
        ctx->state->change_screen = 0;
        ctx->state->season_fixture = (SeasonFixture){0};
        init_team_selection_state(&md.team_selection, 4, QUICK_MATCH_NORMAL);
        md.team_selection.state = TEAM_SELECTION_STAGE_SIDE_SELECT;
        md.team_selection.side_initialized = 1;
        md.team_selection.source_side[INPUT_SRC_KEYBOARD_1] = SIDE_SELECT_LEFT;
        md.team_selection.source_side[INPUT_SRC_KEYBOARD_2] = SIDE_SELECT_RIGHT;
        md.team_selection.team1 = 0;
        md.team_selection.team2 = 1;
        md.stage = MENU_STAGE_TEAM_SELECTION;

        ks = release_key(0, KEY_2); // Confirm Side Select -> BATTING_ORDER_1
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)md.stage, "Side Select confirm enters BATTING_ORDER_1");
        ASSERT_EQ(1, md.batting_order.can_go_back, "pre-match BATTING_ORDER_1 advertises back");

        // Swap slot 0 and slot 1, then Continue to BATTING_ORDER_2
        ks = release_key(0, KEY_DOWN);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ks = release_key(0, KEY_2);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ks = release_key(0, KEY_DOWN);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ks = release_key(0, KEY_2);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ks = release_key(0, KEY_UP);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ks = release_key(0, KEY_UP);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ks = release_key(0, KEY_2);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_BATTING_ORDER_2, (int)md.stage, "Team 1 Continue enters BATTING_ORDER_2");

        // Pad 1 presses KEY_1 -> returns to Team 1 with swap preserved
        ks = release_key(1, KEY_1);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)md.stage, "Pad 1 KEY_1 returns to Team 1 batting order");
        ASSERT_EQ(1, md.batting_order.batting_order[0], "Team 1 swapped slot 0 preserved on back");
        ASSERT_EQ(0, md.batting_order.batting_order[1], "Team 1 swapped slot 1 preserved on back");

        // Pad 0 presses KEY_1 -> returns to TEAM_SELECTION_STAGE_SIDE_SELECT
        ks = release_key(0, KEY_1);
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &rng);
        ASSERT_EQ(MENU_STAGE_TEAM_SELECTION, (int)md.stage, "Pad 0 KEY_1 returns to team selection");
        ASSERT_EQ(
            TEAM_SELECTION_STAGE_SIDE_SELECT, (int)md.team_selection.state,
            "returning to team selection restores Side Select stage"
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
    init_homerun_contest_state(&hr1, &ctx->state->team_data[0], 0, CONTROL_AI, 10);
    init_homerun_contest_state(&hr2, &ctx->state->team_data[1], 1, CONTROL_AI, 10);

    ASSERT_EQ(
        MENU_STAGE_HOMERUN_CONTEST_2,
        (int)update_homerun_contest_menu(&hr1, &empty, NULL, MENU_STAGE_HOMERUN_CONTEST_1, &setup),
        "AI team 1 contest setup advances to team 2"
    );
    ASSERT_EQ(
        MENU_STAGE_GO_TO_GAME,
        (int)update_homerun_contest_menu(&hr2, &empty, NULL, MENU_STAGE_HOMERUN_CONTEST_2, &setup),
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

    // 2. Game-over screen dismissal: normal -> FRONT, season -> SEASON, works from either pad
    KeyStates ks = release_key(1, KEY_2);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)update_game_over_menu(0, &ks, NULL), "normal game-over returns to front menu");
    ks = release_key(0, KEY_2);
    ASSERT_EQ(
        MENU_STAGE_SEASON, (int)update_game_over_menu(1, &ks, NULL),
        "a season fixture's game-over returns to its season"
    );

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
    unsigned int rng = 55u;
    memset(&setup, 0, sizeof(setup));
    init_team_selection_state(&st, 8, QUICK_MATCH_NORMAL);

    // Move to Side Select with teams 5 and 7
    st.team1 = 5;
    st.team2 = 7;
    st.state = TEAM_SELECTION_STAGE_SIDE_SELECT;

    // Simultaneous KEY_1 (back) + KEY_2 (confirm) must give KEY_1 exclusive precedence and return to MATCHUP
    KeyStates both;
    memset(&both, 0, sizeof(both));
    both.released[0][KEY_1] = 1;
    both.released[0][KEY_2] = 1;
    MenuStage next = update_team_selection_menu(&st, &both, NULL, NULL, &setup, &rng);

    ASSERT_EQ(MENU_STAGE_TEAM_SELECTION, (int)next, "KEY_1 takes exclusive precedence over KEY_2 on Side Select");
    ASSERT_EQ(TEAM_SELECTION_STAGE_MATCHUP, (int)st.state, "returns cleanly to Matchup stage");
    ASSERT_EQ(5, st.team1, "team1 preserved on back");
    ASSERT_EQ(7, st.team2, "team2 preserved on back");

    return TEST_PASSED;
}

int test_season_menu_state_machines_and_safety(void)
{
    ScenarioContext* ctx = create_scenario();
    TeamData* orig_td = NULL;
    int orig_nt = 0;
    swap_to_real_catalog(ctx->state, &orig_td, &orig_nt);

    SeasonMenuState sm;
    SeasonMatchLaunch out;
    memset(&out, 0, sizeof(out));
    unsigned int seed = 0x123456u;
    KeyStates empty = {0};
    KeyStates confirm = release_key(0, KEY_2);
    KeyStates back = release_key(0, KEY_1);

    // Isolate save directory to temp HOME so tests never touch real user saves.
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_season_menu_home", 0755);
    setenv("HOME", "/tmp/pnb_test_season_menu_home", 1);

    // 1. SEASON_SCREEN_HUB with season == NULL falls back safely to ENTRY.
    ctx->state->season = NULL;
    init_season_menu(&sm, &ctx->state->catalog);
    sm.screen = SEASON_SCREEN_HUB;
    update_season_menu(&sm, &ctx->state->season, &ctx->state->catalog, &empty, NULL, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_ENTRY, (int)sm.screen, "hub with NULL season falls back safely to ENTRY");

    // 2. Create a 4-club Playoffs-only season through Setup -> Pick Clubs -> Hub, verify snapshot & tabs.
    // On Entry with no active season: index 0 = New Season -> Setup.
    update_season_menu(&sm, &ctx->state->season, &ctx->state->catalog, &confirm, NULL, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_SETUP, (int)sm.screen, "New Season enters Setup screen");
    ASSERT_EQ(SEASON_PRESET_BALANCED, (int)sm.setup_preset, "default preset is Balanced");

    // Switch to Playoffs preset (4 clubs, Bo1) via setup state and press Confirm -> enters Pick Clubs.
    sm.setup_preset = SEASON_PRESET_PLAYOFFS;
    sm.setup_config = season_config_for_preset(SEASON_PRESET_PLAYOFFS, ctx->state->num_teams);
    sm.setup_config.playoff_teams = 4;
    sm.setup_config.wins_to_advance = 1;
    sm.setup_user_club = 8; // Pataässät
    update_season_menu(&sm, &ctx->state->season, &ctx->state->catalog, &confirm, NULL, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_SETUP, (int)sm.screen, "confirming the club list moves focus on to Start");
    update_season_menu(&sm, &ctx->state->season, &ctx->state->catalog, &confirm, NULL, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_PICK_CLUBS, (int)sm.screen, "Playoffs-only Setup advances to Pick Clubs");
    ASSERT_EQ(1, sm.picked_clubs[8], "user club 8 pre-selected in Pick Clubs");

    // Confirm Pick Clubs -> launches Playoffs-only Season & opens Hub on Playoffs tab!
    update_season_menu(&sm, &ctx->state->season, &ctx->state->catalog, &confirm, NULL, &out, &seed);
    ASSERT_NOT_NULL(ctx->state->season, "Playoffs-only season created");
    ASSERT_EQ(4, ctx->state->season->num_clubs, "4 clubs snapshotted in Playoffs-only season");
    ASSERT_EQ(SEASON_SCREEN_HUB, (int)sm.screen, "successful Start enters Season Hub");
    ASSERT_EQ(SEASON_HUB_TAB_PLAYOFFS, (int)sm.hub_tab, "Playoffs-only Hub opens directly on Playoffs tab");

    // 3. Play user match via update_main_menu: verifies snapshot team swap -> Batting Order -> Back restores catalog!
    MenuData md;
    MenuInfo mi = {.mode = MENU_ENTRY_NORMAL};
    memset(&md, 0, sizeof(md));
    md.stage = MENU_STAGE_SEASON;
    md.season_menu = sm;
    ctx->state->screen = SCREEN_MAIN_MENU;
    ctx->state->change_screen = 0;

    KeyStates ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &seed);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)md.stage, "Play Match from Season Hub enters BATTING_ORDER_1");
    ASSERT(ctx->state->team_data == ctx->state->season->clubs, "a season match plays the season's snapshotted clubs");
    ASSERT_EQ(1, ctx->state->season_fixture.active, "launching from the Hub begins the fixture");
    ASSERT_EQ(4, ctx->state->num_teams, "active num_teams equals season club count (4)");

    // If user is Team 2 (club_b), Team 1 is AI and auto-advances to BATTING_ORDER_2 first.
    if (md.pending_game_setup.team1_control == CONTROL_AI) {
        ks = empty;
        update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &seed);
        ASSERT_EQ(MENU_STAGE_BATTING_ORDER_2, (int)md.stage, "AI Team 1 auto-advances to user's BATTING_ORDER_2");
    }

    // Backing out of the human's Batting Order screen returns to Season Hub; the catalog was never touched.
    ks = release_key(0, KEY_1);
    update_main_menu(ctx->state, &md, &mi, &ks, NULL, NULL, NULL, &seed);
    ASSERT_EQ(MENU_STAGE_SEASON, (int)md.stage, "Back from Batting Order returns to Season Hub");
    ASSERT_EQ(12, ctx->state->catalog.count, "the catalog keeps all 12 clubs throughout");
    ASSERT_EQ(0, ctx->state->season_fixture.active, "backing out before the first pitch abandons the fixture");

    // 4. Failed Load on empty slot 4 must stay on LOAD screen and preserve active season.
    Season* existing = ctx->state->season;
    sm = md.season_menu;
    sm.screen = SEASON_SCREEN_LOAD;
    sm.slot_pointer = 4;
    sm.save_slots[4].exists = 0;
    update_season_menu(&sm, &ctx->state->season, &ctx->state->catalog, &confirm, NULL, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_LOAD, (int)sm.screen, "failed load on empty slot stays on LOAD screen");
    ASSERT(ctx->state->season == existing, "failed load preserves existing active season");

    // 5. Save to slot 0, destroy active season, load from slot 0 -> restores cleanly!
    sm.screen = SEASON_SCREEN_SAVE;
    sm.slot_pointer = 0;
    update_season_menu(&sm, &ctx->state->season, &ctx->state->catalog, &confirm, NULL, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_HUB, (int)sm.screen, "saving to slot 0 returns to Season Hub");
    ASSERT_EQ(0, sm.save_failed, "save succeeded");

    season_destroy(ctx->state->season);
    ctx->state->season = NULL;
    init_season_menu(&sm, &ctx->state->catalog);
    sm.screen = SEASON_SCREEN_LOAD;
    sm.slot_pointer = 0;
    sm.save_slots[0].exists = 1;
    update_season_menu(&sm, &ctx->state->season, &ctx->state->catalog, &confirm, NULL, &out, &seed);
    ASSERT_NOT_NULL(ctx->state->season, "loading slot 0 restores season");
    ASSERT_EQ(SEASON_SCREEN_HUB, (int)sm.screen, "loading slot 0 opens Season Hub");

    // 6. KEY_1 on Season Hub returns to Front Menu.
    ASSERT_EQ(
        MENU_STAGE_FRONT,
        (int)update_season_menu(&sm, &ctx->state->season, &ctx->state->catalog, &back, NULL, &out, &seed),
        "KEY_1 on Season Hub returns to Front menu"
    );

    if (prev_home) setenv("HOME", prev_home, 1);
    season_destroy(ctx->state->season);
    ctx->state->season = NULL;
    restore_synth_catalog(ctx->state, orig_td, orig_nt);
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
    init_homerun_contest_state(&hr, &ctx->state->team_data[0], 0, CONTROL_AI, 6); // 3 pairs (extra contest round)
    ASSERT_EQ(
        MENU_STAGE_HOMERUN_CONTEST_2,
        (int)update_homerun_contest_menu(&hr, &empty, NULL, MENU_STAGE_HOMERUN_CONTEST_1, &setup),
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
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, NULL, NULL, &rng);
    ASSERT_EQ(
        MENU_STAGE_PERIOD_SUMMARY, (int)menu_data.stage,
        "stale KEY_2 release on transition tick must not dismiss period summary unseen"
    );
    ASSERT_EQ(0, ks.released[0][KEY_2], "transition tick clears released keys");

    // Tick 2: deliberate KEY_2 release dismisses PERIOD_SUMMARY -> BATTING_ORDER_1
    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, NULL, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)menu_data.stage, "period summary advances to BATTING_ORDER_1");
    for (int i = 0; i < 12; i++) {
        ASSERT_EQ(custom_t1[i], menu_data.batting_order.batting_order[i], "Team 1 custom Period 1 order preserved");
    }

    // Tick 3: Pad 0 presses Continue (pointer == 0) -> BATTING_ORDER_2
    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, NULL, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_2, (int)menu_data.stage, "Team 1 Continue advances to BATTING_ORDER_2");
    for (int i = 0; i < 12; i++) {
        ASSERT_EQ(custom_t2[i], menu_data.batting_order.batting_order[i], "Team 2 custom Period 1 order preserved");
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_game_over_resets_menu_mode_for_second_match_and_season(void)
{
    ScenarioContext* ctx = create_scenario();
    MenuData menu_data;
    MenuInfo menu_info;
    unsigned int rng = 1234u;

    // 1. Quick Match GAME_OVER exit resets menuInfo.mode to MENU_ENTRY_NORMAL so Match #2 runs Hutunkeitto.
    memset(&menu_data, 0, sizeof(menu_data));
    menu_info.mode = MENU_ENTRY_GAME_OVER;
    ctx->state->change_screen = 1;
    ctx->state->season_fixture = (SeasonFixture){0};
    ctx->state->game_conclusion->winner = 0;

    KeyStates ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, NULL, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_GAME_OVER, (int)menu_data.stage, "frame 0 of GAME_OVER must not dismiss unseen");

    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, NULL, NULL, &rng);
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

    // 2. Season Final GAME_OVER records result + stats, finishes season, and opens Podium!
    TeamData* orig_td = NULL;
    int orig_nt = 0;
    swap_to_real_catalog(ctx->state, &orig_td, &orig_nt);

    SeasonConfig cfg = {
        .has_regular_season = 0,
        .rounds_multiplier = 1,
        .playoff_teams = 2,
        .wins_to_advance = 1,
        .innings_per_period = 2
    };
    int picked[2] = {0, 8};
    ctx->state->season = season_create(&cfg, ctx->state->team_data, ctx->state->num_teams, picked, 2, 0, &rng);
    ASSERT_NOT_NULL(ctx->state->season, "2-club Playoffs final created");
    SeasonScheduledSlot slot;
    ASSERT_EQ(1, season_find_user_match_today(ctx->state->season, &slot), "found user final slot");
    begin_season_fixture(ctx->state, &slot);
    ASSERT(ctx->state->team_data == ctx->state->season->clubs, "the fixture plays the season's snapshotted clubs");
    ASSERT_EQ(1, ctx->state->season_fixture.active, "the session knows the match is a season fixture");
    ctx->state->rules->scoreboard.teams[0].value = 1;
    ctx->state->rules->scoreboard.teams[1].value = 2;
    ctx->state->rules->scoreboard.teams[0].control = CONTROL_PLAYER_1;
    ctx->state->rules->scoreboard.teams[1].control = CONTROL_AI;

    memset(ctx->state->game_conclusion, 0, sizeof(GameConclusion));
    ctx->state->game_conclusion->winner = 0;
    ctx->state->game_conclusion->final_period = 1;
    ctx->state->game_conclusion->period0_runs[0] = 4;
    ctx->state->game_conclusion->period0_runs[1] = 1;
    ctx->state->game_conclusion->period1_runs[0] = 3;
    ctx->state->game_conclusion->period1_runs[1] = 2;
    ctx->state->game_conclusion->player_stats.kunnarit[0][2] = 1;
    ctx->state->game_conclusion->player_stats.tavalliset[0][2] = 3;
    ctx->state->game_conclusion->player_stats.tuodut[0][0] = 2;

    memset(&menu_data, 0, sizeof(menu_data));
    menu_data.pending_game_setup.plays_first = 1;
    menu_info.mode = MENU_ENTRY_GAME_OVER;
    ctx->state->change_screen = 1;

    ks = (KeyStates){0};
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, NULL, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_GAME_OVER, (int)menu_data.stage, "Season GAME_OVER entered");

    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, NULL, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_SEASON, (int)menu_data.stage, "Season GAME_OVER exits to Season menu");
    ASSERT_EQ(MENU_ENTRY_NORMAL, (int)menu_info.mode, "exiting Season GAME_OVER resets menuInfo.mode");
    ASSERT_EQ(0, menu_data.pending_game_setup.plays_first, "stale plays_first cleared");
    ASSERT_EQ(12, ctx->state->catalog.count, "the catalog is untouched by the season's game");
    ASSERT_EQ(1, season_is_finished(ctx->state->season), "Final conclusion finished the season");
    ASSERT_EQ(SEASON_SCREEN_PODIUM, (int)menu_data.season_menu.screen, "finished season opens Medal Podium");
    ASSERT_EQ(0, ctx->state->season_fixture.active, "the fixture ends with its match");
    ASSERT_EQ(slot.club_a, ctx->state->season->gold_club, "Gold medalist matches Final winner");
    ASSERT_EQ(1, ctx->state->season->stats[slot.club_a][2].kunnarit, "real match kunnari recorded in season stats");
    ASSERT_EQ(
        3, ctx->state->season->stats[slot.club_a][2].tavalliset, "real match tavalliset recorded in season stats"
    );
    ASSERT_EQ(2, ctx->state->season->stats[slot.club_a][0].tuodut, "real match tuodut recorded in season stats");

    season_destroy(ctx->state->season);
    ctx->state->season = NULL;
    restore_synth_catalog(ctx->state, orig_td, orig_nt);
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
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, NULL, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_HUTUNKEITTO, (int)menu_data.stage, "the super inning's batting orders lead to the choice");
    const HutunkeittoState* hk = &menu_data.hutunkeitto;
    ASSERT_EQ(HUTUNKEITTO_CHOICE, hk->phase, "no new toss: the super inning opens at the choice");
    ASSERT_EQ(0, hk->toss_held, "no bat is gripped before a super inning");
    ASSERT_EQ(1, hk->chooser, "the opening toss's winner chooses");

    // The loser's pad cannot choose; the winner's can.
    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, NULL, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_HUTUNKEITTO, (int)menu_data.stage, "the toss's loser cannot make the choice");
    ks = release_key(1, KEY_RIGHT);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, NULL, NULL, &rng);
    ASSERT_EQ(1, menu_data.hutunkeitto.pointer, "the winner moves the choice");
    ks = release_key(1, KEY_2);
    update_main_menu(ctx->state, &menu_data, &menu_info, &ks, NULL, NULL, NULL, &rng);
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

    InputRouter router;
    input_router_init(&router);
    router.present[INPUT_SRC_TOUCH] = 1;
    router.last_active_source = INPUT_SRC_TOUCH;

    TeamSelectionState st;
    GameSetup setup;
    unsigned int rng = 33u;
    KeyStates empty = {0};
    memset(&setup, 0, sizeof(setup));
    init_team_selection_state(&st, 4, QUICK_MATCH_NORMAL);
    st.state = TEAM_SELECTION_STAGE_SIDE_SELECT;

    // On touch-only mobile, Touch pre-slots onto Team 1 (Left); Team 2 defaults to AI
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(SIDE_SELECT_LEFT, (int)st.source_side[INPUT_SRC_TOUCH], "touch-only mobile pre-slots Touch on Team 1");

    // Hot-plug a Bluetooth gamepad mid-screen -> it appears and can claim Team 2!
    router.present[INPUT_SRC_GAMEPAD_0] = 1;
    router_release_src(&router, INPUT_SRC_GAMEPAD_0, KEY_RIGHT);
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(SIDE_SELECT_RIGHT, (int)st.source_side[INPUT_SRC_GAMEPAD_0], "hot-plugged gamepad claims Team 2");

    // Hot-unplug that gamepad -> Team 2 cleanly releases back to AI
    router.present[INPUT_SRC_GAMEPAD_0] = 0;
    router_release_src(&router, INPUT_SRC_TOUCH, KEY_2);
    MenuStage next = update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)next, "confirming after gamepad unplug advances cleanly");
    ASSERT_EQ(CONTROL_PLAYER_1, (int)setup.team1_control, "Team 1 stays P1 (Touch)");
    ASSERT_EQ(CONTROL_AI, (int)setup.team2_control, "unplugged gamepad releases Team 2 back to AI");

    // Single-device touch player can slide Touch to Team 2 (Left -> Center -> Right) and play Team 2 as P1
    st.state = TEAM_SELECTION_STAGE_SIDE_SELECT;
    router_release_src(&router, INPUT_SRC_TOUCH, KEY_RIGHT);
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(SIDE_SELECT_CENTER, (int)st.source_side[INPUT_SRC_TOUCH], "first RIGHT slides Touch to Center");
    router_release_src(&router, INPUT_SRC_TOUCH, KEY_RIGHT);
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(SIDE_SELECT_RIGHT, (int)st.source_side[INPUT_SRC_TOUCH], "second RIGHT slides Touch to Team 2");
    router_release_src(&router, INPUT_SRC_TOUCH, KEY_2);
    update_team_selection_menu(&st, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(CONTROL_AI, (int)setup.team1_control, "Team 1 becomes AI");
    ASSERT_EQ(CONTROL_PLAYER_1, (int)setup.team2_control, "Team 2 gets P1 when solo Touch picks Team 2");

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

    // 1. Front menu: mouse hover only moves focus when moved=1; click activates Quick Match, Contest, and Language
    {
        Language orig_lang = i18n_get_language();
        i18n_set_language(LANG_FI);

        FrontMenuState fm;
        init_front_menu_state(&fm);

        // Stationary mouse over Season (index 1: y = 286 + 80 + 33 = 399) must not steal focus when moved=0
        PointerState hover_idle = {.active = 1, .kind = POINTER_KIND_MOUSE, .x = 960.0f, .y = 399.0f, .moved = 0};
        update_front_menu(&fm, &empty, &hover_idle);
        ASSERT_EQ(0, fm.pointer, "stationary mouse does not hijack front menu cursor");

        // Moving mouse over Season updates focus to 1
        PointerState hover_move = {.active = 1, .kind = POINTER_KIND_MOUSE, .x = 960.0f, .y = 399.0f, .moved = 1};
        update_front_menu(&fm, &empty, &hover_move);
        ASSERT_EQ(1, fm.pointer, "moving mouse hovers Season button");

        // Clicking Language (index 6 -> 2x2 utility row 1, col 0: x = 700..952, y = 710..770) toggles FI -> EN
        PointerState click_lang = make_click(820.0f, 740.0f, POINTER_KIND_TOUCH);
        ASSERT_EQ(MENU_STAGE_FRONT, (int)update_front_menu(&fm, &empty, &click_lang), "Language click stays on front");
        ASSERT_EQ(LANG_EN, (int)i18n_get_language(), "clicking Language toggles locale");

        // Clicking Quick Match (index 0 -> y = 286 + 33 = 319) enters Team Selection
        PointerState click_play = make_click(960.0f, 319.0f, POINTER_KIND_TOUCH);
        ASSERT_EQ(
            MENU_STAGE_TEAM_SELECTION, (int)update_front_menu(&fm, &empty, &click_play),
            "clicking Quick Match enters team selection"
        );

        i18n_set_language(orig_lang);
    }

    // 2. Matchup & Side Select with 12 clubs: wheel scroll reveals club #11, click selects it, Choose Sides -> Back
    {
        TeamSelectionState ts;
        GameSetup setup;
        unsigned int rng = 11u;
        memset(&setup, 0, sizeof(setup));
        init_team_selection_state(&ts, 12, QUICK_MATCH_NORMAL);

        // Scroll down to bottom of Team 1's 12-club list (viewport x=96..880, y=216..592)
        PointerState wheel = {.active = 1, .kind = POINTER_KIND_MOUSE, .x = 400.0f, .y = 380.0f, .scroll_y = 600.0f};
        update_team_selection_menu(&ts, &empty, &wheel, NULL, &setup, &rng);
        ASSERT(ts.scroll1.scroll_y > 200.0f, "wheel scrolls Team 1 12-club list");

        // Click bottom visible row (club index 11: viewport bottom = 216 + 354 = 570, row center ~ 543)
        PointerState click_last = make_click(400.0f, 543.0f, POINTER_KIND_TOUCH);
        update_team_selection_menu(&ts, &empty, &click_last, NULL, &setup, &rng);
        ASSERT_EQ(
            TEAM_SELECTION_STAGE_MATCHUP, (int)ts.state, "clicking Team 1 selects inline without leaving Matchup"
        );
        ASSERT_EQ(11, ts.team1, "clicked scrolled row selects exact club index 11");

        // Click Choose Sides CTA (x=1424..1824, y=822..888) -> Side Select
        PointerState click_next = make_click(1620.0f, 855.0f, POINTER_KIND_TOUCH);
        update_team_selection_menu(&ts, &empty, &click_next, NULL, &setup, &rng);
        ASSERT_EQ(TEAM_SELECTION_STAGE_SIDE_SELECT, (int)ts.state, "Choose Sides CTA enters Side Select");

        // Click Back button -> returns to MATCHUP, then Back again -> returns to FRONT
        UiRect back = ui_back_button_rect();
        PointerState click_back = make_click(back.x + back.w * 0.5f, back.y + back.h * 0.5f, POINTER_KIND_TOUCH);
        update_team_selection_menu(&ts, &empty, &click_back, NULL, &setup, &rng);
        ASSERT_EQ(TEAM_SELECTION_STAGE_MATCHUP, (int)ts.state, "Back button returns from Side Select to Matchup");
        ASSERT_EQ(
            MENU_STAGE_FRONT, (int)update_team_selection_menu(&ts, &empty, &click_back, NULL, &setup, &rng),
            "Back button from Matchup returns to Front menu"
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

int test_standalone_homerun_contest_full_menu_and_match_flow(void)
{
    ScenarioContext* ctx = create_scenario();
    MenuData md;
    MenuInfo mi = {.mode = MENU_ENTRY_NORMAL};
    InputRouter router;
    KeyStates empty = {0};
    unsigned int rng = 2026u;

    memset(&md, 0, sizeof(md));
    input_router_init(&router);
    router.present[INPUT_SRC_KEYBOARD_1] = 1;
    router.last_active_source = INPUT_SRC_KEYBOARD_1;

    init_front_menu_state(&md.front_menu);
    md.stage = MENU_STAGE_FRONT;
    ctx->state->screen = SCREEN_MAIN_MENU;
    ctx->state->change_screen = 0;

    // 1. Front menu: DOWN twice to Home-Run Contest (index 2) -> Confirm opens Matchup in QUICK_MATCH_HOMERUN_CONTEST
    // mode
    KeyStates ks = release_key(0, KEY_DOWN);
    update_main_menu(ctx->state, &md, &mi, &ks, NULL, &router, NULL, &rng);
    ks = release_key(0, KEY_DOWN);
    update_main_menu(ctx->state, &md, &mi, &ks, NULL, &router, NULL, &rng);
    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &md, &mi, &ks, NULL, &router, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_TEAM_SELECTION, (int)md.stage, "Home-Run Contest enters Matchup screen");
    ASSERT_EQ(QUICK_MATCH_HOMERUN_CONTEST, (int)md.team_selection.match_kind, "Matchup set to Home-Run Contest");
    ASSERT_EQ(5, md.team_selection.contest_pairs, "default pairs is 5");

    // 2. Keyboard-only flow: Team 1 -> Team 2 -> Rules bar -> LEFT toggles pairs 5 -> 3 -> Enter enters Side Select
    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &md, &mi, &ks, NULL, &router, NULL, &rng); // focus -> Team 2
    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &md, &mi, &ks, NULL, &router, NULL, &rng); // focus -> Rules bar
    ASSERT_EQ(MATCHUP_FOCUS_RULES, (int)md.team_selection.focus, "KEY_2 on Team 2 focuses Contest Rules bar");
    ks = release_key(0, KEY_LEFT);
    update_main_menu(ctx->state, &md, &mi, &ks, NULL, &router, NULL, &rng);
    ASSERT_EQ(3, md.team_selection.contest_pairs, "LEFT on Rules bar toggles pairs to 3");
    ks = release_key(0, KEY_2);
    update_main_menu(ctx->state, &md, &mi, &ks, NULL, &router, NULL, &rng); // -> Side Select
    ASSERT_EQ(TEAM_SELECTION_STAGE_SIDE_SELECT, (int)md.team_selection.state, "entered Side Select");

    // 3. Slide Keyboard 1 from Left -> Center so both teams are AI, then confirm
    update_main_menu(ctx->state, &md, &mi, &empty, NULL, &router, NULL, &rng); // init pre-slot
    router_release_src(&router, INPUT_SRC_KEYBOARD_1, KEY_RIGHT);
    update_main_menu(ctx->state, &md, &mi, &empty, NULL, &router, NULL, &rng);
    router_release_src(&router, INPUT_SRC_KEYBOARD_1, KEY_2);
    update_main_menu(ctx->state, &md, &mi, &empty, NULL, &router, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_HOMERUN_CONTEST_1, (int)md.stage, "Side Select advances to pair picker 1");
    ASSERT_EQ(6, md.homerun1.choice_count, "3 pairs = 6 picks per team");

    // 4. Both AI teams auto-pick pairs -> MUST enter opening HUTUNKEITTO (match start always runs hutunkeitto)
    update_main_menu(ctx->state, &md, &mi, &empty, NULL, &router, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_HOMERUN_CONTEST_2, (int)md.stage, "AI Team 1 auto-picks pairs");
    update_main_menu(ctx->state, &md, &mi, &empty, NULL, &router, NULL, &rng);
    ASSERT_EQ(MENU_STAGE_HUTUNKEITTO, (int)md.stage, "fresh standalone contest opens with Hutunkeitto");
    ASSERT_EQ(1, md.hutunkeitto.toss_held, "opening toss is held for standalone contest");

    // 5. Run Hutunkeitto until it launches SCREEN_GAME in standalone Home-Run Contest mode
    for (int tick = 0; tick < 600 && ctx->state->screen != SCREEN_GAME; tick++) {
        update_main_menu(ctx->state, &md, &mi, &empty, NULL, &router, NULL, &rng);
    }
    ASSERT_EQ(SCREEN_GAME, (int)ctx->state->screen, "Hutunkeitto launched standalone contest game");
    ASSERT_EQ(GAME_MODE_HOMERUN_CONTEST, (int)ctx->state->rules->scoreboard.mode, "Scoreboard records contest mode");
    ASSERT_EQ(4, ctx->state->rules->scoreboard.period, "standalone contest starts at period 4");
    ASSERT_EQ(0, ctx->state->rules->scoreboard.inning, "standalone contest starts at inning 0");
    ASSERT_EQ(3, ctx->state->rules->scoreboard.pair_count, "standalone contest uses 3 pairs");

    // 6. Verify referee advances through inning 1 (half-inning swap) without falsely triggering Period 0/1/2!
    reset_for_new_half_inning(ctx->state->match, ctx->state->field_positions, ctx->state->team_data, ctx->state->rules);
    ctx->state->rules->scoreboard.teams[0].runs = 2;
    ctx->state->rules->scoreboard.teams[1].runs = 0;
    ctx->state->rules->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
    ctx->state->rules->referee.end_of_inning_timer = 199;
    simulate_frames(ctx, 2);
    ASSERT_EQ(4, ctx->state->rules->scoreboard.period, "after first half-inning, period stays 4 (never Period 1)");
    ASSERT_EQ(1, ctx->state->rules->scoreboard.inning, "inning advances to 1 for second team's turn");

    // 7. Complete second half-inning with non-tied runs -> GAME_OVER with standalone_contest == 1
    ctx->state->rules->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
    ctx->state->rules->referee.end_of_inning_timer = 199;
    simulate_frames(ctx, 2);
    ASSERT_EQ(SCREEN_MAIN_MENU, (int)ctx->state->screen, "non-tied Round 1 returns to main menu for Game Over");
    ASSERT_EQ(0, ctx->state->game_conclusion->winner, "GameConclusion records Team 1 as winner");
    ASSERT_EQ(1, ctx->state->game_conclusion->standalone_contest, "GameConclusion marks standalone contest");
    ASSERT_EQ(2, ctx->state->game_conclusion->period3_runs[0], "GameConclusion records contest runs");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_controls_menu_rebinding_conflict_swap_and_reset(void)
{
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_controls_menu_home", 0755);
    setenv("HOME", "/tmp/pnb_test_controls_menu_home", 1);

    KeyBindings orig = *key_config_get_active();
    KeyBindings defaults;
    key_config_set_defaults(&defaults);
    key_config_set_active(&defaults);

    ControlsMenuState cm;
    init_controls_menu(&cm);
    ASSERT_EQ(0, controls_menu_is_capturing(&cm), "not capturing initially");

    KeyStates empty = {0};
    KeyStates confirm = release_key(0, KEY_2);
    RawInputState raw;
    raw_input_clear(&raw);

    // Walk focus from Keyboard 1's Up row down to its Action row, as a player would, and start rebinding.
    KeyStates down = release_key(0, KEY_DOWN);
    for (int i = 0; i < KEY_BIND_P1_ACTION; i++) {
        update_controls_menu(&cm, &down, NULL, &raw);
    }
    update_controls_menu(&cm, &confirm, NULL, &raw);
    ASSERT_EQ(1, controls_menu_is_capturing(&cm), "confirming slot enters listening state");
    ASSERT_EQ(KEY_BIND_P1_ACTION, cm.rebinding_slot, "listening on P1 action");

    // A gamepad cannot type a key, so its Action 2 must close the listening row it may have opened.
    KeyStates pad_back = release_key(1, KEY_1);
    update_controls_menu(&cm, &pad_back, NULL, &raw);
    ASSERT_EQ(0, controls_menu_is_capturing(&cm), "a pad's Action 2 cancels listening");
    update_controls_menu(&cm, &confirm, NULL, &raw);
    ASSERT_EQ(KEY_BIND_P1_ACTION, cm.rebinding_slot, "focus stayed on P1 action, listening again");

    // Pressing Escape while listening on non-pause slot cancels cleanly without mutating bindings.
    raw_input_push_key(&raw, PHYS_KEY_ESCAPE);
    update_controls_menu(&cm, &empty, NULL, &raw);
    ASSERT_EQ(0, controls_menu_is_capturing(&cm), "Escape cancels listening");
    ASSERT_EQ(PHYS_KEY_ENTER, key_config_get_active()->pads[0].action, "P1 action unchanged after cancel");

    // Start listening again and press Space (currently bound to P2 action) -> swaps!
    raw_input_clear(&raw);
    update_controls_menu(&cm, &confirm, NULL, &raw);
    raw_input_push_key(&raw, PHYS_KEY_SPACE);
    update_controls_menu(&cm, &empty, NULL, &raw);
    ASSERT_EQ(0, controls_menu_is_capturing(&cm), "key capture finishes listening");
    ASSERT_EQ(PHYS_KEY_SPACE, key_config_get_active()->pads[0].action, "P1 action rebound to Space");
    ASSERT_EQ(PHYS_KEY_ENTER, key_config_get_active()->pads[1].action, "P2 action auto-swapped to Enter");

    // Click Reset Defaults in the keyboard tab's bottom card (1472..1800, 842..908) -> restores built-in defaults.
    PointerState click_reset = make_click(1636.0f, 875.0f, POINTER_KIND_MOUSE);
    raw_input_clear(&raw);
    update_controls_menu(&cm, &empty, &click_reset, &raw);
    ASSERT_EQ(
        0, memcmp(&defaults, key_config_get_active(), sizeof(KeyBindings)),
        "Reset Defaults restores all built-in keybindings"
    );

    key_config_set_active(&orig);
    if (prev_home) setenv("HOME", prev_home, 1);
    return TEST_PASSED;
}

int test_clubs_editor_rename_kit_roster_clone_delete_reset(void)
{
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_clubs_editor_home", 0755);
    setenv("HOME", "/tmp/pnb_test_clubs_editor_home", 1);

    ScenarioContext* ctx = create_scenario();
    TeamData* orig_td = NULL;
    int orig_nt = 0;
    swap_to_real_catalog(ctx->state, &orig_td, &orig_nt);
    ASSERT_EQ(12, ctx->state->catalog.count, "starts with 12 default clubs");

    ClubsMenuState cm;
    init_clubs_menu(&cm, ctx->state->catalog.count);
    KeyStates empty = {0};
    RawInputState raw;
    raw_input_clear(&raw);

    // 1. Select club 8 (Pataässät), click Club Name field (x=680..1220, y=266..324), type Nordic text, commit with
    // Enter!
    cm.selected_club = 8;
    PointerState click_name = make_click(900.0f, 295.0f, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_name, &raw);
    ASSERT_EQ(1, clubs_menu_is_capturing(&cm), "clicking club name enters text-edit mode");

    raw_input_push_codepoint(&raw, '!');
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, NULL, &raw);
    raw_input_clear(&raw);
    raw_input_push_key(&raw, PHYS_KEY_ENTER);
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, NULL, &raw);
    ASSERT_EQ(0, clubs_menu_is_capturing(&cm), "Enter commits club rename");
    ASSERT_STR_EQ("Pataässät!", ctx->state->catalog.teams[8].name, "renamed club preserves Nordic UTF-8");

    // A gamepad cannot type, so its Action 2 must close a name field it opened, leaving the name as it was.
    KeyStates confirm = release_key(0, KEY_2);
    KeyStates pad_back = release_key(1, KEY_1);
    raw_input_clear(&raw);
    update_clubs_menu(&cm, &ctx->state->catalog, &confirm, NULL, &raw);
    ASSERT_EQ(1, clubs_menu_is_capturing(&cm), "the click left focus on the name field; Action 1 reopens it");
    update_clubs_menu(&cm, &ctx->state->catalog, &pad_back, NULL, &raw);
    ASSERT_EQ(0, clubs_menu_is_capturing(&cm), "a pad's Action 2 closes the name field");
    ASSERT_STR_EQ("Pataässät!", ctx->state->catalog.teams[8].name, "cancelling keeps the name");

    // 2. Click Wide Stripe pattern pill (idx=3: x=680 + 3*172 = 1196..1356, y=390..440) and swatch #4 (Crimson Red).
    PointerState click_pat = make_click(1260.0f, 415.0f, POINTER_KIND_MOUSE);
    raw_input_clear(&raw);
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_pat, &raw);
    ASSERT_EQ(
        KIT_PATTERN_WIDE_STRIPE, (int)ctx->state->catalog.teams[8].kit.pattern, "pattern pill updates kit pattern"
    );

    // Swatch 4 (row 0, col 4): x = 680 + 4*114 = 1136..1234, y = 696..764
    PointerState click_swatch = make_click(1180.0f, 730.0f, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_swatch, &raw);
    ASSERT_EQ(212, (int)ctx->state->catalog.teams[8].kit.jersey.r, "swatch click updates jersey R to Crimson");

    // 3. Switch to Roster tab (tab 1: x ~ 1540, y = 161), set player 0 speed to 5 and move player 0 down to slot 1.
    PointerState click_roster = make_click(1540.0f, 161.0f, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_roster, &raw);
    ASSERT_EQ(1, cm.active_tab, "switched to Roster tab");

    // Row 0 speed pip 5: r.x = 676, base_x = 676 + 448 = 1124, val 5 -> 1124 + 4*48 = 1316..1358, y = 270+9..303
    PointerState click_spd5 = make_click(1335.0f, 295.0f, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_spd5, &raw);
    ASSERT_EQ(5, ctx->state->catalog.teams[8].players[0].speed, "clicking speed pip 5 updates player 0 speed");

    char p0_before[64];
    snprintf(p0_before, sizeof(p0_before), "%s", ctx->state->catalog.teams[8].players[0].name);
    // Row 0 Move Down button: r.x + r.w - 52 = 676 + 1136 - 52 = 1760..1804, y = 277..314
    PointerState click_down = make_click(1780.0f, 295.0f, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_down, &raw);
    ASSERT_STR_EQ(p0_before, ctx->state->catalog.teams[8].players[1].name, "Move Down swaps player 0 into slot 1");

    // 4. Copy and Delete act on the chosen club, so they sit in its "Club & kit" tab beside its name.
    // Back to that tab (tab 0: x = 652..1238, y = 132..190), then Copy (x = 1252..1516, y = 266..324) -> 13 clubs.
    PointerState click_kit = make_click(900.0f, 161.0f, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_kit, &raw);
    ASSERT_EQ(0, cm.active_tab, "back on the Club & kit tab");
    PointerState click_copy = make_click(1384.0f, 295.0f, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_copy, &raw);
    ASSERT_EQ(13, ctx->state->catalog.count, "Copy club clones the chosen club to 13 total");
    ASSERT_EQ(12, cm.selected_club, "the copy is the chosen club");

    // 5. Two-click Delete safety (x = 1532..1796, y = 266..324): 1st click arms confirm, 2nd click deletes, and
    // focus leaves Delete so a third press cannot take the next club with it.
    PointerState click_del = make_click(1664.0f, 295.0f, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_del, &raw);
    ASSERT_EQ(1, cm.confirm_delete, "1st Delete click arms confirmation without deleting");
    ASSERT_EQ(13, ctx->state->catalog.count, "1st Delete click preserves club count");
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_del, &raw);
    ASSERT_EQ(0, cm.confirm_delete, "2nd Delete click clears confirmation");
    ASSERT_EQ(12, ctx->state->catalog.count, "2nd Delete click removes cloned club");

    // 6. Two-click Reset Defaults (x = 1496..1824, y = 36..98) restores original Pataässät name!
    PointerState click_reset = make_click(1660.0f, 67.0f, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_reset, &raw);
    ASSERT_EQ(1, cm.confirm_reset, "1st Reset click arms confirmation");
    update_clubs_menu(&cm, &ctx->state->catalog, &empty, &click_reset, &raw);
    ASSERT_EQ(0, cm.confirm_reset, "2nd Reset click completes restore");
    ASSERT_STR_EQ("Pataässät", ctx->state->catalog.teams[8].name, "Reset Defaults restores shipped club name");

    restore_synth_catalog(ctx->state, orig_td, orig_nt);
    cleanup_scenario(ctx);
    if (prev_home) setenv("HOME", prev_home, 1);
    return TEST_PASSED;
}

int test_multi_controller_routing_kb_gamepad_and_pointer_together(void)
{
    ScenarioContext* ctx = create_scenario();
    InputRouter router;
    input_router_init(&router);

    // Simulate Keyboard 1 + Keyboard 2 + Gamepad 0 all connected simultaneously via InputSourceFrame.
    InputSourceFrame frame;
    memset(&frame, 0, sizeof(frame));
    frame.present[INPUT_SRC_KEYBOARD_1] = 1;
    frame.present[INPUT_SRC_KEYBOARD_2] = 1;
    frame.present[INPUT_SRC_GAMEPAD_0] = 1;

    KeyStates routed_ks;
    memset(&routed_ks, 0, sizeof(routed_ks));
    InputProfile profile;
    input_profile_set_defaults(&profile);

    input_router_step(&router, &frame, &routed_ks, &profile);
    ASSERT_EQ(1, router.present[INPUT_SRC_KEYBOARD_1], "KB1 present");
    ASSERT_EQ(1, router.present[INPUT_SRC_KEYBOARD_2], "KB2 present");
    ASSERT_EQ(1, router.present[INPUT_SRC_GAMEPAD_0], "Gamepad 0 present");

    // Side Select with KB1 + KB2 + Gamepad 0: slide KB1 to Team 1 (left) and Gamepad 0 to Team 2 (right)!
    TeamSelectionState ts;
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    unsigned int rng = 77u;
    init_team_selection_state(&ts, ctx->state->num_teams, QUICK_MATCH_NORMAL);
    ts.state = TEAM_SELECTION_STAGE_SIDE_SELECT;

    KeyStates empty = {0};
    // Tick 1: initialize Side Select (KB1 auto-placed on left, others center)
    update_team_selection_menu(&ts, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(-1, ts.source_side[INPUT_SRC_KEYBOARD_1], "KB1 starts on Team 1 (left)");
    ASSERT_EQ(0, ts.source_side[INPUT_SRC_GAMEPAD_0], "Gamepad 0 starts in Center (AI)");

    // Tick 2: Gamepad 0 presses Right -> moves to Team 2 (right), while KB2 stays in Center!
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_RIGHT] = 1;
    input_router_step(&router, &frame, &routed_ks, &profile);
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_RIGHT] = 0;
    input_router_step(&router, &frame, &routed_ks, &profile);
    update_team_selection_menu(&ts, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(1, ts.source_side[INPUT_SRC_GAMEPAD_0], "Gamepad 0 slides onto Team 2 (right)");
    ASSERT_EQ(-1, ts.source_side[INPUT_SRC_KEYBOARD_1], "KB1 remains on Team 1 (left)");

    // Tick 3: Gamepad 0 confirms Side Select -> assigns KB1 to match pad 0 and Gamepad 0 to match pad 1!
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_2] = 1;
    input_router_step(&router, &frame, &routed_ks, &profile);
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_2] = 0;
    input_router_step(&router, &frame, &routed_ks, &profile);
    MenuStage next = update_team_selection_menu(&ts, &empty, NULL, &router, &setup, &rng);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER_1, (int)next, "mixed KB1 + Gamepad 0 confirms Side Select");
    ASSERT_EQ(CONTROL_PLAYER_1, (int)setup.team1_control, "Team 1 controlled by Player 1");
    ASSERT_EQ(CONTROL_PLAYER_2, (int)setup.team2_control, "Team 2 controlled by Player 2");
    ASSERT_EQ(1, router.routing_active, "match routing activated");
    ASSERT_EQ(INPUT_SRC_KEYBOARD_1, (int)router.pad_source[0], "Match Pad 0 routed to Keyboard 1");
    ASSERT_EQ(INPUT_SRC_GAMEPAD_0, (int)router.pad_source[1], "Match Pad 1 routed to Gamepad 0");

    // Verify zero cross-talk during match: KB1 holds Action + Gamepad 0 holds Up + unassigned KB2 holds Action
    // (ignored!)
    frame.down[INPUT_SRC_KEYBOARD_1][KEY_2] = 1;
    frame.down[INPUT_SRC_KEYBOARD_2][KEY_2] = 1; // unassigned KB2 — must NOT leak to Pad 0 or Pad 1!
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_UP] = 1;
    input_router_step(&router, &frame, &routed_ks, &profile);
    ASSERT_EQ(1, routed_ks.down[0][KEY_2], "KB1 Action reaches Match Pad 0");
    ASSERT_EQ(0, routed_ks.down[0][KEY_UP], "Gamepad 0 Up does NOT leak to Match Pad 0");
    ASSERT_EQ(1, routed_ks.down[1][KEY_UP], "Gamepad 0 Up reaches Match Pad 1");
    ASSERT_EQ(0, routed_ks.down[1][KEY_2], "unassigned KB2 Action does NOT leak to Match Pad 1");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// --- Every control a pointer can press is reachable with the arrows ---
//
// A breadth-first walk over the four arrows from a screen's opening focus, counting the distinct focus
// values reached. Each count below is the number of controls the screen draws for the pointer, so a
// control the arrows cannot reach — a dead end in the layout — turns the count short.

typedef int (*MenuArrowStep)(void* menu_state, void* ctx, int arrow_key);

static int reachable_focus_count(const void* start, size_t size, int start_focus, void* ctx, MenuArrowStep step)
{
    enum { MAX_FOCUS = 256 };
    const int arrows[4] = {KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT};
    unsigned char seen[MAX_FOCUS] = {0};
    char* queue = malloc(size * MAX_FOCUS);
    char* scratch = malloc(size);
    int head = 0;
    int tail = 1;
    int count = 1;
    memcpy(queue, start, size);
    seen[start_focus] = 1;
    while (head < tail) {
        for (int a = 0; a < 4; a++) {
            memcpy(scratch, queue + (size_t)head * size, size);
            const int focus = step(scratch, ctx, arrows[a]);
            if (focus >= 0 && focus < MAX_FOCUS && !seen[focus]) {
                seen[focus] = 1;
                count++;
                memcpy(queue + (size_t)tail * size, scratch, size);
                tail++;
            }
        }
        head++;
    }
    free(scratch);
    free(queue);
    return count;
}

static int front_arrow_step(void* menu_state, void* ctx, int arrow_key)
{
    (void)ctx;
    FrontMenuState* st = menu_state;
    KeyStates ks = release_key(0, arrow_key);
    update_front_menu(st, &ks, NULL);
    return st->pointer;
}

static int controls_arrow_step(void* menu_state, void* ctx, int arrow_key)
{
    (void)ctx;
    ControlsMenuState* st = menu_state;
    KeyStates ks = release_key(0, arrow_key);
    RawInputState raw;
    raw_input_clear(&raw);
    update_controls_menu(st, &ks, NULL, &raw);
    return st->focus;
}

static int clubs_arrow_step(void* menu_state, void* ctx, int arrow_key)
{
    ClubsMenuState* st = menu_state;
    KeyStates ks = release_key(0, arrow_key);
    RawInputState raw;
    raw_input_clear(&raw);
    update_clubs_menu(st, &((StateInfo*)ctx)->catalog, &ks, NULL, &raw);
    return st->focus;
}

static int season_setup_arrow_step(void* menu_state, void* ctx, int arrow_key)
{
    SeasonMenuState* st = menu_state;
    KeyStates ks = release_key(0, arrow_key);
    SeasonMatchLaunch out;
    unsigned int seed = 1u;
    update_season_menu(st, &((StateInfo*)ctx)->season, &((StateInfo*)ctx)->catalog, &ks, NULL, &out, &seed);
    return st->setup_focus;
}

static int season_hub_arrow_step(void* menu_state, void* ctx, int arrow_key)
{
    SeasonMenuState* st = menu_state;
    KeyStates ks = release_key(0, arrow_key);
    SeasonMatchLaunch out;
    unsigned int seed = 1u;
    update_season_menu(st, &((StateInfo*)ctx)->season, &((StateInfo*)ctx)->catalog, &ks, NULL, &out, &seed);
    return st->hub_focus;
}

int test_every_pointer_control_is_reachable_with_arrows(void)
{
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_reachability_home", 0755);
    setenv("HOME", "/tmp/pnb_test_reachability_home", 1);

    ScenarioContext* ctx = create_scenario();
    TeamData* orig_td = NULL;
    int orig_nt = 0;
    swap_to_real_catalog(ctx->state, &orig_td, &orig_nt);
    ASSERT_EQ(12, ctx->state->num_teams, "the shipped catalog has 12 clubs");

    // Front menu: four modes and the 2x2 utility grid.
    FrontMenuState front;
    init_front_menu_state(&front);
    ASSERT_EQ(8, reachable_focus_count(&front, sizeof(front), front.pointer, NULL, front_arrow_step), "front menu");

    // Controls: three tabs, sixteen pad rows and Pause, and Reset.
    ControlsMenuState controls;
    init_controls_menu(&controls);
    ASSERT_EQ(
        21, reachable_focus_count(&controls, sizeof(controls), controls.focus, NULL, controls_arrow_step),
        "controls: tabs, every binding row, and Reset"
    );

    // Clubs: the list, Reset, two tabs; the kit tab's 32 controls (name, Copy, Delete, patterns, pants
    // stripe, parts, swatches); the roster's 12 rows of 13 controls, less the first row's Up and the last
    // row's Down.
    ClubsMenuState clubs;
    init_clubs_menu(&clubs, ctx->state->num_teams);
    ASSERT_EQ(
        4 + 32 + 12 * 13 - 2, reachable_focus_count(&clubs, sizeof(clubs), clubs.focus, ctx->state, clubs_arrow_step),
        "clubs editor: every list, kit and roster control"
    );

    // Up/Down on the club list choose the club, so nothing that acts on the chosen club may lie below the
    // list: it would be the obvious way down only from the last club, and a player walking toward it would
    // change the club it acts on. Past the last club, Down stays on the list.
    init_clubs_menu(&clubs, ctx->state->num_teams);
    for (int i = 0; i < ctx->state->num_teams; i++)
        clubs_arrow_step(&clubs, ctx->state, KEY_DOWN);
    ASSERT_EQ(ctx->state->num_teams - 1, clubs.selected_club, "Down walks the club list to its last club");
    ASSERT_EQ(0, clubs_arrow_step(&clubs, ctx->state, KEY_DOWN), "Down past the last club stays on the list");

    // Season setup: the club list, five presets, the five rule rows (2 + 2 + 3 + 3 + 3), and Start.
    SeasonMenuState season;
    init_season_menu(&season, &ctx->state->catalog);
    KeyStates confirm = release_key(0, KEY_2);
    SeasonMatchLaunch out;
    unsigned int seed = 7u;
    update_season_menu(&season, &ctx->state->season, &ctx->state->catalog, &confirm, NULL, &out, &seed);
    ASSERT_EQ(SEASON_SCREEN_SETUP, (int)season.screen, "New Season opens Setup");
    ASSERT_EQ(
        20, reachable_focus_count(&season, sizeof(season), season.setup_focus, ctx->state, season_setup_arrow_step),
        "season setup: club list, presets, every rule pill, Start"
    );

    // Season hub: four tabs, Save, the scrolling stats body, round arrows, stat toggles, and the main action.
    SeasonConfig cfg = season_config_for_preset(SEASON_PRESET_BALANCED, ctx->state->num_teams);
    ctx->state->season = season_create(&cfg, ctx->state->team_data, ctx->state->num_teams, NULL, 0, 0, &seed);
    ASSERT_NOT_NULL(ctx->state->season, "season created");
    open_season_hub(&season, ctx->state->season);
    ASSERT_EQ(
        11, reachable_focus_count(&season, sizeof(season), season.hub_focus, ctx->state, season_hub_arrow_step),
        "season hub: tabs, Save, body, round and stat toggles, main action"
    );
    season_destroy(ctx->state->season);
    ctx->state->season = NULL;

    restore_synth_catalog(ctx->state, orig_td, orig_nt);
    cleanup_scenario(ctx);
    if (prev_home) setenv("HOME", prev_home, 1);
    return TEST_PASSED;
}

// --- A human's contest line-up opens ready to play, and one pick changes with two presses ---

int test_contest_line_up_opens_suggested_and_changes_by_toggling(void)
{
    ScenarioContext* ctx = create_scenario();
    TeamData* team = &ctx->state->team_data[0];
    for (int p = 0; p < PLAYERS_IN_TEAM + JOKER_COUNT; p++) {
        team->players[p].power = 1;
        team->players[p].speed = 1;
    }
    team->players[7].power = 5; // the strongest hitter
    team->players[2].speed = 5; // the fastest runner

    HomerunContestState hr;
    init_homerun_contest_state(&hr, team, 0, CONTROL_PLAYER_1, 6);
    hr.can_go_back = 1;
    ASSERT_EQ(0, hr.pointer, "focus opens on Continue");
    ASSERT_EQ(7, hr.choices[0][0], "the strongest hitter bats first");
    ASSERT_EQ(2, hr.choices[1][0], "the fastest runner runs first");
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < 3; c++)
            ASSERT(hr.choices[r][c] >= 0, "every slot is filled");
    }

    // One confirm plays the suggestion.
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    KeyStates confirm = release_key(0, KEY_2);
    HomerunContestState quick = hr;
    ASSERT_EQ(
        MENU_STAGE_HOMERUN_CONTEST_2,
        (int)update_homerun_contest_menu(&quick, &confirm, NULL, MENU_STAGE_HOMERUN_CONTEST_1, &setup),
        "Action 1 on Continue plays the suggested line-up"
    );
    ASSERT_EQ(7, setup.homerun_choices1[0][0], "the suggestion reaches the game setup");

    // Picking the strongest hitter frees his slot and holds Continue back; picking another player fills it.
    hr.pointer = 7 + 1;
    ASSERT_EQ(
        MENU_STAGE_HOMERUN_CONTEST_1,
        (int)update_homerun_contest_menu(&hr, &confirm, NULL, MENU_STAGE_HOMERUN_CONTEST_1, &setup),
        "freeing a slot stays on the screen"
    );
    ASSERT_EQ(-1, hr.choices[0][0], "picking a chosen player frees his slot");
    ASSERT_EQ(2, hr.choices[1][0], "the other picks stay where they were");
    hr.pointer = 0;
    ASSERT_EQ(
        MENU_STAGE_HOMERUN_CONTEST_1,
        (int)update_homerun_contest_menu(&hr, &confirm, NULL, MENU_STAGE_HOMERUN_CONTEST_1, &setup),
        "Continue waits while a slot is free"
    );
    hr.pointer = 11 + 1;
    update_homerun_contest_menu(&hr, &confirm, NULL, MENU_STAGE_HOMERUN_CONTEST_1, &setup);
    ASSERT_EQ(11, hr.choices[0][0], "the next pick fills the free slot");
    ASSERT_EQ(0, hr.pointer, "a complete line-up hands focus to Continue");

    // Action 2 steps back whatever was picked.
    KeyStates back = release_key(0, KEY_1);
    ASSERT_EQ(
        MENU_STAGE_TEAM_SELECTION,
        (int)update_homerun_contest_menu(&hr, &back, NULL, MENU_STAGE_HOMERUN_CONTEST_1, &setup),
        "Action 2 steps back to Side Select"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// --- A name can be typed without a keyboard: touch and gamepads get the on-screen one ---

static PointerState tap_key(int key)
{
    const UiRect r = ui_keyboard_key_rect(key);
    return make_click(r.x + r.w * 0.5f, r.y + r.h * 0.5f, POINTER_KIND_TOUCH);
}

static int key_labelled(const UiKeyboard* kb, const char* label)
{
    for (int k = 0; k < UI_KEYBOARD_KEY_COUNT; k++) {
        if (strcmp(ui_keyboard_key_label(kb, k), label) == 0) return k;
    }
    return -1;
}

int test_clubs_names_type_by_touch_and_gamepad_on_the_on_screen_keyboard(void)
{
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_keyboard_home", 0755);
    setenv("HOME", "/tmp/pnb_test_keyboard_home", 1);
    ScenarioContext* ctx = create_scenario();
    TeamData* orig_td = NULL;
    int orig_nt = 0;
    swap_to_real_catalog(ctx->state, &orig_td, &orig_nt);
    TeamCatalog* catalog = &ctx->state->catalog;
    const InputProfile saved_profile = *input_profile_get_active();
    KeyStates empty = {0};
    RawInputState raw;
    raw_input_clear(&raw);

    ClubsMenuState cm;
    init_clubs_menu(&cm, catalog->count);
    cm.selected_club = 3;

    // A mouse click opens the field for a physical keyboard: no on-screen one.
    PointerState mouse = make_click(900.0f, 295.0f, POINTER_KIND_MOUSE);
    update_clubs_menu(&cm, catalog, &empty, &mouse, &raw);
    ASSERT_EQ(1, clubs_menu_is_capturing(&cm), "a click opens the club name");
    ASSERT_EQ(0, cm.keyboard.visible, "a mouse user types on the keyboard they have");
    KeyStates pad_back = release_key(0, KEY_1);
    update_clubs_menu(&cm, catalog, &pad_back, NULL, &raw);

    // A tap opens it with the on-screen keyboard; tapping Erase, then a letter, then Done renames the club.
    PointerState tap = make_click(900.0f, 295.0f, POINTER_KIND_TOUCH);
    update_clubs_menu(&cm, catalog, &empty, &tap, &raw);
    ASSERT_EQ(1, cm.keyboard.visible, "a tap brings up the on-screen keyboard");
    PointerState erase = tap_key(key_labelled(&cm.keyboard, i18n_get(STR_KEYBOARD_ERASE)));
    update_clubs_menu(&cm, catalog, &empty, &erase, &raw);
    PointerState letter = tap_key(key_labelled(&cm.keyboard, "x"));
    update_clubs_menu(&cm, catalog, &empty, &letter, &raw);
    ASSERT_EQ(1, clubs_menu_is_capturing(&cm), "tapping keys keeps the field open");
    PointerState done = tap_key(key_labelled(&cm.keyboard, i18n_get(STR_KEYBOARD_DONE)));
    update_clubs_menu(&cm, catalog, &empty, &done, &raw);
    ASSERT_EQ(0, clubs_menu_is_capturing(&cm), "Done commits the name");
    ASSERT_STR_EQ("Jypx", catalog->teams[3].name, "touch typed the new name");

    // A gamepad: Action 1 on the field brings the keyboard up with focus on Done; the arrows walk the keys.
    InputProfile pad_profile = saved_profile;
    input_profile_set_pad_device(&pad_profile, 0, INPUT_DEVICE_GAMEPAD);
    input_profile_set_active(&pad_profile);
    KeyStates confirm = release_key(0, KEY_2);
    update_clubs_menu(&cm, catalog, &confirm, NULL, &raw);
    ASSERT_EQ(1, cm.keyboard.visible, "a gamepad's Action 1 brings up the on-screen keyboard");
    KeyStates left = release_key(0, KEY_LEFT);
    update_clubs_menu(&cm, catalog, &left, NULL, &raw);
    ASSERT_STR_EQ(
        i18n_get(STR_KEYBOARD_SPACE), ui_keyboard_key_label(&cm.keyboard, cm.keyboard.focus), "Left from Done is Space"
    );
    update_clubs_menu(&cm, catalog, &confirm, NULL, &raw);
    ASSERT_STR_EQ("Jypx ", cm.edit_buf, "Action 1 types the focused key");

    // A physical key puts the on-screen keyboard away and types as usual.
    raw_input_push_codepoint(&raw, 'Z');
    update_clubs_menu(&cm, catalog, &empty, NULL, &raw);
    raw_input_clear(&raw);
    ASSERT_EQ(0, cm.keyboard.visible, "typing on a real keyboard hides the on-screen one");
    ASSERT_STR_EQ("Jypx Z", cm.edit_buf, "the real keystroke still lands");
    update_clubs_menu(&cm, catalog, &pad_back, NULL, &raw);
    ASSERT_EQ(0, clubs_menu_is_capturing(&cm), "Action 2 cancels");
    ASSERT_STR_EQ("Jypx", catalog->teams[3].name, "a cancelled edit keeps the name");

    input_profile_set_active(&saved_profile);
    restore_synth_catalog(ctx->state, orig_td, orig_nt);
    cleanup_scenario(ctx);
    if (prev_home) setenv("HOME", prev_home, 1);
    return TEST_PASSED;
}
