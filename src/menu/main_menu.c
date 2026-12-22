#include <string.h>

#include "main_menu.h"
#include "match_flow.h"
#include "matchup_menu.h"
#include "side_select_menu.h"
#include "batting_order_menu.h"
#include "contest_line_up_menu.h"
#include "hutunkeitto_menu.h"
#include "front_menu.h"
#include "period_summary_menu.h"
#include "game_over_menu.h"
#include "clubs_menu.h"
#include "controls_menu.h"
#include "help_menu.h"
#include "menu_helpers.h"
#include "season_champions_menu.h"
#include "season_menu.h"
#include "input.h"
#include "pointer.h"
#include "player_utils.h"
#include "sound.h"
#include "ui_draw.h"
#include <stddef.h>
#include "key_states.h"
#include "tick_outputs.h"
#include "rules_state.h"
#include "session.h"
#include "render.h"
#include "menu_types.h"
#include "season.h"
#include "ui_layout.h"

// =============================================================================
// Showing a screen
// =============================================================================

// The screens of a match under way, from its line-ups to its game over. While they show, the devices Side Select
// seated drive the match's pads and a season fixture stays the match's. Every other screen sets a match up or lies
// outside one. Side Select frees the devices but keeps the fixture being set up.
static int screen_is_inside_a_match(MenuStage stage)
{
    switch (stage) {
    case MENU_STAGE_BATTING_ORDER:
    case MENU_STAGE_CONTEST_LINE_UP:
    case MENU_STAGE_HUTUNKEITTO:
    case MENU_STAGE_PERIOD_SUMMARY:
    case MENU_STAGE_GAME_OVER:
        return 1;
    default:
        return 0;
    }
}

int menu_stage_wants_music(const MenuData* menuData)
{
    if (menuData == NULL) return 0;
    switch (menuData->stage) {
    case MENU_STAGE_HUTUNKEITTO:
    case MENU_STAGE_PERIOD_SUMMARY:
    case MENU_STAGE_GAME_OVER:
        return 0;
    case MENU_STAGE_SEASON:
        return (menuData->season_menu.screen != SEASON_SCREEN_CEREMONY) ? 1 : 0;
    default:
        return 1;
    }
}

static void sync_menu_music(MenuData* menuData, StateInfo* stateInfo)
{
    if (menuData == NULL || stateInfo == NULL) return;
    if (stateInfo->screen != SCREEN_MAIN_MENU) {
        if (menuData->menu_music_active) {
            stateInfo->stop_sound_effect = SOUND_MENU;
            menuData->menu_music_active = 0;
        }
        return;
    }
    const int wants = menu_stage_wants_music(menuData);
    if (wants && !menuData->menu_music_active) {
        stateInfo->play_sound_effect = SOUND_MENU;
        menuData->menu_music_active = 1;
    } else if (!wants && menuData->menu_music_active) {
        stateInfo->stop_sound_effect = SOUND_MENU;
        menuData->menu_music_active = 0;
    }
}

static void show_screen(MenuData* menuData, MenuStage stage, StateInfo* stateInfo, InputRouter* inputRouter)
{
    menuData->stage = stage;
    sync_menu_music(menuData, stateInfo);
    if (screen_is_inside_a_match(stage)) return;
    if (inputRouter != NULL) input_router_clear_match_routing(inputRouter);
    if (stage == MENU_STAGE_SIDE_SELECT) return;
    stateInfo->season_fixture = (SeasonFixture){0};
    match_rosters_from_catalog(stateInfo);
}

int menu_screen_has_back(const MenuData* menuData)
{
    switch (menuData->stage) {
    case MENU_STAGE_FRONT:
    case MENU_STAGE_HUTUNKEITTO:
    case MENU_STAGE_GAME_OVER:
        return 0;
    // While a name or a key is being typed, or a card stands over the screen, it is the screen's innermost layer, with
    // its own way to close: the one Back waits behind it.
    case MENU_STAGE_CLUBS:
        return !clubs_menu_has_card(&menuData->clubs_menu) && menuData->clubs_menu.write_status != WRITE_PENDING;
    case MENU_STAGE_CONTROLS:
        return !controls_menu_is_capturing(&menuData->controls_menu);
    case MENU_STAGE_SEASON:
        // The ceremony's one way on leads where Back would.
        if (menuData->season_menu.screen == SEASON_SCREEN_CEREMONY) return 0;
        return menuData->season_menu.screen != SEASON_SCREEN_LOAD ||
               menuData->season_menu.slots.write_status != WRITE_PENDING;
    case MENU_STAGE_HELP:
        return 1;
    case MENU_STAGE_MATCHUP:
    case MENU_STAGE_SIDE_SELECT:
    case MENU_STAGE_BATTING_ORDER:
    case MENU_STAGE_CONTEST_LINE_UP:
    case MENU_STAGE_PERIOD_SUMMARY:
        return match_flow_has_back(menuData->flow, menuData->flow_step, &menuData->setup);
    }
    return 0;
}

// =============================================================================
// The match setup flows (match_flow.c has the table)
// =============================================================================

// A new match: the first two clubs, the roster orders, no contest line-up yet, two innings a period and the
// official five contest pairs, until the flow's screens choose otherwise.
static void begin_new_match_setup(GameSetup* setup, MatchFlow flow)
{
    memset(setup, 0, sizeof(*setup));
    setup->game_mode = match_flow_spec(flow)->game_mode;
    for (int t = 0; t < 2; t++) {
        setup->teams[t].club = t;
        setup->teams[t].control = CONTROL_AI;
        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            setup->teams[t].batting_order[i] = i;
        }
        memset(setup->teams[t].contest_line_up, -1, sizeof(setup->teams[t].contest_line_up));
    }
    setup->half_innings_in_period = 4;
    setup->contest_pairs = 5;
}

// A pause inside a match: its clubs, controls and orders as the scoreboard holds them. A contest round's line-ups
// are chosen afresh: five pairs in the first round, three in each round after it.
static void begin_setup_from_scoreboard(GameSetup* setup, MatchFlow flow, const Scoreboard* sb)
{
    begin_new_match_setup(setup, flow);
    for (int t = 0; t < 2; t++) {
        setup->teams[t].club = sb->teams[t].value - 1;
        setup->teams[t].control = sb->teams[t].control;
        memcpy(setup->teams[t].batting_order, sb->teams[t].batter_order, sizeof(setup->teams[t].batting_order));
    }
    setup->half_innings_in_period = sb->half_innings_in_period;
    setup->hutunkeitto_winner = sb->hutunkeitto_winner;
    setup->contest_pairs = (sb->period == 4) ? 5 : 3;
}

static void enter_flow_step(MenuData* menuData, StateInfo* stateInfo, InputRouter* inputRouter)
{
    const MatchFlowSpec* spec = match_flow_spec(menuData->flow);
    const MatchFlowStep step = spec->steps[menuData->flow_step];
    show_screen(menuData, step.screen, stateInfo, inputRouter);
    switch (step.screen) {
    case MENU_STAGE_MATCHUP:
        enter_matchup(&menuData->matchup, &menuData->setup, stateInfo->match_roster_count);
        break;
    case MENU_STAGE_SIDE_SELECT: {
        SideSelectSide fixed = SIDE_SELECT_CENTER;
        if (menuData->flow == MATCH_FLOW_SEASON_FIXTURE) {
            fixed = team_is_ai(menuData->setup.teams[0].control) ? SIDE_SELECT_RIGHT : SIDE_SELECT_LEFT;
        }
        enter_side_select(&menuData->side_select, fixed);
        break;
    }
    case MENU_STAGE_BATTING_ORDER:
        enter_batting_order(&menuData->batting_order, step.team, &menuData->setup, stateInfo->match_rosters);
        break;
    case MENU_STAGE_CONTEST_LINE_UP:
        enter_contest_line_up(&menuData->contest_line_up, step.team, &menuData->setup, stateInfo->match_rosters);
        break;
    case MENU_STAGE_HUTUNKEITTO:
        enter_hutunkeitto(&menuData->hutunkeitto, spec->toss, &menuData->setup);
        break;
    case MENU_STAGE_PERIOD_SUMMARY:
        enter_period_summary(&menuData->period_summary, menuData->flow, stateInfo->rules);
        break;
    default:
        break;
    }
}

// A step leaves its choice in the setup when it is done with. Back leaves it as the step found it.
static void finish_flow_step(MenuData* menuData, InputRouter* inputRouter)
{
    switch (menuData->stage) {
    case MENU_STAGE_MATCHUP:
        finish_matchup(&menuData->matchup, &menuData->setup);
        break;
    case MENU_STAGE_SIDE_SELECT:
        finish_side_select(&menuData->side_select, inputRouter, &menuData->setup);
        break;
    case MENU_STAGE_BATTING_ORDER:
        finish_batting_order(&menuData->batting_order, &menuData->setup);
        break;
    case MENU_STAGE_CONTEST_LINE_UP:
        finish_contest_line_up(&menuData->contest_line_up, &menuData->setup);
        break;
    case MENU_STAGE_HUTUNKEITTO:
        finish_hutunkeitto(&menuData->hutunkeitto, &menuData->setup);
        break;
    default:
        break;
    }
}

static void start_match(MenuData* menuData, StateInfo* stateInfo, MenuInfo* menuInfo, unsigned int* rng_seed)
{
    menuData->setup.launch_type = match_flow_spec(menuData->flow)->launch;
    launch_game_from_menu(stateInfo, &menuData->setup, rng_seed);
    if (menuData->stage == MENU_STAGE_HUTUNKEITTO) stateInfo->entrance = ENTRANCE_TOSS;
    menuInfo->mode = MENU_ENTRY_NORMAL;
}

// Shows the first step from `step` on that someone plays. A team's step the AI plays is applied as it opens,
// without being shown; past the last step, the match starts.
static void show_flow_from(
    MenuData* menuData, int step, StateInfo* stateInfo, MenuInfo* menuInfo, InputRouter* inputRouter,
    unsigned int* rng_seed
)
{
    const MatchFlowSpec* spec = match_flow_spec(menuData->flow);
    for (menuData->flow_step = step; menuData->flow_step < spec->count; menuData->flow_step++) {
        enter_flow_step(menuData, stateInfo, inputRouter);
        if (match_flow_step_is_played(spec->steps[menuData->flow_step], &menuData->setup)) return;
        finish_flow_step(menuData, inputRouter);
    }
    start_match(menuData, stateInfo, menuInfo, rng_seed);
}

static void start_flow(
    MenuData* menuData, MatchFlow flow, StateInfo* stateInfo, MenuInfo* menuInfo, InputRouter* inputRouter,
    unsigned int* rng_seed
)
{
    menuData->flow = flow;
    show_flow_from(menuData, 0, stateInfo, menuInfo, inputRouter, rng_seed);
}

// Back from a step: the nearest step before it that someone plays, else out of the flow where its table says.
static void step_back_in_flow(MenuData* menuData, StateInfo* stateInfo, InputRouter* inputRouter)
{
    const MatchFlowSpec* spec = match_flow_spec(menuData->flow);
    const int before = match_flow_played_before(menuData->flow, menuData->flow_step, &menuData->setup);
    if (before >= 0) {
        menuData->flow_step = before;
        enter_flow_step(menuData, stateInfo, inputRouter);
    } else if (match_flow_can_leave(menuData->flow)) {
        show_screen(menuData, spec->leave_to, stateInfo, inputRouter);
    }
}

// =============================================================================
// What each screen's result opens
// =============================================================================

static void front_chose(
    MenuData* menuData, StateInfo* stateInfo, MenuInfo* menuInfo, InputRouter* inputRouter, unsigned int* rng_seed
)
{
    const FrontItem item = front_menu_chosen(&menuData->front_menu);
    switch (item) {
    case FRONT_ITEM_PLAY:
    case FRONT_ITEM_CONTEST: {
        const MatchFlow flow = (item == FRONT_ITEM_PLAY) ? MATCH_FLOW_QUICK_MATCH : MATCH_FLOW_CONTEST;
        match_rosters_from_catalog(stateInfo);
        begin_new_match_setup(&menuData->setup, flow);
        start_flow(menuData, flow, stateInfo, menuInfo, inputRouter, rng_seed);
        break;
    }
    case FRONT_ITEM_SEASON:
        init_season_menu(&menuData->season_menu, stateInfo->season);
        show_screen(menuData, MENU_STAGE_SEASON, stateInfo, inputRouter);
        break;
    case FRONT_ITEM_CLUBS:
        init_clubs_menu(&menuData->clubs_menu, stateInfo->catalog.count);
        show_screen(menuData, MENU_STAGE_CLUBS, stateInfo, inputRouter);
        break;
    case FRONT_ITEM_CONTROLS:
        init_controls_menu(&menuData->controls_menu);
        show_screen(menuData, MENU_STAGE_CONTROLS, stateInfo, inputRouter);
        break;
    case FRONT_ITEM_HELP:
        init_help_menu(&menuData->help_menu);
        show_screen(menuData, MENU_STAGE_HELP, stateInfo, inputRouter);
        break;
    case FRONT_ITEM_QUIT:
        stateInfo->screen = SCREEN_LOADING;
        break;
    case FRONT_ITEM_LANGUAGE:
    case FRONT_ITEM_COUNT:
        break;
    }
}

static void season_fixture_chosen(
    MenuData* menuData, const SeasonMatchLaunch* launch, StateInfo* stateInfo, MenuInfo* menuInfo,
    InputRouter* inputRouter, unsigned int* rng_seed
)
{
    begin_season_fixture(stateInfo, &launch->slot);
    begin_new_match_setup(&menuData->setup, MATCH_FLOW_SEASON_FIXTURE);
    for (int t = 0; t < 2; t++) {
        menuData->setup.teams[t].club = launch->clubs[t];
        menuData->setup.teams[t].control = launch->control[t];
    }
    menuData->setup.half_innings_in_period = launch->innings * 2;
    start_flow(menuData, MATCH_FLOW_SEASON_FIXTURE, stateInfo, menuInfo, inputRouter, rng_seed);
}

// Record and auto-save a completed season fixture once (idempotent across Game Over entry and Continue).
static void record_season_fixture_if_needed(StateInfo* stateInfo, unsigned int* rng_seed)
{
    if (!stateInfo->season_fixture.active || stateInfo->season_fixture.recorded || stateInfo->season == NULL) {
        return;
    }
    const SeasonScheduledSlot slot = season_fixture_slot(&stateInfo->season_fixture);
    season_record_match(
        stateInfo->season, &slot, stateInfo->game_conclusion->winner, &stateInfo->game_conclusion->record
    );
    season_finish_day(stateInfo->season, &slot, rng_seed);
    season_autosave(stateInfo->season);
    if (season_is_finished(stateInfo->season)) {
        season_champions_enshrine(stateInfo->season);
    }
    stateInfo->season_fixture.recorded = 1;
}

// The match is over: a season fixture's result goes into its season, and the menus return to where the match was
// set up from.
static void game_over_continued(
    MenuData* menuData, StateInfo* stateInfo, MenuInfo* menuInfo, InputRouter* inputRouter, unsigned int* rng_seed
)
{
    menuInfo->mode = MENU_ENTRY_NORMAL;
    record_season_fixture_if_needed(stateInfo, rng_seed);
    reset_menu_for_new_game(menuData, stateInfo);
    if (menuData->stage == MENU_STAGE_SEASON && season_is_finished(stateInfo->season)) {
        open_season_ceremony(&menuData->season_menu, stateInfo->season);
    }
    show_screen(menuData, menuData->stage, stateInfo, inputRouter);
}

// The game screen hands the menus a reason: a pause inside the match, its end, or a return to the front.
static void enter_from_game(
    MenuData* menuData, StateInfo* stateInfo, MenuInfo* menuInfo, InputRouter* inputRouter, unsigned int* rng_seed
)
{
    switch (menuInfo->mode) {
    case MENU_ENTRY_NORMAL:
        reset_menu_for_new_game(menuData, stateInfo);
        show_screen(menuData, menuData->stage, stateInfo, inputRouter);
        break;
    case MENU_ENTRY_INTER_PERIOD:
    case MENU_ENTRY_SUPER_INNING:
    case MENU_ENTRY_HOMERUN_CONTEST: {
        const MatchFlow flow = (menuInfo->mode == MENU_ENTRY_INTER_PERIOD)   ? MATCH_FLOW_BETWEEN_PERIODS
                               : (menuInfo->mode == MENU_ENTRY_SUPER_INNING) ? MATCH_FLOW_SUPER_INNING
                                                                             : MATCH_FLOW_CONTEST_ROUND;
        begin_setup_from_scoreboard(&menuData->setup, flow, &stateInfo->rules->scoreboard);
        const int first = menuInfo->period_break_skipped ? 1 : 0;
        menuInfo->period_break_skipped = false;
        menuData->flow = flow;
        show_flow_from(menuData, first, stateInfo, menuInfo, inputRouter, rng_seed);
        break;
    }
    case MENU_ENTRY_GAME_OVER: {
        // Record and auto-save season progress right when the match finishes so closing on the card loses nothing.
        const int winner = stateInfo->game_conclusion->winner;
        const int crowned = stateInfo->season_fixture.active && (winner == 0 || winner == 1) &&
                            stateInfo->season_fixture.crowns_champions[winner];
        record_season_fixture_if_needed(stateInfo, rng_seed);
        // A final the champions have just won flows on into their ceremony, the trophy already on the field: no card.
        if (crowned) {
            game_over_continued(menuData, stateInfo, menuInfo, inputRouter, rng_seed);
        } else {
            show_screen(menuData, MENU_STAGE_GAME_OVER, stateInfo, inputRouter);
        }
        break;
    }
    }
}

// =============================================================================
// The router
// =============================================================================

int init_main_menu(MenuData* menuData, MenuInfo* menuInfo, ResourceManager* rm)
{
    *menuInfo = (MenuInfo){.mode = MENU_ENTRY_NORMAL};

    resource_manager_load_all_menu_assets(rm);
    init_front_menu_state(&menuData->front_menu);
    menuData->stage = MENU_STAGE_FRONT;
    menuData->menu_music_active = 0;

    return 0;
}

static ScreenResult update_screen(
    StateInfo* stateInfo, MenuData* menuData, KeyStates* keyStates, PointerState* pointer, const UiFrame* ui,
    InputRouter* inputRouter, const RawInputState* rawInput, KeyBindings* key_bindings, Language* lang,
    SeasonMatchLaunch* launch, unsigned int* rng_seed
)
{
    switch (menuData->stage) {
    case MENU_STAGE_FRONT:
        return update_front_menu(&menuData->front_menu, keyStates, pointer, ui, lang);
    case MENU_STAGE_MATCHUP:
        return update_matchup_menu(&menuData->matchup, keyStates, pointer, ui, rng_seed);
    case MENU_STAGE_SIDE_SELECT:
        return update_side_select_menu(&menuData->side_select, pointer, inputRouter, ui);
    case MENU_STAGE_BATTING_ORDER:
        return update_batting_order_menu(&menuData->batting_order, keyStates, pointer, ui);
    case MENU_STAGE_CONTEST_LINE_UP:
        return update_contest_line_up_menu(&menuData->contest_line_up, keyStates, pointer, ui);
    case MENU_STAGE_HUTUNKEITTO:
        return update_hutunkeitto_menu(&menuData->hutunkeitto, keyStates, pointer, ui, &menuData->setup, rng_seed);
    case MENU_STAGE_PERIOD_SUMMARY:
        return update_period_summary_menu(keyStates, pointer, ui);
    case MENU_STAGE_GAME_OVER:
        return update_game_over_menu(keyStates, pointer, ui);
    case MENU_STAGE_SEASON:
        return update_season_menu(
            &menuData->season_menu, &stateInfo->season, &stateInfo->catalog, keyStates, pointer, ui,
            lang ? *lang : LANG_FI, launch, rng_seed
        );
    case MENU_STAGE_CLUBS:
        return update_clubs_menu(
            &menuData->clubs_menu, &stateInfo->catalog, keyStates, pointer, ui, lang ? *lang : LANG_FI, rawInput
        );
    case MENU_STAGE_CONTROLS:
        return update_controls_menu(
            &menuData->controls_menu, key_bindings, keyStates, pointer, ui, lang ? *lang : LANG_FI, rawInput
        );
    case MENU_STAGE_HELP:
        return update_help_menu(&menuData->help_menu, keyStates, pointer, ui, lang ? *lang : LANG_FI);
    }
    return SCREEN_STAY;
}

// The back button leaves the screen shown. A pointer reaches every control directly, so it never needs to step out
// of a screen's inner layers the way Back on a pad does; in the Season, the screen is the page shown.
static ScreenResult back_clicked(MenuData* menuData, const UiFrame* ui)
{
    if (menuData->stage == MENU_STAGE_SEASON) return season_menu_back(&menuData->season_menu);
    if (menuData->stage == MENU_STAGE_CLUBS) return clubs_menu_back_clicked(&menuData->clubs_menu, ui);
    return SCREEN_BACK;
}

static void apply_screen_result(
    ScreenResult result, const SeasonMatchLaunch* launch, StateInfo* stateInfo, MenuData* menuData, MenuInfo* menuInfo,
    InputRouter* inputRouter, unsigned int* rng_seed
)
{
    if (result == SCREEN_STAY) return;
    switch (menuData->stage) {
    case MENU_STAGE_FRONT:
        if (result == SCREEN_DONE) front_chose(menuData, stateInfo, menuInfo, inputRouter, rng_seed);
        break;
    case MENU_STAGE_MATCHUP:
    case MENU_STAGE_SIDE_SELECT:
    case MENU_STAGE_BATTING_ORDER:
    case MENU_STAGE_CONTEST_LINE_UP:
    case MENU_STAGE_PERIOD_SUMMARY:
        if (result == SCREEN_DONE) {
            finish_flow_step(menuData, inputRouter);
            show_flow_from(menuData, menuData->flow_step + 1, stateInfo, menuInfo, inputRouter, rng_seed);
        } else {
            step_back_in_flow(menuData, stateInfo, inputRouter);
        }
        break;
    case MENU_STAGE_HUTUNKEITTO:
        if (result == SCREEN_DONE) {
            finish_flow_step(menuData, inputRouter);
            show_flow_from(menuData, menuData->flow_step + 1, stateInfo, menuInfo, inputRouter, rng_seed);
        } else {
            // Exiting from hutunkeitto's Pause card leaves the match cleanly (never rewinds to Batting Order).
            menuInfo->mode = MENU_ENTRY_NORMAL;
            reset_menu_for_new_game(menuData, stateInfo);
            show_screen(menuData, menuData->stage, stateInfo, inputRouter);
        }
        break;
    case MENU_STAGE_GAME_OVER:
        if (result == SCREEN_DONE) game_over_continued(menuData, stateInfo, menuInfo, inputRouter, rng_seed);
        break;
    case MENU_STAGE_SEASON:
        if (result == SCREEN_DONE) {
            season_fixture_chosen(menuData, launch, stateInfo, menuInfo, inputRouter, rng_seed);
        } else {
            show_screen(menuData, MENU_STAGE_FRONT, stateInfo, inputRouter);
        }
        break;
    case MENU_STAGE_CLUBS:
        // Copying or deleting a club moves the catalog; the match view follows it.
        match_rosters_from_catalog(stateInfo);
        show_screen(menuData, MENU_STAGE_FRONT, stateInfo, inputRouter);
        break;
    case MENU_STAGE_CONTROLS:
    case MENU_STAGE_HELP:
        show_screen(menuData, MENU_STAGE_FRONT, stateInfo, inputRouter);
        break;
    }
}

void update_main_menu(
    StateInfo* stateInfo, MenuData* menuData, MenuInfo* menuInfo, KeyStates* keyStates, PointerState* pointer,
    const UiFrame* ui, InputRouter* inputRouter, const RawInputState* rawInput, KeyBindings* key_bindings,
    Language* lang, unsigned int* rng_seed
)
{
    if (stateInfo->change_screen == 1) {
        stateInfo->change_screen = 0;
        stateInfo->updated = 1;
        menuData->menu_music_active = 0;
        enter_from_game(menuData, stateInfo, menuInfo, inputRouter, rng_seed);
    } else {
        SeasonMatchLaunch launch;
        memset(&launch, 0, sizeof(launch));
        const ScreenResult result = (menu_screen_has_back(menuData) && ui_back_clicked(pointer, ui))
                                        ? back_clicked(menuData, ui)
                                        : update_screen(
                                              stateInfo, menuData, keyStates, pointer, ui, inputRouter, rawInput,
                                              key_bindings, lang, &launch, rng_seed
                                          );
        apply_screen_result(result, &launch, stateInfo, menuData, menuInfo, inputRouter, rng_seed);
    }
    sync_menu_music(menuData, stateInfo);
    // A screen never acts on the edge that opened it: the key or click that changed the screen is spent.
    clear_released_keys(keyStates);
    pointer_clear_edges(pointer);
    if (inputRouter != NULL) {
        input_router_clear_edges(inputRouter);
    }
}

void draw_main_menu(
    const MenuData* menuData, const TeamCatalog* catalog, const TeamData* team_data, int num_teams,
    const Season* season, const GameConclusion* conclusion, int season_fixture_active, Stadium* stadium,
    float backdrop_seconds, double alpha, const PointerState* pointer, const InputRouter* inputRouter,
    const KeyBindings* key_bindings, Language lang, ResourceManager* rm, const UiFrame* ui, const ScreenGeometry* screen
)
{
    // The backdrops' clock at the moment drawn, a fraction of a tick past the last one, so they move at frame rate.
    backdrop_seconds += (float)alpha * ((float)UPDATE_INTERVAL / 1000.0f);
    const MatchTeams teams = {team_data, num_teams, {menuData->setup.teams[0].club, menuData->setup.teams[1].club}};
    switch (menuData->stage) {
    case MENU_STAGE_FRONT:
        draw_front_menu(&menuData->front_menu, pointer, ui, screen, lang, rm);
        break;
    case MENU_STAGE_CLUBS:
        draw_clubs_menu(&menuData->clubs_menu, catalog->teams, catalog->count, pointer, ui, screen, lang, rm);
        break;
    case MENU_STAGE_CONTROLS:
        draw_controls_menu(&menuData->controls_menu, inputRouter, key_bindings, pointer, ui, screen, lang, rm);
        break;
    case MENU_STAGE_HELP:
        draw_help_menu(&menuData->help_menu, pointer, ui, screen, lang, rm);
        break;
    case MENU_STAGE_MATCHUP:
        draw_matchup_menu(&menuData->matchup, team_data, pointer, ui, screen, lang, rm);
        break;
    case MENU_STAGE_SIDE_SELECT:
        draw_side_select_menu(
            &menuData->side_select, &menuData->setup, &teams, pointer, inputRouter, key_bindings, ui, screen, lang, rm
        );
        break;
    case MENU_STAGE_BATTING_ORDER:
        draw_batting_order_menu(&menuData->batting_order, &teams, pointer, ui, screen, lang, rm);
        break;
    case MENU_STAGE_CONTEST_LINE_UP:
        draw_contest_line_up_menu(&menuData->contest_line_up, &teams, pointer, ui, screen, lang, rm);
        break;
    case MENU_STAGE_HUTUNKEITTO:
        draw_hutunkeitto_menu(
            &menuData->hutunkeitto, &teams, menuData->setup.teams[0].control, menuData->setup.teams[1].control,
            season_fixture_active, stadium, backdrop_seconds, pointer, ui, screen, lang, rm
        );
        break;
    case MENU_STAGE_PERIOD_SUMMARY:
        begin_2d_render(screen);
        draw_period_summary_menu(&menuData->period_summary, team_data, num_teams, STR_CONTINUE, pointer, ui, lang);
        break;
    case MENU_STAGE_GAME_OVER:
        draw_game_over_menu(conclusion, team_data, num_teams, pointer, ui, screen, lang);
        break;
    case MENU_STAGE_SEASON:
        draw_season_menu(
            &menuData->season_menu, season, catalog->teams, catalog->count, stadium, alpha, pointer, ui, screen, lang,
            rm
        );
        break;
    }
    // One back button, drawn by the router exactly when the screen has somewhere to go back to.
    if (menu_screen_has_back(menuData)) {
        ui_draw_back_button(pointer, ui, lang);
    }
}

int clean_main_menu(void)
{
    return 0;
}
