#include "test_frames.h"
#include "all_contracts.h"
#include "app.h"
#include "batting_order_menu.h"
#include "clubs_menu.h"
#include "contest_line_up_menu.h"
#include "front_menu.h"
#include "game_reset.h"
#include "input_profile.h"
#include "input_router.h"
#include "intent_channel.h"
#include "main_menu.h"
#include "match_flow.h"
#include "menu_inputs.h"
#include "menu_types.h"
#include "scenario_builder.h"
#include "season.h"
#include "season_menu.h"
#include "test_helpers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

// The router: how the screens chain into the match setup flows, where Back leads from each, and the one back
// button. What each screen does on its own is test_menu_screens.c's.

typedef struct {
    ScenarioContext* ctx;
    MenuData menu;
    MenuInfo mi;
    InputRouter router;
    KeyBindings bindings;
    Language language;
    unsigned int seed;
    TeamData* synth_clubs; // the fixture's clubs, while the shipped ones are the catalog
    int synth_count;
} MenuRun;

static void open_menu_run(MenuRun* run)
{
    memset(run, 0, sizeof(*run));
    run->ctx = create_scenario();
    run->mi.mode = MENU_ENTRY_NORMAL;
    key_config_set_defaults(&run->bindings);
    run->language = LANG_FI;
    run->seed = 2026u;
    input_router_init(&run->router);
    run->router.present[INPUT_SRC_KEYBOARD_1] = 1;
    run->router.present[INPUT_SRC_KEYBOARD_2] = 1;
    run->router.last_active_source = INPUT_SRC_KEYBOARD_1;
    init_front_menu_state(&run->menu.front_menu);
    run->menu.stage = MENU_STAGE_FRONT;
    run->ctx->state->screen = SCREEN_MAIN_MENU;
    run->ctx->state->change_screen = 0;
}

// Ends a run: its season, the shipped clubs if it loaded them, and the scenario.
static void close_menu_run(MenuRun* run)
{
    StateInfo* st = run->ctx->state;
    season_destroy(st->season);
    st->season = NULL;
    if (run->synth_clubs != NULL) restore_synth_catalog(st, run->synth_clubs, run->synth_count);
    cleanup_scenario(run->ctx);
}

static void tick(MenuRun* run, KeyStates keys, const PointerState* pointer)
{
    PointerState p;
    memset(&p, 0, sizeof(p));
    if (pointer) p = *pointer;
    update_main_menu(
        run->ctx->state, &run->menu, &run->mi, &keys, &p, test_desktop_frame(), &run->router, NULL, &run->bindings,
        &run->language, &run->seed
    );
}

// The game screen hands the menus a reason, as it does between periods and at the end.
static void enter_from_game(MenuRun* run, MenuMode mode)
{
    run->mi.mode = mode;
    run->ctx->state->screen = SCREEN_MAIN_MENU;
    run->ctx->state->change_screen = 1;
    tick(run, (KeyStates){0}, NULL);
}

static void choose_on_front(MenuRun* run, FrontItem item)
{
    run->menu.front_menu.focus = item;
    tick(run, release_key(0, KEY_2), NULL);
}

// The team a shown screen serves, or -1 on a shared screen.
static int shown_team(const MenuData* md)
{
    if (md->stage == MENU_STAGE_BATTING_ORDER) return md->batting_order.team;
    if (md->stage == MENU_STAGE_CONTEST_LINE_UP) return md->contest_line_up.team;
    return -1;
}

// Moves the shown screen on, the way its player would: Side Select seats `humans` keyboards (Keyboard 1 on Team 1,
// Keyboard 2 on Team 2), a line-up continues from its team's pad, and the toss is played out by both pads.
static void press_on(MenuRun* run, int humans)
{
    MenuData* md = &run->menu;
    switch (md->stage) {
    case MENU_STAGE_MATCHUP:
        md->matchup.focus = 6; // Side Select
        tick(run, release_key(0, KEY_2), NULL);
        break;
    case MENU_STAGE_SIDE_SELECT:
        memset(run->router.released, 0, sizeof(run->router.released));
        tick(run, (KeyStates){0}, NULL); // seats the device that opened the screen on Team 1
        if (humans == 2) {
            router_release_src(&run->router, INPUT_SRC_KEYBOARD_2, KEY_RIGHT);
            tick(run, (KeyStates){0}, NULL);
        }
        router_release_src(&run->router, INPUT_SRC_KEYBOARD_1, KEY_2);
        tick(run, (KeyStates){0}, NULL);
        break;
    case MENU_STAGE_BATTING_ORDER:
        md->batting_order.focus = BATTING_ORDER_FOCUS_CONTINUE;
        tick(run, release_key(md->batting_order.control, KEY_2), NULL);
        break;
    case MENU_STAGE_CONTEST_LINE_UP:
        md->contest_line_up.focus = CONTEST_LINE_UP_FOCUS_CONTINUE;
        tick(run, release_key(md->contest_line_up.control, KEY_2), NULL);
        break;
    case MENU_STAGE_HUTUNKEITTO:
        for (int t = 0; t < 4000 && md->stage == MENU_STAGE_HUTUNKEITTO && run->ctx->state->screen != SCREEN_GAME;
             t++) {
            KeyStates both = {0};
            both.released[0][KEY_2] = 1;
            both.released[1][KEY_2] = 1;
            tick(run, both, NULL);
        }
        break;
    default:
        tick(run, release_key(0, KEY_2), NULL);
        break;
    }
}

// Back, as Esc presses it: the shared pause key reaches the pads and, on Side Select, the keyboard's own row.
static void press_back(MenuRun* run)
{
    router_release_src(&run->router, INPUT_SRC_KEYBOARD_1, KEY_HOME);
    tick(run, release_key(0, KEY_HOME), NULL);
}

typedef struct {
    MenuStage screen;
    int team;
} Seen;

// Walks the shown flow forward to its match, recording each screen it shows.
static int walk_forward(MenuRun* run, int humans, Seen* seen, int max)
{
    int n = 0;
    while (n < max && run->ctx->state->screen != SCREEN_GAME) {
        seen[n++] = (Seen){run->menu.stage, shown_team(&run->menu)};
        press_on(run, humans);
    }
    return n;
}

static int same_walk(const Seen* a, int na, const Seen* b, int nb)
{
    if (na != nb) return 0;
    for (int i = 0; i < na; i++) {
        if (a[i].screen != b[i].screen || a[i].team != b[i].team) return 0;
    }
    return 1;
}

// A fixture the user plays as Team 2: a two-club playoff final with the user's club second.
static void begin_season_final_as_team_2(MenuRun* run)
{
    StateInfo* st = run->ctx->state;
    swap_to_real_catalog(st, &run->synth_clubs, &run->synth_count);
    SeasonConfig cfg = {
        .regular_format = SEASON_REGULAR_NONE, .playoff_teams = 2, .wins_to_advance = 1, .innings_per_period = 2
    };
    int ids[2] = {0, 1};
    st->season = season_create(&cfg, st->catalog.teams, st->catalog.count, ids, 2, 1, &run->seed);
    st->season->series[SEASON_SERIES_FINAL].club_a = 0;
    st->season->series[SEASON_SERIES_FINAL].club_b = 1;
    init_season_menu(&run->menu.season_menu, st->season);
    open_season_hub(&run->menu.season_menu, st->season);
    run->menu.stage = MENU_STAGE_SEASON;
    tick(run, release_key(0, KEY_2), NULL); // the Hub opens on the day's match
}

static void set_scoreboard_sides(StateInfo* st, TeamControlMode c1, TeamControlMode c2, int period)
{
    Scoreboard* sb = &st->rules->scoreboard;
    sb->teams[0].value = 1;
    sb->teams[1].value = 2;
    sb->teams[0].control = c1;
    sb->teams[1].control = c2;
    sb->period = period;
    sb->hutunkeitto_winner = 1;
    for (int t = 0; t < 2; t++) {
        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++)
            sb->teams[t].batter_order[i] = i;
    }
}

int test_every_match_setup_flow_walks_its_table_forward_and_back(void)
{
    const MenuStage MU = MENU_STAGE_MATCHUP, SS = MENU_STAGE_SIDE_SELECT, BO = MENU_STAGE_BATTING_ORDER,
                    CL = MENU_STAGE_CONTEST_LINE_UP, HK = MENU_STAGE_HUTUNKEITTO, PS = MENU_STAGE_PERIOD_SUMMARY;
    // The flows written out by hand, so the walk is checked against more than the code's own table; two human
    // players unless said otherwise.
    const Seen quick[] = {{MU, -1}, {SS, -1}, {BO, 0}, {BO, 1}, {HK, -1}};
    const Seen quick_solo[] = {{MU, -1}, {SS, -1}, {BO, 0}, {HK, -1}}; // Team 2 is the AI's: never shown
    const Seen contest[] = {{MU, -1}, {SS, -1}, {CL, 0}, {CL, 1}, {HK, -1}};
    const Seen fixture[] = {{SS, -1}, {BO, 1}, {HK, -1}}; // the user is Team 2; Team 1's order is the AI's
    const Seen between[] = {{PS, -1}, {BO, 0}, {BO, 1}};
    const Seen super[] = {{PS, -1}, {BO, 0}, {BO, 1}, {HK, -1}};
    const Seen round[] = {{PS, -1}, {CL, 0}, {CL, 1}};
    Seen seen[16];
    int n;
    MenuRun run;

    // --- Forward: each flow shows its played screens in order, then starts the match its table names.
    open_menu_run(&run);
    choose_on_front(&run, FRONT_ITEM_PLAY);
    n = walk_forward(&run, 2, seen, 16);
    ASSERT(same_walk(seen, n, quick, 5), "a quick match: Matchup, Side Select, both orders, the toss");
    ASSERT_EQ(GAME_LAUNCH_NEW, (int)run.menu.setup.launch_type, "it starts a new match");
    ASSERT_EQ(GAME_MODE_NORMAL, (int)run.ctx->state->rules->scoreboard.mode, "a normal one");
    ASSERT_EQ(ENTRANCE_TOSS, (int)run.ctx->state->entrance, "the opening toss hands off the captains");
    close_menu_run(&run);

    open_menu_run(&run);
    choose_on_front(&run, FRONT_ITEM_PLAY);
    n = walk_forward(&run, 1, seen, 16);
    ASSERT(same_walk(seen, n, quick_solo, 4), "against the AI, its order is never shown");
    close_menu_run(&run);

    open_menu_run(&run);
    choose_on_front(&run, FRONT_ITEM_CONTEST);
    n = walk_forward(&run, 2, seen, 16);
    ASSERT(same_walk(seen, n, contest, 5), "a contest: Matchup, Side Select, both line-ups, the toss");
    ASSERT_EQ(GAME_MODE_HOMERUN_CONTEST, (int)run.ctx->state->rules->scoreboard.mode, "a contest starts");
    close_menu_run(&run);

    open_menu_run(&run);
    begin_season_final_as_team_2(&run);
    n = walk_forward(&run, 1, seen, 16);
    ASSERT(same_walk(seen, n, fixture, 3), "a season fixture: controller, the user's order, the toss");
    ASSERT(run.ctx->state->match_rosters == run.ctx->state->season->clubs, "it plays the season's clubs");
    ASSERT_EQ(ENTRANCE_TOSS, (int)run.ctx->state->entrance, "the season fixture uses the same toss formation");
    close_menu_run(&run);

    open_menu_run(&run);
    set_scoreboard_sides(run.ctx->state, CONTROL_PLAYER_1, CONTROL_PLAYER_2, 1);
    enter_from_game(&run, MENU_ENTRY_INTER_PERIOD);
    n = walk_forward(&run, 2, seen, 16);
    ASSERT(same_walk(seen, n, between, 3), "between periods: the summary, both orders");
    ASSERT_EQ(GAME_LAUNCH_RETURN_INTER_PERIOD, (int)run.menu.setup.launch_type, "the match resumes");
    ASSERT_EQ(ENTRANCE_DUGOUTS, (int)run.ctx->state->entrance, "ordinary period breaks resume from the dugouts");
    close_menu_run(&run);

    open_menu_run(&run);
    set_scoreboard_sides(run.ctx->state, CONTROL_PLAYER_1, CONTROL_PLAYER_2, 2);
    enter_from_game(&run, MENU_ENTRY_SUPER_INNING);
    n = walk_forward(&run, 2, seen, 16);
    ASSERT(same_walk(seen, n, super, 4), "before a super inning: the summary, both orders, the choice");
    ASSERT_EQ(GAME_LAUNCH_RETURN_SUPER_INNING, (int)run.menu.setup.launch_type, "the super inning starts");
    close_menu_run(&run);

    open_menu_run(&run);
    set_scoreboard_sides(run.ctx->state, CONTROL_PLAYER_1, CONTROL_PLAYER_2, 4);
    enter_from_game(&run, MENU_ENTRY_HOMERUN_CONTEST);
    n = walk_forward(&run, 2, seen, 16);
    ASSERT(same_walk(seen, n, round, 3), "before a contest round: the summary, both line-ups");
    ASSERT_EQ(GAME_LAUNCH_RETURN_HOMERUN_CONTEST, (int)run.menu.setup.launch_type, "the round starts");
    ASSERT_EQ(ENTRANCE_DUGOUTS, (int)run.ctx->state->entrance, "subsequent contest rounds resume from the dugouts");
    ASSERT_EQ(5, run.ctx->state->rules->scoreboard.pair_count, "the first round has five pairs");
    close_menu_run(&run);

    // --- Back: from the last setup screen before the field, Back retraces the flow and leaves where its table says.
    open_menu_run(&run);
    choose_on_front(&run, FRONT_ITEM_PLAY);
    ASSERT_EQ(1, menu_stage_wants_music(&run.menu), "lobby Matchup wants menu music");
    for (int i = 0; i < 3; i++)
        press_on(&run, 2);
    ASSERT_EQ(BO, (int)run.menu.stage, "at Team 2's order");
    ASSERT_EQ(1, shown_team(&run.menu), "Team 2 shown before the toss");
    for (int i = 2; i >= 0; i--) {
        press_back(&run);
        ASSERT_EQ((int)quick[i].screen, (int)run.menu.stage, "Back retraces the quick match");
        ASSERT_EQ(quick[i].team, shown_team(&run.menu), "screen by screen");
    }
    press_back(&run);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)run.menu.stage, "and leaves Matchup for the front menu");
    ASSERT_EQ(FRONT_ITEM_PLAY, run.menu.front_menu.focus, "which is as it was left");
    close_menu_run(&run);

    // Once on Hutunkeitto (on the field), menu music stops, Back has no header button, and Back opens Pause;
    // exiting from Pause leaves the match cleanly to Front rather than rewinding to Batting Order.
    open_menu_run(&run);
    choose_on_front(&run, FRONT_ITEM_PLAY);
    for (int i = 0; i < 3; i++)
        press_on(&run, 1);
    ASSERT_EQ(HK, (int)run.menu.stage, "at the toss against the AI");
    ASSERT_EQ(0, menu_stage_wants_music(&run.menu), "hutunkeitto stops lobby menu music");
    ASSERT_EQ(0, menu_screen_has_back(&run.menu), "hutunkeitto shows no top-left Back button");
    press_back(&run);
    ASSERT_EQ(HK, (int)run.menu.stage, "Back on hutunkeitto stays on screen with Pause open");
    ASSERT_EQ(1, run.menu.hutunkeitto.paused, "Pause card is open");
    tick(&run, release_key(0, KEY_DOWN), NULL);
    tick(&run, release_key(0, KEY_2), NULL);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)run.menu.stage, "exiting hutunkeitto Pause returns cleanly to Front");
    ASSERT_EQ(1, menu_stage_wants_music(&run.menu), "Front resumes lobby menu music");
    close_menu_run(&run);

    open_menu_run(&run);
    begin_season_final_as_team_2(&run);
    ASSERT_EQ(1, run.ctx->state->season_fixture.active, "the fixture begins");
    router_release_src(&run.router, INPUT_SRC_KEYBOARD_2, KEY_2);
    tick(&run, (KeyStates){0}, NULL);
    ASSERT_EQ(BO, (int)run.menu.stage, "confirm with the desired Season controller");
    ASSERT_EQ(1, shown_team(&run.menu), "the club is fixed even when the controller changes");
    ASSERT_EQ(INPUT_SRC_KEYBOARD_2, run.router.pad_source[0], "keyboard 2 drives the solo player");
    press_back(&run);
    ASSERT_EQ(SS, (int)run.menu.stage, "Back allows choosing another controller");
    ASSERT_EQ(0, run.router.routing_active, "every source is available again");
    ASSERT_EQ(1, run.ctx->state->season_fixture.active, "the fixture remains pending");
    press_back(&run);
    ASSERT_EQ(MENU_STAGE_SEASON, (int)run.menu.stage, "Back from controller selection leaves for the Season");
    ASSERT_EQ(SEASON_SCREEN_HUB, (int)run.menu.season_menu.screen, "on its Hub");
    ASSERT_EQ(0, run.ctx->state->season_fixture.active, "and the fixture is not played");
    close_menu_run(&run);

    open_menu_run(&run);
    set_scoreboard_sides(run.ctx->state, CONTROL_PLAYER_1, CONTROL_PLAYER_2, 2);
    enter_from_game(&run, MENU_ENTRY_SUPER_INNING);
    ASSERT_EQ(0, menu_stage_wants_music(&run.menu), "period summary stays quiet on the ballpark");
    for (int i = 0; i < 2; i++)
        press_on(&run, 2);
    ASSERT_EQ(BO, (int)run.menu.stage, "at Team 2's super-inning order");
    for (int i = 1; i >= 0; i--) {
        press_back(&run);
        ASSERT_EQ((int)super[i].screen, (int)run.menu.stage, "Back retraces the super inning's setup");
    }
    press_back(&run);
    ASSERT_EQ(PS, (int)run.menu.stage, "and stops at the summary: the match cannot be left from here");
    close_menu_run(&run);
    return TEST_PASSED;
}

int test_line_ups_keep_their_edits_across_back_and_forward(void)
{
    MenuRun run;
    open_menu_run(&run);
    choose_on_front(&run, FRONT_ITEM_PLAY);
    press_on(&run, 2); // Matchup
    press_on(&run, 2); // Side Select: Keyboard 1 on Team 1, Keyboard 2 on Team 2
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER, (int)run.menu.stage, "Team 1's order");
    ASSERT_EQ(1, run.router.routing_active, "the seated keyboards drive the match's pads");

    // Swap Team 1's first two players and continue to Team 2's order.
    run.menu.batting_order.focus = 0;
    tick(&run, release_key(0, KEY_2), NULL);
    tick(&run, release_key(0, KEY_DOWN), NULL);
    tick(&run, release_key(0, KEY_2), NULL);
    press_on(&run, 2);
    ASSERT_EQ(1, shown_team(&run.menu), "Team 2's order");

    // Team 2's Back returns to Team 1's order as it was continued; Team 1's Back to Side Select.
    tick(&run, release_key(1, KEY_1), NULL);
    ASSERT_EQ(0, shown_team(&run.menu), "pad 2's Back returns to Team 1's order");
    ASSERT_EQ(1, run.menu.batting_order.batting_order[0], "with its swap");
    ASSERT_EQ(0, run.menu.batting_order.batting_order[1], "kept");

    // An edit left by Back is not kept: Back leaves a step as it found it.
    run.menu.batting_order.batting_order[5] = 6;
    run.menu.batting_order.batting_order[6] = 5;
    tick(&run, release_key(0, KEY_1), NULL);
    ASSERT_EQ(MENU_STAGE_SIDE_SELECT, (int)run.menu.stage, "Team 1's Back returns to Side Select");
    ASSERT_EQ(0, run.router.routing_active, "where every device is heard again");
    ASSERT_EQ(5, run.menu.setup.teams[0].batting_order[5], "the edit left by Back is not in the setup");
    ASSERT_EQ(1, run.menu.setup.teams[0].batting_order[0], "the continued order is");

    close_menu_run(&run);
    return TEST_PASSED;
}

int test_between_periods_line_ups_open_as_the_last_period_left_them(void)
{
    MenuRun run;
    open_menu_run(&run);
    StateInfo* st = run.ctx->state;
    set_scoreboard_sides(st, CONTROL_PLAYER_1, CONTROL_PLAYER_2, 1);
    const int custom_t1[12] = {3, 1, 2, 0, 4, 5, 6, 7, 8, 9, 10, 11};
    const int custom_t2[12] = {8, 7, 6, 5, 4, 3, 2, 1, 0, 11, 10, 9};
    memcpy(st->rules->scoreboard.teams[0].batter_order, custom_t1, sizeof(custom_t1));
    memcpy(st->rules->scoreboard.teams[1].batter_order, custom_t2, sizeof(custom_t2));

    // The release that ended the period never dismisses the summary unseen.
    run.mi.mode = MENU_ENTRY_INTER_PERIOD;
    st->change_screen = 1;
    KeyStates ks = release_key(0, KEY_2);
    update_main_menu(
        st, &run.menu, &run.mi, &ks, NULL, test_desktop_frame(), &run.router, NULL, &run.bindings, &run.language,
        &run.seed
    );
    ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)run.menu.stage, "the summary is shown first");
    ASSERT_EQ(0, ks.released[0][KEY_2], "and the edge that opened it is spent");

    press_on(&run, 2);
    ASSERT_EQ(0, shown_team(&run.menu), "Team 1's order");
    for (int i = 0; i < 12; i++)
        ASSERT_EQ(custom_t1[i], run.menu.batting_order.batting_order[i], "opens as the first period left it");

    // Back from Team 1's order returns to the summary; the period cannot be unplayed.
    tick(&run, release_key(0, KEY_1), NULL);
    ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)run.menu.stage, "Back from the first order is the summary");
    ASSERT_EQ(0, menu_screen_has_back(&run.menu), "which has nowhere back to go");
    tick(&run, release_key(0, KEY_1), NULL);
    ASSERT_EQ(MENU_STAGE_PERIOD_SUMMARY, (int)run.menu.stage, "so Back there does nothing");

    press_on(&run, 2);
    press_on(&run, 2);
    ASSERT_EQ(1, shown_team(&run.menu), "Team 2's order");
    for (int i = 0; i < 12; i++)
        ASSERT_EQ(custom_t2[i], run.menu.batting_order.batting_order[i], "opens as the first period left it");

    close_menu_run(&run);
    return TEST_PASSED;
}

// §11: the opening toss's winner chooses the super inning's batting side, with no new toss, and only the
// winner's pad (or the winner's AI) may make the choice.
int test_super_inning_side_is_chosen_by_the_opening_hutunkeitto_winner(void)
{
    MenuRun run;
    open_menu_run(&run);
    StateInfo* st = run.ctx->state;

    // A new match remembers who won its toss.
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    setup.launch_type = GAME_LAUNCH_NEW;
    setup.game_mode = GAME_MODE_NORMAL;
    setup.teams[1].club = 1;
    setup.half_innings_in_period = 2;
    setup.hutunkeitto_winner = 1;
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        setup.teams[0].batting_order[i] = i;
        setup.teams[1].batting_order[i] = i;
    }
    launch_game_from_menu(st, &setup, &run.seed);
    ASSERT_EQ(1, st->rules->scoreboard.hutunkeitto_winner, "the match keeps its toss winner");
    st->rules->scoreboard.teams[0].control = CONTROL_PLAYER_1;
    st->rules->scoreboard.teams[1].control = CONTROL_PLAYER_2;
    st->rules->scoreboard.period = 2;

    enter_from_game(&run, MENU_ENTRY_SUPER_INNING);
    press_on(&run, 2);
    press_on(&run, 2);
    press_on(&run, 2);
    ASSERT_EQ(MENU_STAGE_HUTUNKEITTO, (int)run.menu.stage, "the orders lead to the choice");
    const HutunkeittoState* hk = &run.menu.hutunkeitto;
    ASSERT_EQ(HUTUNKEITTO_CHOICE, hk->phase, "no new toss: the super inning opens at the choice");
    ASSERT_EQ(0, hk->toss_held, "no bat is gripped");
    ASSERT_EQ(1, hk->chooser, "the opening toss's winner chooses");

    tick(&run, release_key(0, KEY_2), NULL);
    ASSERT_EQ(MENU_STAGE_HUTUNKEITTO, (int)run.menu.stage, "the toss's loser cannot make the choice");
    tick(&run, release_key(1, KEY_RIGHT), NULL);
    ASSERT_EQ(1, run.menu.hutunkeitto.focus, "the winner moves the choice");
    tick(&run, release_key(1, KEY_2), NULL);
    ASSERT_EQ(SCREEN_GAME, (int)st->screen, "the choice starts the super inning");
    ASSERT_EQ(ENTRANCE_TOSS, (int)st->entrance, "the visible captains carry through from the super inning choice");
    ASSERT_EQ(1, st->rules->scoreboard.plays_first, "the winner's choice decides who bats first");
    ASSERT_EQ(1, st->rules->scoreboard.hutunkeitto_winner, "the super inning does not change the winner");

    close_menu_run(&run);
    return TEST_PASSED;
}

int test_game_over_resets_menu_mode_for_second_match_and_season(void)
{
    MenuRun run;
    open_menu_run(&run);
    StateInfo* st = run.ctx->state;

    // 1. A quick match's game over returns to the front menu, and the next match opens with its toss.
    st->season_fixture = (SeasonFixture){0};
    st->game_conclusion->winner = 0;
    run.mi.mode = MENU_ENTRY_GAME_OVER;
    st->change_screen = 1;
    tick(&run, release_key(0, KEY_2), NULL);
    ASSERT_EQ(MENU_STAGE_GAME_OVER, (int)run.menu.stage, "the release that ended the match does not dismiss it");
    ASSERT_EQ(0, menu_screen_has_back(&run.menu), "game over has no back button");
    tick(&run, release_key(0, KEY_1), NULL);
    ASSERT_EQ(MENU_STAGE_GAME_OVER, (int)run.menu.stage, "Back has nowhere to go from a finished match");
    tick(&run, release_key(0, KEY_2), NULL);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)run.menu.stage, "Continue returns to the front menu");
    ASSERT_EQ(MENU_ENTRY_NORMAL, (int)run.mi.mode, "and the menu mode is reset");
    choose_on_front(&run, FRONT_ITEM_PLAY);
    for (int i = 0; i < 4; i++)
        press_on(&run, 2);
    ASSERT_EQ(MENU_STAGE_HUTUNKEITTO, (int)run.menu.stage, "the second match opens with its toss");

    // 2. A final its winners have just won flows on into their ceremony, with no card: the result and the stats are
    //    recorded, the season finishes, and the champions' ceremony opens (enshrining them in a throwaway home).
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_menu_flows_home", 0755);
    setenv("HOME", "/tmp/pnb_test_menu_flows_home", 1);
    swap_to_real_catalog(st, &run.synth_clubs, &run.synth_count);
    SeasonConfig cfg = {
        .regular_format = SEASON_REGULAR_NONE, .playoff_teams = 2, .wins_to_advance = 1, .innings_per_period = 2
    };
    int picked[2] = {0, 8};
    st->season = season_create(&cfg, st->match_rosters, st->match_roster_count, picked, 2, 0, &run.seed);
    ASSERT_NOT_NULL(st->season, "a two-club final");
    SeasonScheduledSlot slot;
    ASSERT_EQ(1, season_find_user_match_today(st->season, &slot), "the user's final");
    begin_season_fixture(st, &slot);
    st->rules->scoreboard.teams[0].value = 1;
    st->rules->scoreboard.teams[1].value = 2;
    st->rules->scoreboard.teams[0].control = CONTROL_PLAYER_1;
    st->rules->scoreboard.teams[1].control = CONTROL_AI;
    memset(st->game_conclusion, 0, sizeof(GameConclusion));
    st->game_conclusion->winner = 0;
    st->game_conclusion->final_period = 1;
    test_record_completed_score(&st->game_conclusion->record, 0, 4, 1);
    test_record_completed_score(&st->game_conclusion->record, 1, 3, 2);
    st->game_conclusion->record.lines[0][2] = (PlayerLine){.kunnarit = 1, .lyodyt = 3};
    st->game_conclusion->record.lines[0][0].tuodut = 2;
    run.menu.setup.plays_first = 1;

    ASSERT_EQ(1, st->season_fixture.crowns_champions[0], "a win for either side of a one-game final crowns it");
    ASSERT_EQ(1, st->season_fixture.crowns_champions[1], "whichever side wins");
    enter_from_game(&run, MENU_ENTRY_GAME_OVER);
    ASSERT_EQ(MENU_STAGE_SEASON, (int)run.menu.stage, "the won final goes straight back to its Season");
    ASSERT_EQ(MENU_ENTRY_NORMAL, (int)run.mi.mode, "the menu mode is reset");
    ASSERT_EQ(0, run.menu.setup.plays_first, "the finished match's setup is cleared");
    ASSERT_EQ(12, st->catalog.count, "the catalog is untouched by the season's match");
    ASSERT_EQ(1, season_is_finished(st->season), "the final finished the season");
    ASSERT_EQ(SEASON_SCREEN_CEREMONY, (int)run.menu.season_menu.screen, "the champions' ceremony opens");
    ASSERT_EQ(0, st->season_fixture.active, "the fixture ends with its match");
    ASSERT_EQ(slot.club_a, st->season->gold_club, "the final's winner has gold");
    ASSERT_EQ(1, st->season->stats[slot.club_a][2].kunnarit, "the match's kunnari is in the season's stats");
    ASSERT_EQ(3, st->season->stats[slot.club_a][2].lyodyt, "and its lyödyt");
    ASSERT_EQ(2, st->season->stats[slot.club_a][0].tuodut, "and its tuodut");

    // 3. The first game of a best-of-three final crowns nobody, so its card is shown while the result is already
    //    recorded and auto-saved (closing on the card never loses the match, and Continue never double-records it).
    season_destroy(st->season);
    cfg.wins_to_advance = 2;
    st->season = season_create(&cfg, st->catalog.teams, st->catalog.count, picked, 2, 0, &run.seed);
    ASSERT_NOT_NULL(st->season, "a best-of-three final");
    ASSERT_EQ(1, season_find_user_match_today(st->season, &slot), "its first game");
    begin_season_fixture(st, &slot);
    ASSERT_EQ(0, st->season_fixture.crowns_champions[0], "one win of two crowns nobody");
    ASSERT_EQ(0, st->season_fixture.crowns_champions[1], "for either side");
    enter_from_game(&run, MENU_ENTRY_GAME_OVER);
    ASSERT_EQ(MENU_STAGE_GAME_OVER, (int)run.menu.stage, "the first game's card is shown");
    ASSERT_EQ(0, season_is_finished(st->season), "the series is not over after one win of two");
    ASSERT_EQ(
        1, st->season->series[SEASON_SERIES_FINAL].wins_a + st->season->series[SEASON_SERIES_FINAL].wins_b,
        "the match is already recorded and auto-saved before Continue"
    );
    char saved_path[PATH_MAX];
    ASSERT_EQ(0, season_record_path(saved_path, sizeof(saved_path), st->season->id), "season auto-save path");
    Season* autosaved = season_load(saved_path, NULL);
    ASSERT_NOT_NULL(autosaved, "the auto-saved season exists on disk before Continue");
    ASSERT_EQ(
        1, autosaved->series[SEASON_SERIES_FINAL].wins_a + autosaved->series[SEASON_SERIES_FINAL].wins_b,
        "and already holds the first game"
    );
    season_destroy(autosaved);
    tick(&run, release_key(0, KEY_2), NULL);
    ASSERT_EQ(MENU_STAGE_SEASON, (int)run.menu.stage, "Continue returns to the Season");
    ASSERT_EQ(SEASON_SCREEN_HUB, (int)run.menu.season_menu.screen, "at its Hub");
    ASSERT_EQ(
        1, st->season->series[SEASON_SERIES_FINAL].wins_a + st->season->series[SEASON_SERIES_FINAL].wins_b,
        "Continue does not double-record the first game"
    );

    if (prev_home) setenv("HOME", prev_home, 1);
    close_menu_run(&run);
    return TEST_PASSED;
}

int test_standalone_homerun_contest_full_menu_and_match_flow(void)
{
    MenuRun run;
    open_menu_run(&run);
    run.router.present[INPUT_SRC_KEYBOARD_2] = 0;
    ScenarioContext* ctx = run.ctx;

    // The front menu's contest opens Matchup for pairs: LEFT from Side Select reaches five pairs, then three.
    tick(&run, release_key(0, KEY_DOWN), NULL);
    tick(&run, release_key(0, KEY_DOWN), NULL);
    tick(&run, release_key(0, KEY_2), NULL);
    ASSERT_EQ(MENU_STAGE_MATCHUP, (int)run.menu.stage, "the contest opens Matchup");
    ASSERT_EQ(1, run.menu.matchup.contest, "for a contest");
    ASSERT_EQ(5, run.menu.matchup.contest_pairs, "five pairs by default");
    tick(&run, release_key(0, KEY_2), NULL); // Team 1's list -> Team 2's
    tick(&run, release_key(0, KEY_2), NULL); // Team 2's list -> Side Select
    tick(&run, release_key(0, KEY_LEFT), NULL);
    tick(&run, release_key(0, KEY_LEFT), NULL);
    tick(&run, release_key(0, KEY_2), NULL);
    ASSERT_EQ(3, run.menu.matchup.contest_pairs, "the far pill is three pairs");
    tick(&run, release_key(0, KEY_RIGHT), NULL);
    tick(&run, release_key(0, KEY_RIGHT), NULL);
    tick(&run, release_key(0, KEY_2), NULL);
    ASSERT_EQ(MENU_STAGE_SIDE_SELECT, (int)run.menu.stage, "Side Select");

    // Nobody seated: both line-ups are the AI's and never shown; the contest opens with its toss.
    tick(&run, (KeyStates){0}, NULL);
    router_release_src(&run.router, INPUT_SRC_KEYBOARD_1, KEY_RIGHT);
    tick(&run, (KeyStates){0}, NULL);
    router_release_src(&run.router, INPUT_SRC_KEYBOARD_1, KEY_2);
    tick(&run, (KeyStates){0}, NULL);
    ASSERT_EQ(MENU_STAGE_HUTUNKEITTO, (int)run.menu.stage, "the AI's line-ups are applied unseen");
    ASSERT_EQ(1, run.menu.hutunkeitto.toss_held, "a fresh contest opens with the toss");
    ASSERT_EQ(3, run.menu.setup.contest_pairs, "three pairs");
    ASSERT(run.menu.setup.teams[0].contest_line_up[0][0] >= 0, "the AI's line-up is in the setup");

    for (int t = 0; t < 600 && ctx->state->screen != SCREEN_GAME; t++)
        tick(&run, (KeyStates){0}, NULL);
    ASSERT_EQ(SCREEN_GAME, (int)ctx->state->screen, "the toss starts the contest");
    ASSERT_EQ(ENTRANCE_TOSS, (int)ctx->state->entrance, "the visible toss carries through even with two AI teams");
    ASSERT_EQ(GAME_MODE_HOMERUN_CONTEST, (int)ctx->state->rules->scoreboard.mode, "in contest mode");
    ASSERT_EQ(4, ctx->state->rules->scoreboard.period, "at period 4");
    ASSERT_EQ(0, ctx->state->rules->scoreboard.inning, "inning 0");
    ASSERT_EQ(3, ctx->state->rules->scoreboard.pair_count, "with three pairs");

    // The referee plays the contest through: a half-inning swap, then a decided round ends it.
    reset_for_new_half_inning(
        ctx->state->match, ctx->state->field_positions, ctx->state->match_rosters, ctx->state->rules
    );
    scenario_set_phase_score(ctx, 2, 0);
    ctx->state->rules->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
    simulate_frames(ctx, 1);
    intent_push(&ctx->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    simulate_frames(ctx, 1);
    ASSERT_EQ(4, ctx->state->rules->scoreboard.period, "after the first half-inning, still period 4");
    ASSERT_EQ(1, ctx->state->rules->scoreboard.inning, "the second team's turn");
    ctx->state->rules->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
    simulate_frames(ctx, 1);
    intent_push(&ctx->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    simulate_frames(ctx, 1);
    ASSERT_EQ(SCREEN_MAIN_MENU, (int)ctx->state->screen, "a decided round ends the contest");
    ASSERT_EQ(0, ctx->state->game_conclusion->winner, "Team 1 wins");
    ASSERT_EQ(1, ctx->state->game_conclusion->standalone_contest, "a standalone contest");
    ASSERT_EQ(2, game_record_completed_runs(&ctx->state->game_conclusion->record, 3, 0), "with its runs");

    close_menu_run(&run);
    return TEST_PASSED;
}

// The back button belongs to the router: drawn exactly when the screen has somewhere to go back to, and a click on
// it leaves the screen, whatever inner layer a pad would step out of first.
int test_back_button_is_shown_exactly_where_back_leads_and_leaves_the_screen(void)
{
    const char* prev_home = getenv("HOME");
    mkdir("/tmp/pnb_test_back_button_home", 0755);
    setenv("HOME", "/tmp/pnb_test_back_button_home", 1);
    const PointerState back = click_on(ui_back_button_rect(), POINTER_KIND_MOUSE);
    MenuRun run;
    open_menu_run(&run);

    ASSERT_EQ(0, menu_screen_has_back(&run.menu), "the front menu has none");
    run.menu.stage = MENU_STAGE_GAME_OVER;
    ASSERT_EQ(0, menu_screen_has_back(&run.menu), "nor has game over");
    run.menu.stage = MENU_STAGE_FRONT;

    // Clubs: a click on the back button leaves from the club's workspace at once; Front is as it was left.
    choose_on_front(&run, FRONT_ITEM_CLUBS);
    ASSERT_EQ(MENU_STAGE_CLUBS, (int)run.menu.stage, "Clubs");
    ASSERT_EQ(1, menu_screen_has_back(&run.menu), "has a back button");
    run.menu.clubs_menu.focus = 4;
    run.menu.clubs_menu.editing_target = 1;
    ASSERT_EQ(0, menu_screen_has_back(&run.menu), "hidden while a name is typed: Back closes the field first");
    run.menu.clubs_menu.editing_target = 0;
    tick(&run, (KeyStates){0}, &back);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)run.menu.stage, "the button leaves Clubs from its workspace");
    ASSERT_EQ(FRONT_ITEM_CLUBS, run.menu.front_menu.focus, "the front menu is as it was left");

    // A line-up with a marked row: the button steps back in the flow, the mark discarded.
    choose_on_front(&run, FRONT_ITEM_PLAY);
    press_on(&run, 1);
    press_on(&run, 1);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER, (int)run.menu.stage, "Team 1's order");
    run.menu.batting_order.mark = 3;
    tick(&run, (KeyStates){0}, &back);
    ASSERT_EQ(MENU_STAGE_SIDE_SELECT, (int)run.menu.stage, "the button leaves the order for Side Select");
    tick(&run, (KeyStates){0}, &back);
    tick(&run, (KeyStates){0}, &back);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)run.menu.stage, "and from Matchup for the front menu");

    // The Season: the button steps up the Season's pages, as Back does.
    choose_on_front(&run, FRONT_ITEM_SEASON);
    tick(&run, release_key(0, KEY_2), NULL);
    ASSERT_EQ(SEASON_SCREEN_SETUP, (int)run.menu.season_menu.screen, "Setup");
    tick(&run, (KeyStates){0}, &back);
    ASSERT_EQ(MENU_STAGE_SEASON, (int)run.menu.stage, "the button stays in the Season");
    ASSERT_EQ(SEASON_SCREEN_ENTRY, (int)run.menu.season_menu.screen, "on its front door");
    tick(&run, (KeyStates){0}, &back);
    ASSERT_EQ(MENU_STAGE_FRONT, (int)run.menu.stage, "and from there leaves it");

    close_menu_run(&run);
    if (prev_home) setenv("HOME", prev_home, 1);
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

    app.state_info.screen = SCREEN_GAME;
    app.state_info.paused = 1;
    ASSERT_EQ(APP_UI_CTX_PAUSED, (int)app_get_ui_context(&app), "paused game yields PAUSED");
    app.state_info.paused = 0;

    app.rules.scoreboard.plays_first = 0;
    app.rules.scoreboard.inning = 0;
    app.rules.scoreboard.teams[0].control = CONTROL_AI;
    app.rules.scoreboard.teams[1].control = CONTROL_AI;
    ASSERT_EQ(APP_UI_CTX_WATCHING, (int)app_get_ui_context(&app), "AI vs AI yields WATCHING");

    app.rules.scoreboard.teams[0].control = CONTROL_PLAYER_1;
    app.match.offers.free_walk = 0;
    app.match.offers.batter_seat = 0;
    ASSERT_EQ(APP_UI_CTX_BATTING, (int)app_get_ui_context(&app), "human batting yields BATTING");
    app.match.offers.batter_seat = 1;
    ASSERT_EQ(APP_UI_CTX_BATTING_SELECT, (int)app_get_ui_context(&app), "batter offer yields BATTING_SELECT");
    app.match.offers.free_walk = 1;
    ASSERT_EQ(APP_UI_CTX_BATTING_WALK, (int)app_get_ui_context(&app), "free walk offer takes priority -> BATTING_WALK");
    app.match.return_play.kind = RETURN_FOUL;
    ASSERT_EQ(APP_UI_CTX_RETURN, (int)app_get_ui_context(&app), "return hides batting offers until play resumes");
    app.state_info.paused = 1;
    ASSERT_EQ(APP_UI_CTX_PAUSED, (int)app_get_ui_context(&app), "Pause takes priority even during a return");
    app.state_info.paused = 0;
    app.rules.scoreboard.teams[0].control = CONTROL_AI;
    ASSERT_EQ(APP_UI_CTX_WATCHING, (int)app_get_ui_context(&app), "spectators cannot skip a return");
    app.rules.scoreboard.teams[0].control = CONTROL_PLAYER_1;
    app.match.return_play.kind = RETURN_NONE;

    app.rules.scoreboard.inning = 1;
    app.match.ball.holder = -1;
    ASSERT_EQ(APP_UI_CTX_FIELDING_CHASE, (int)app_get_ui_context(&app), "loose ball fielding yields FIELDING_CHASE");
    app.match.ball.holder = 5;
    app.match.fielding_posts.baseman[0] = 5;
    app.match.catching.controlled_fielder = 5;
    app.rules.referee.wounding_evaluation_active = 0;
    app.match.players[5].fielding.near_home = 1;
    ASSERT_EQ(APP_UI_CTX_FIELDING_PITCH, app_get_ui_context(&app), "lukkari at the plate sees Pitch");
    app.match.players[5].fielding.near_home = 0;
    ASSERT_EQ(APP_UI_CTX_FIELDING_THROW, app_get_ui_context(&app), "lukkari away from the plate sees Throw");
    app.match.players[5].fielding.near_home = 1;
    app.rules.referee.wounding_evaluation_active = 1;
    ASSERT_EQ(
        APP_UI_CTX_FIELDING_DROP, app_get_ui_context(&app), "even the lukkari at the plate sees Drop after a catch"
    );
    app.rules.referee.wounding_evaluation_active = 0;
    app.match.ball.holder = 6;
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
    app.rules.scoreboard.inning = 0;
    input_router_set_match_routing(&app.input_router, INPUT_SRC_KEYBOARD_1, INPUT_SRC_TOUCH);
    ASSERT_EQ(APP_UI_CTX_FIELDING_DROP, app_get_ui_context(&app), "the touch fielder never sees a batting offer");
    ASSERT_EQ(1, app_pad_prefers_cardinal(&app, 0), "batting P1 prefers cardinal stick snapping");
    ASSERT_EQ(0, app_pad_prefers_cardinal(&app, 1), "fielding P2 allows 8-way diagonal stick movement");
    app.rules.scoreboard.inning = 1;
    ASSERT_EQ(APP_UI_CTX_BATTING_WALK, app_get_ui_context(&app), "the touch seat follows the side change");
    input_router_set_match_routing(&app.input_router, INPUT_SRC_TOUCH, INPUT_SRC_GAMEPAD_0);
    ASSERT_EQ(APP_UI_CTX_FIELDING_DROP, app_get_ui_context(&app), "either seat can be the touch fielder");
    ASSERT_EQ(0, app_pad_prefers_cardinal(&app, 0), "after side swap, fielding P1 moves 8-way");
    ASSERT_EQ(1, app_pad_prefers_cardinal(&app, 1), "after side swap, batting P2 snaps 4-way");
    app.state_info.paused = 1;
    ASSERT_EQ(1, app_pad_prefers_cardinal(&app, 0), "paused game snaps all pads 4-way");

    // AppHostView: read-only host projection (touch-adapted ui_context, seating, language, title, capture, bindings).
    app.state_info.paused = 0;
    app.language = LANG_EN;
    app.gamepad_active = 1;
    key_config_set_defaults(&app.key_bindings);
    app.screen = screen_geometry((ScreenSurface){1920, 1080, 1.0f});

    // Touch is seated in match: touch_ui_context matches raw ui_context, keep_touch_layout is set.
    AppHostView view = app_host_view(&app);
    ASSERT_EQ(APP_UI_CTX_FIELDING_DROP, (int)view.ui_context, "host view exposes raw ui_context");
    ASSERT_EQ(APP_UI_CTX_FIELDING_DROP, (int)view.touch_ui_context, "seated touch keeps match ui_context");
    ASSERT_EQ(1, view.touch_seated, "host view sees touch seated");
    ASSERT_EQ(1, view.keep_touch_layout, "host view keeps touch layout when seated");
    ASSERT_EQ((int)LANG_EN, (int)view.language, "host view projects app language");
    ASSERT_EQ(1, view.gamepad_active, "host view projects gamepad activity");
    ASSERT_STR_EQ("PNB: match", view.screen_title, "host view projects match screen title");
    ASSERT_EQ(0, view.capturing_raw_input, "match does not capture raw input");

    // Touch unseated during routed match: raw ui_context follows batting human, touch_ui_context becomes WATCHING.
    input_router_set_match_routing(&app.input_router, INPUT_SRC_KEYBOARD_1, INPUT_SRC_GAMEPAD_0);
    view = app_host_view(&app);
    ASSERT_EQ(
        APP_UI_CTX_BATTING_WALK, (int)view.ui_context, "raw ui_context follows batting human when touch unseated"
    );
    ASSERT_EQ(APP_UI_CTX_WATCHING, (int)view.touch_ui_context, "unseated touch overlay gets WATCHING in a match");
    ASSERT_EQ(0, view.touch_seated, "touch is not seated");
    ASSERT_EQ(0, view.keep_touch_layout, "unseated match allows hiding touch deck on keyboard");

    // Side Select keeps touch layout even before seating; Clubs text edit captures raw input.
    app.state_info.screen = SCREEN_MAIN_MENU;
    app.menu_data.stage = MENU_STAGE_SIDE_SELECT;
    view = app_host_view(&app);
    ASSERT_EQ(1, view.keep_touch_layout, "Side Select keeps touch layout");
    ASSERT_STR_EQ("PNB: side-select", view.screen_title, "host view projects Side Select title");
    app.menu_data.stage = MENU_STAGE_CLUBS;
    app.menu_data.clubs_menu.editing_target = 1;
    view = app_host_view(&app);
    ASSERT_EQ(1, view.capturing_raw_input, "club rename captures raw input");
    ASSERT_EQ(1, app_is_bound_game_key(&app, PHYS_KEY_ENTER), "bound game key check reads app bindings");
    ASSERT_EQ(0, app_is_bound_game_key(&app, PHYS_KEY_F12), "unbound key returns 0");
    float nx = -1.0f;
    float ny = -1.0f;
    app_frame_to_point(&app, 960.0f, 540.0f, &nx, &ny);
    ASSERT_FLOAT_EQ(0.5f, nx, 1e-4f, "frame center maps to normalized x=0.5");
    ASSERT_FLOAT_EQ(0.5f, ny, 1e-4f, "frame center maps to normalized y=0.5");
    ASSERT_EQ(APP_UI_CTX_MENU, (int)app_host_view(NULL).ui_context, "NULL app host view falls back safely");

    return TEST_PASSED;
}

int test_multi_controller_routing_kb_gamepad_and_pointer_together(void)
{
    MenuRun run;
    open_menu_run(&run);
    InputRouter* router = &run.router;
    input_router_init(router);

    // Keyboard 1, Keyboard 2 and Gamepad 0 all connected at once.
    InputSourceFrame frame;
    memset(&frame, 0, sizeof(frame));
    frame.present[INPUT_SRC_KEYBOARD_1] = 1;
    frame.present[INPUT_SRC_KEYBOARD_2] = 1;
    frame.present[INPUT_SRC_GAMEPAD_0] = 1;
    KeyStates routed_ks;
    memset(&routed_ks, 0, sizeof(routed_ks));
    InputProfile profile;
    input_profile_set_defaults(&profile);
    input_router_step(router, &frame, &routed_ks, &profile);
    ASSERT_EQ(1, router->present[INPUT_SRC_GAMEPAD_0], "Gamepad 0 present");

    // Side Select through the router: Keyboard 1 on Team 1, Gamepad 0 slides onto Team 2 and confirms.
    choose_on_front(&run, FRONT_ITEM_PLAY);
    press_on(&run, 0); // Matchup
    ASSERT_EQ(MENU_STAGE_SIDE_SELECT, (int)run.menu.stage, "Side Select");
    tick(&run, (KeyStates){0}, NULL);
    ASSERT_EQ(SIDE_SELECT_LEFT, (int)run.menu.side_select.source_side[INPUT_SRC_KEYBOARD_1], "Keyboard 1 on Team 1");
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_RIGHT] = 1;
    input_router_step(router, &frame, &routed_ks, &profile);
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_RIGHT] = 0;
    input_router_step(router, &frame, &routed_ks, &profile);
    tick(&run, (KeyStates){0}, NULL);
    ASSERT_EQ(SIDE_SELECT_RIGHT, (int)run.menu.side_select.source_side[INPUT_SRC_GAMEPAD_0], "Gamepad 0 on Team 2");
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_2] = 1;
    input_router_step(router, &frame, &routed_ks, &profile);
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_2] = 0;
    input_router_step(router, &frame, &routed_ks, &profile);
    tick(&run, (KeyStates){0}, NULL);
    ASSERT_EQ(MENU_STAGE_BATTING_ORDER, (int)run.menu.stage, "the gamepad's confirm seats the match");
    ASSERT_EQ(CONTROL_PLAYER_1, (int)run.menu.setup.teams[0].control, "Team 1 is P1");
    ASSERT_EQ(CONTROL_PLAYER_2, (int)run.menu.setup.teams[1].control, "Team 2 is P2");
    ASSERT_EQ(INPUT_SRC_KEYBOARD_1, (int)router->pad_source[0], "pad 1 is Keyboard 1");
    ASSERT_EQ(INPUT_SRC_GAMEPAD_0, (int)router->pad_source[1], "pad 2 is Gamepad 0");

    // No cross-talk in the match: the unseated Keyboard 2 reaches neither pad.
    frame.down[INPUT_SRC_KEYBOARD_1][KEY_2] = 1;
    frame.down[INPUT_SRC_KEYBOARD_2][KEY_2] = 1;
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_UP] = 1;
    input_router_step(router, &frame, &routed_ks, &profile);
    ASSERT_EQ(1, routed_ks.down[0][KEY_2], "Keyboard 1's Action reaches pad 1");
    ASSERT_EQ(0, routed_ks.down[0][KEY_UP], "Gamepad 0's Up does not reach pad 1");
    ASSERT_EQ(1, routed_ks.down[1][KEY_UP], "Gamepad 0's Up reaches pad 2");
    ASSERT_EQ(0, routed_ks.down[1][KEY_2], "Keyboard 2 reaches neither pad");

    close_menu_run(&run);
    return TEST_PASSED;
}
