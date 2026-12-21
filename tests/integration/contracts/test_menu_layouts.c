#include "all_contracts.h"
#include "batting_order_menu.h"
#include "contest_line_up_menu.h"
#include "font.h"
#include "help_menu.h"
#include "hutunkeitto_menu.h"
#include "matchup_menu.h"
#include "menu_inputs.h"
#include "scenario_builder.h"
#include "season_entry_menu.h"
#include "season_pick_menu.h"
#include "side_select_menu.h"
#include "test_frames.h"
#include "test_helpers.h"
#include <stdio.h>
#include <string.h>

// The menu screens that answer to their frame, on every window and every hand-held screen at once: each control is big
// enough for its pointer, inside the picture and clear of the others, a press on it is that control's, and the arrows
// reach every one of them, whichever way the layout folded.

typedef struct {
    const char* name;
    int width_px;
    int height_px;
    float px_per_reference;
    UiPointerPrecision pointer;
} Window;

static const Window WINDOWS[] = {
    {"desktop", 1920, 1080, 1.0f, UI_POINTER_FINE},
    {"laptop", 1366, 768, 1.0f, UI_POINTER_FINE},
    {"ultrawide", 2560, 1080, 1.0f, UI_POINTER_FINE},
    {"4:3 window", 1024, 768, 1.0f, UI_POINTER_FINE},
    {"small window", 800, 450, 1.0f, UI_POINTER_FINE},
    {"tablet", 2112, 1320, 1.65f, UI_POINTER_COARSE},
    {"tablet upright", 1320, 2112, 1.65f, UI_POINTER_COARSE},
    {"phone", 2424, 1080, 2.625f, UI_POINTER_COARSE},
    {"phone upright", 1080, 2424, 2.625f, UI_POINTER_COARSE},
    {"small phone", 1334, 750, 2.0f, UI_POINTER_COARSE},
    {"small phone upright", 750, 1334, 2.0f, UI_POINTER_COARSE},
    {"phone in a browser's bars", 2280, 930, 3.0f, UI_POINTER_COARSE},
    {"upright in a browser's bars", 1080, 1800, 3.0f, UI_POINTER_COARSE},
};
#define WINDOW_COUNT (int)(sizeof(WINDOWS) / sizeof(WINDOWS[0]))

// The window's frame, with the host's fullscreen button in its corner as a phone has it.
static UiFrame frame_of(const Window* window)
{
    UiFrame ui = test_frame(window->width_px, window->height_px, window->px_per_reference, window->pointer);
    ui.corner = (UiRect){ui.safe.x + ui.safe.w - 88.0f, ui.safe.y + 16.0f, 68.0f, 68.0f};
    return ui;
}

static int overlap(UiRect a, UiRect b)
{
    const float slack = 0.01f;
    return a.x + slack < b.x + b.w && b.x + slack < a.x + a.w && a.y + slack < b.y + b.h && b.y + slack < a.y + a.h;
}

// The first thing wrong with a screen's controls on this frame, or NULL. Back and the corner button are controls too.
static const char* controls_fault(const UiFrame* ui, const UiFocusItem* items, int count)
{
    const UiRect fixed[2] = {ui_back_button_rect(ui), ui->corner};
    const UiRect safe = ui->safe;
    for (int i = 0; i < count; i++) {
        const UiRect r = items[i].rect;
        if (!items[i].enabled) continue;
        if ((r.w < r.h ? r.w : r.h) < ui->metrics.target_floor - 0.01f) return "a control under its pointer's size";
        if (r.x < safe.x || r.y < safe.y || r.x + r.w > safe.x + safe.w + 0.01f || r.y + r.h > safe.y + safe.h + 0.01f)
            return "a control outside the picture";
        if (overlap(r, fixed[0])) return "a control over Back";
        if (overlap(r, fixed[1])) return "a control over the corner button";
        for (int j = i + 1; j < count; j++) {
            if (items[j].enabled && overlap(r, items[j].rect)) return "one control over another";
        }
    }
    return NULL;
}

typedef struct {
    UiFrame ui;
    Language lang;
} Shown;

// How many controls the four arrows reach from where focus opens.
typedef int (*Arrow)(void* state, const Shown* shown, int key);
static int arrows_reach(const void* start, size_t size, int start_focus, const Shown* shown, Arrow arrow)
{
    enum { MOST = 32, STATE_BYTES = 2048 };
    static const int KEYS[4] = {KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT};
    static _Alignas(16) unsigned char queue[MOST][STATE_BYTES];
    static _Alignas(16) unsigned char state[STATE_BYTES];
    int seen[MOST] = {0};
    if (size > STATE_BYTES) return -1;
    memcpy(queue[0], start, size);
    seen[start_focus] = 1;
    int tail = 1;
    for (int head = 0; head < tail; head++) {
        for (int k = 0; k < 4; k++) {
            memcpy(state, queue[head], size);
            const int focus = arrow(state, shown, KEYS[k]);
            if (focus < 0 || focus >= MOST || seen[focus]) continue;
            seen[focus] = 1;
            memcpy(queue[tail++], state, size);
        }
    }
    return tail;
}

static int matchup_arrow(void* s, const Shown* shown, int key)
{
    const KeyStates ks = release_key(0, key);
    unsigned int seed = 1u;
    update_matchup_menu(s, &ks, NULL, &shown->ui, &seed);
    return ((MatchupState*)s)->focus;
}

static int batting_order_arrow(void* s, const Shown* shown, int key)
{
    const KeyStates ks = release_key(0, key);
    update_batting_order_menu(s, &ks, NULL, &shown->ui);
    return ((BattingOrderState*)s)->focus;
}

static int contest_arrow(void* s, const Shown* shown, int key)
{
    const KeyStates ks = release_key(0, key);
    update_contest_line_up_menu(s, &ks, NULL, &shown->ui);
    return ((ContestLineUpState*)s)->focus;
}

static GameSetup a_setup(GameMode mode)
{
    GameSetup setup;
    memset(&setup, 0, sizeof(setup));
    setup.game_mode = mode;
    setup.teams[1].club = 1;
    setup.teams[1].control = CONTROL_AI;
    for (int t = 0; t < 2; t++) {
        for (int i = 0; i < ROSTER_SIZE; i++)
            setup.teams[t].batting_order[i] = i;
        memset(setup.teams[t].contest_line_up, -1, sizeof(setup.teams[t].contest_line_up));
    }
    setup.half_innings_in_period = 4;
    setup.contest_pairs = 5;
    return setup;
}

int test_matchup_lays_out_for_every_screen(void)
{
    init_font();
    char msg[160];
    for (int w = 0; w < WINDOW_COUNT; w++) {
        for (int c = 0; c < 2 * LANG_COUNT; c++) {
            const Shown shown = {frame_of(&WINDOWS[w]), (Language)(c / 2)};
            const GameSetup setup = a_setup(c % 2 ? GAME_MODE_HOMERUN_CONTEST : GAME_MODE_NORMAL);
            MatchupState st;
            enter_matchup(&st, &setup, 12);
            const MatchupLayout at = matchup_layout(&st, &shown.ui);
            const int rules = st.contest ? 2 : 3;
            UiFocusItem items[MATCHUP_FOCUS_COUNT] = {
                {at.list[0].viewport, 1}, {at.list[1].viewport, 1}, {at.random, 1}, {at.at.way_on, 1}
            };
            for (int i = 0; i < rules; i++)
                items[4 + i] = (UiFocusItem){at.rule[i], 1};
            const char* fault = controls_fault(&shown.ui, items, 4 + rules);
            snprintf(msg, sizeof(msg), "matchup on %s: %s", WINDOWS[w].name, fault ? fault : "");
            ASSERT(fault == NULL, msg);
            snprintf(msg, sizeof(msg), "matchup on %s: Team 1 stands left of Team 2", WINDOWS[w].name);
            ASSERT(at.panel[0].x + at.panel[0].w <= at.panel[1].x && at.panel[0].y == at.panel[1].y, msg);
            snprintf(msg, sizeof(msg), "matchup on %s: a list shows two clubs at the least", WINDOWS[w].name);
            ASSERT(at.list[0].viewport.h >= 2.0f * at.list[0].row_height, msg);
            snprintf(msg, sizeof(msg), "matchup on %s: the arrows reach every control", WINDOWS[w].name);
            ASSERT_EQ(4 + rules, arrows_reach(&st, sizeof(st), st.focus, &shown, matchup_arrow), msg);
        }
    }
    clean_font();
    return TEST_PASSED;
}

// The twelve rows and Continue, for both screens that are a table of players.
static const char* line_up_fault(const LineUpLayout* at, const UiFrame* ui)
{
    const UiScrollState top = {0};
    UiFocusItem items[LINE_UP_FOCUS_COUNT];
    line_up_focus_items(at, &top, LINE_UP_FOCUS_CONTINUE, 1, items);
    if (!items[0].enabled) return "the first player is out of view";
    return controls_fault(ui, items, LINE_UP_FOCUS_COUNT);
}

int test_line_ups_lay_out_for_every_screen(void)
{
    init_font();
    ScenarioContext* ctx = create_scenario();
    char msg[160];
    int in_bar = 0;
    int in_dock = 0;
    for (int w = 0; w < WINDOW_COUNT; w++) {
        for (int lang = 0; lang < LANG_COUNT; lang++) {
            const Shown shown = {frame_of(&WINDOWS[w]), (Language)lang};
            const LineUpLayout order = batting_order_layout(&shown.ui);
            const LineUpLayout contest = contest_line_up_layout(&shown.ui);
            const char* fault = line_up_fault(&order, &shown.ui);
            if (!fault) fault = line_up_fault(&contest, &shown.ui);
            snprintf(msg, sizeof(msg), "line-up on %s: %s", WINDOWS[w].name, fault ? fault : "");
            ASSERT(fault == NULL, msg);
            in_bar += order.at.dock_in_bar;
            in_dock += !order.at.dock_in_bar;

            const GameSetup setup = a_setup(GAME_MODE_NORMAL);
            BattingOrderState bo;
            enter_batting_order(&bo, 0, &setup, ctx->state->match_rosters);
            snprintf(msg, sizeof(msg), "batting order on %s: the arrows reach every control", WINDOWS[w].name);
            ASSERT_EQ(LINE_UP_FOCUS_COUNT, arrows_reach(&bo, sizeof(bo), bo.focus, &shown, batting_order_arrow), msg);
            ContestLineUpState hr;
            memset(&hr, 0, sizeof(hr));
            enter_contest_line_up(&hr, 0, &setup, ctx->state->match_rosters);
            snprintf(msg, sizeof(msg), "contest line-up on %s: the arrows reach every control", WINDOWS[w].name);
            ASSERT_EQ(LINE_UP_FOCUS_COUNT, arrows_reach(&hr, sizeof(hr), hr.focus, &shown, contest_arrow), msg);

            // The first and the last player answer a tap, once the last has been brought into view.
            const KeyStates none = {0};
            const UiGrid* rows = &order.table.rows;
            for (int k = 0; k < 2; k++) {
                const int row = k * (ROSTER_SIZE - 1);
                ui_grid_ensure_visible(&bo.scroll, rows, row);
                const PointerState tap = click_on(ui_grid_item(rows, &bo.scroll, row), POINTER_KIND_TOUCH);
                bo.mark = -1;
                update_batting_order_menu(&bo, &none, &tap, &shown.ui);
                snprintf(msg, sizeof(msg), "batting order on %s: a tap marks the player under it", WINDOWS[w].name);
                ASSERT_EQ(row, bo.mark, msg);
            }
        }
    }
    ASSERT(in_bar > 0 && in_dock > 0, "Continue stands in the bar on some of these screens and in the dock on others");
    cleanup_scenario(ctx);
    clean_font();
    return TEST_PASSED;
}

int test_side_select_and_hutunkeitto_lay_out_for_every_screen(void)
{
    init_font();
    char msg[160];
    InputRouter router;
    input_router_init(&router);
    router.present[INPUT_SRC_TOUCH] = 1;
    router.present[INPUT_SRC_GAMEPAD_0] = 1;
    router.present[INPUT_SRC_KEYBOARD_1] = 1;
    for (int w = 0; w < WINDOW_COUNT; w++) {
        for (int lang = 0; lang < LANG_COUNT; lang++) {
            const UiFrame ui = frame_of(&WINDOWS[w]);
            SideSelectState st;
            enter_side_select(&st, SIDE_SELECT_CENTER);
            const SideSelectLayout at = side_select_layout(&st, &router, &ui);
            UiFocusItem items[12] = {{at.card[0], 1}, {at.card[1], 1}, {at.at.way_on, 1}};
            for (int d = 0; d < 3; d++) {
                items[3 + 3 * d] = (UiFocusItem){at.device[d].left, 1};
                items[4 + 3 * d] = (UiFocusItem){at.device[d].pill, 1};
                items[5 + 3 * d] = (UiFocusItem){at.device[d].right, 1};
            }
            const char* fault = controls_fault(&ui, items, 12);
            snprintf(msg, sizeof(msg), "side select on %s: %s", WINDOWS[w].name, fault ? fault : "");
            ASSERT(fault == NULL, msg);
            ASSERT(at.card[0].x + at.card[0].w <= at.card[1].x, "Team 1's card stands left of Team 2's");

            const HutunkeittoLayout toss = hutunkeitto_layout(&ui);
            const UiFocusItem grip[6] = {{toss.narrower[0], 1}, {toss.ready[0], 1}, {toss.wider[0], 1},
                                         {toss.narrower[1], 1}, {toss.ready[1], 1}, {toss.wider[1], 1}};
            const UiFocusItem choice[2] = {{toss.choice[0], 1}, {toss.choice[1], 1}};
            fault = controls_fault(&ui, grip, 6);
            if (!fault) fault = controls_fault(&ui, choice, 2);
            snprintf(msg, sizeof(msg), "hutunkeitto on %s: %s", WINDOWS[w].name, fault ? fault : "");
            ASSERT(fault == NULL, msg);
        }
    }
    clean_font();
    return TEST_PASSED;
}

static int help_arrow(void* s, const Shown* shown, int key)
{
    const KeyStates ks = release_key(0, key);
    HelpMenuState* help = s;
    const int page = help->page;
    const int focus = help->focus;
    // Scrolling through the page is one step here: press on until focus or the page changes, or nothing moves.
    float scroll;
    do {
        scroll = help->scroll.scroll_y;
        update_help_menu(help, &ks, NULL, &shown->ui, shown->lang);
    } while (help->page == page && help->focus == focus && help->scroll.scroll_y != scroll);
    return help->focus;
}

static SeasonSetupState field_setup; // what the field below is being drawn for
static int field_clubs;
static int field_arrow(void* s, const Shown* shown, int key)
{
    const KeyStates ks = release_key(0, key);
    unsigned int seed = 1u;
    update_season_pick(s, &field_setup, field_clubs, &ks, NULL, &shown->ui, &seed);
    return ((SeasonPickState*)s)->focus;
}

int test_help_and_season_doors_lay_out_for_every_screen(void)
{
    init_font();
    char msg[160];
    for (int w = 0; w < WINDOW_COUNT; w++) {
        for (int l = 0; l < LANG_COUNT; l++) {
            const Shown shown = {frame_of(&WINDOWS[w]), (Language)l};
            for (int page = 0; page < HELP_PAGE_COUNT; page++) {
                const HelpLayout at = help_layout(page, &shown.ui, shown.lang);
                UiFocusItem items[HELP_PAGE_COUNT + 2] = {{at.prev, 1}, {at.at.way_on, 1}};
                for (int t = 0; t < HELP_PAGE_COUNT; t++)
                    items[2 + t] = (UiFocusItem){ui_tab_strip_item_rect(&at.tabs, t), 1};
                const char* fault = controls_fault(&shown.ui, items, HELP_PAGE_COUNT + 2);
                snprintf(msg, sizeof(msg), "help on %s: %s", WINDOWS[w].name, fault ? fault : "");
                ASSERT(fault == NULL, msg);
                snprintf(msg, sizeof(msg), "help on %s: the page shows four lines at the least", WINDOWS[w].name);
                ASSERT(at.page.h >= 4.0f * at.line_h, msg);

                HelpMenuState help;
                init_help_menu(&help);
                help.page = page;
                const int body = at.content_h > at.page.h;
                // The first page has no Previous, but turning the tabs offers it.
                snprintf(msg, sizeof(msg), "help on %s: the arrows reach every control", WINDOWS[w].name);
                const int reached = arrows_reach(&help, sizeof(help), help.focus, &shown, help_arrow);
                ASSERT(reached >= 2 + (page > 0) + body, msg);
            }

            const SeasonEntryLayout door = season_entry_layout(NULL, &shown.ui);
            UiFocusItem choices[SEASON_ENTRY_COUNT];
            for (int i = 0; i < SEASON_ENTRY_COUNT; i++)
                choices[i] = (UiFocusItem){door.item[i], door.item[i].w > 0.0f};
            const char* fault = controls_fault(&shown.ui, choices, SEASON_ENTRY_COUNT);
            snprintf(msg, sizeof(msg), "season entry on %s: %s", WINDOWS[w].name, fault ? fault : "");
            ASSERT(fault == NULL, msg);

            // A field drawn from as many clubs as a catalog holds: the grid scrolls, and every card can be reached.
            for (int count = 12; count <= 20; count += 8) {
                SeasonSetupState setup;
                memset(&setup, 0, sizeof(setup));
                setup.config = season_config_for_preset(SEASON_PRESET_PLAYOFFS, count);
                SeasonPickState pick;
                unsigned int seed = 3u;
                enter_season_pick(&pick, &setup, count, &seed);
                const SeasonPickLayout at = season_pick_layout(count, &shown.ui);
                UiFocusItem items[MAX_LOADED_TEAMS + 2];
                ui_grid_focus_items(&at.cards, &pick.scroll, count, items);
                items[count] = (UiFocusItem){at.random, 1};
                items[count + 1] = (UiFocusItem){at.at.way_on, 1};
                fault = controls_fault(&shown.ui, items, count + 2);
                snprintf(msg, sizeof(msg), "season field on %s: %s", WINDOWS[w].name, fault ? fault : "");
                ASSERT(fault == NULL, msg);

                snprintf(msg, sizeof(msg), "season field on %s: any card can be brought into view", WINDOWS[w].name);
                for (int i = 0; i < count; i++) {
                    ui_grid_ensure_visible(&pick.scroll, &at.cards, i);
                    ASSERT(ui_grid_shows(&at.cards, &pick.scroll, i), msg);
                }
                pick.scroll = (UiScrollState){0};
                field_setup = setup;
                field_clubs = count;
                snprintf(msg, sizeof(msg), "season field on %s: the arrows reach every control", WINDOWS[w].name);
                ASSERT_EQ(count + 2, arrows_reach(&pick, sizeof(pick), pick.focus, &shown, field_arrow), msg);
            }
        }
    }
    clean_font();
    return TEST_PASSED;
}

// Over the field, a result's card, the corner buttons and the way on keep clear of one another, and the way on is where
// every menu has it, so a player clicks from the walk-out to the next line-up without moving.
int test_cards_over_the_field_leave_the_way_on_its_corner(void)
{
    char msg[160];
    for (int w = 0; w < WINDOW_COUNT; w++) {
        UiFrame ui = frame_of(&WINDOWS[w]);
        for (int pause = 0; pause < 2; pause++) {
            if (pause) ui.corner = (UiRect){ui.corner.x - 80.0f, ui.corner.y, ui.corner.w + 80.0f, ui.corner.h};
            const UiRect card = ui_result_card_rect(&ui, 200.0f);
            const UiRect way_on = ui_way_on_rect(&ui);
            snprintf(msg, sizeof(msg), "a card over the field on %s", WINDOWS[w].name);
            ASSERT(!overlap(card, ui.corner) && !overlap(card, way_on) && !overlap(way_on, ui.corner), msg);
            ASSERT(card.x >= ui.safe.x && card.x + card.w <= ui.safe.x + ui.safe.w, msg);
            const UiScaffoldNeeds menu = {.dock_rows = 1};
            const UiRect on_a_menu = ui_scaffold(&ui, &menu).way_on;
            ASSERT(on_a_menu.x == way_on.x && on_a_menu.y == way_on.y, msg);
        }
    }
    return TEST_PASSED;
}
