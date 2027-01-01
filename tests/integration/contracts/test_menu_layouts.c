#include "hud.h"
#include "result_card.h"
#include "all_contracts.h"
#include "batting_order_menu.h"
#include "clubs_menu.h"
#include "contest_line_up_menu.h"
#include "controls_menu.h"
#include "fill_player_data.h"
#include "font.h"
#include "help_menu.h"
#include "hutunkeitto_menu.h"
#include "matchup_menu.h"
#include "menu_inputs.h"
#include "scenario_builder.h"
#include "season_champions_menu.h"
#include "season_entry_menu.h"
#include "season_hub_menu.h"
#include "season_pick_menu.h"
#include "season_setup_menu.h"
#include "season_slots_menu.h"
#include "side_select_menu.h"
#include "test_frames.h"
#include "test_helpers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The menu screens that answer to their frame, on every window and every hand-held screen at once: each control is big
// enough for its pointer, inside the picture and clear of the others, a press on it is that control's, and the arrows
// reach every one of them, whichever way the layout folded.

typedef struct {
    const char* name;
    int width_px;
    int height_px;
    float px_per_reference;
    ScreenInsets unsafe;
    UiPointerPrecision pointer;
} Window;

static const Window WINDOWS[] = {
    {"desktop", 1920, 1080, 1.0f, {0}, UI_POINTER_FINE},
    {"laptop", 1366, 768, 1.0f, {0}, UI_POINTER_FINE},
    {"ultrawide", 2560, 1080, 1.0f, {0}, UI_POINTER_FINE},
    {"4:3 window", 1024, 768, 1.0f, {0}, UI_POINTER_FINE},
    {"small window", 800, 450, 1.0f, {0}, UI_POINTER_FINE},
    {"tablet", 2112, 1320, 1.65f, {0}, UI_POINTER_COARSE},
    {"tablet upright", 1320, 2112, 1.65f, {0}, UI_POINTER_COARSE},
    {"phone", 2424, 1080, 2.625f, {40.0f, 0.0f, 0.0f, 0.0f}, UI_POINTER_COARSE},
    {"phone upright", 1080, 2424, 2.625f, {0.0f, 40.0f, 0.0f, 0.0f}, UI_POINTER_COARSE},
    {"small phone", 1334, 750, 2.0f, {0}, UI_POINTER_COARSE},
    {"small phone upright", 750, 1334, 2.0f, {0}, UI_POINTER_COARSE},
    {"phone in a browser's bars", 2280, 930, 3.0f, {0}, UI_POINTER_COARSE},
    {"upright in a browser's bars", 1080, 1800, 3.0f, {0}, UI_POINTER_COARSE},
};
#define WINDOW_COUNT (int)(sizeof(WINDOWS) / sizeof(WINDOWS[0]))

static ScreenGeometry readable_of(const Window* window)
{
    const ScreenGeometry design =
        screen_geometry((ScreenSurface){window->width_px, window->height_px, window->px_per_reference, window->unsafe});
    return screen_readable(&design, ui_least_unit(window->pointer));
}

// The window's frame, with the host's fullscreen button in its corner as a phone has it.
static UiFrame frame_of(const Window* window)
{
    const ScreenGeometry readable = readable_of(window);
    UiFrame ui = ui_frame(&readable, window->pointer);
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
    enum { MOST = 128 };
    static const int KEYS[4] = {KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT};
    unsigned char* queue = malloc(size * MOST);
    unsigned char* state = malloc(size);
    if (!queue || !state || start_focus < 0 || start_focus >= MOST) {
        free(queue);
        free(state);
        return -1;
    }
    int seen[MOST] = {0};
    memcpy(queue, start, size);
    seen[start_focus] = 1;
    int tail = 1;
    for (int head = 0; head < tail; head++) {
        for (int k = 0; k < 4; k++) {
            memcpy(state, queue + (size_t)head * size, size);
            const int focus = arrow(state, shown, KEYS[k]);
            if (focus < 0 || focus >= MOST || seen[focus]) continue;
            seen[focus] = 1;
            memcpy(queue + (size_t)tail * size, state, size);
            tail++;
        }
    }
    free(state);
    free(queue);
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
            ASSERT(
                !overlap(toss.question, ui.corner) && !overlap(toss.question, toss.choice[0]) &&
                    !overlap(toss.question, toss.choice[1]),
                "hutunkeitto question clears corner and choice buttons"
            );
            ASSERT(
                toss.chooser.y >= ui.safe.y && toss.chooser.y + toss.chooser.h <= ui.safe.y + ui.safe.h + 0.01f &&
                    !overlap(toss.chooser, toss.choice[0]) && !overlap(toss.chooser, toss.choice[1]),
                "super-inning chooser line stays inside safe and clear of choice buttons"
            );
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

static int season_setup_arrow(void* s, const Shown* shown, int key)
{
    const KeyStates ks = release_key(0, key);
    update_season_setup(s, 12, &ks, NULL, &shown->ui, shown->lang);
    return ((SeasonSetupState*)s)->focus;
}

int test_season_setup_lays_out_for_every_screen(void)
{
    init_font();
    char msg[160];
    int saw_wide = 0;
    int saw_narrow = 0;
    for (int w = 0; w < WINDOW_COUNT; w++) {
        for (int l = 0; l < LANG_COUNT; l++) {
            const Shown shown = {frame_of(&WINDOWS[w]), (Language)l};
            for (int po = 0; po < 2; po++) {
                SeasonSetupState st;
                enter_season_setup(&st, 12);
                if (po) {
                    st.preset = SEASON_PRESET_PLAYOFFS;
                    st.config = season_config_for_preset(SEASON_PRESET_PLAYOFFS, 12);
                }
                const SeasonSetupLayout at = season_setup_layout(&st, 12, &shown.ui, shown.lang);
                saw_wide += at.wide;
                saw_narrow += !at.wide;

                // All top-level non-scrolled controls + visible rule pills inside viewport must be clean.
                UiFocusItem items[32];
                int n = 0;
                for (int t = 0; t < SEASON_PRESET_COUNT; t++)
                    items[n++] = (UiFocusItem){ui_tab_strip_item_rect(&at.presets, t), 1};
                items[n++] = (UiFocusItem){at.at.way_on, 1};
                if (at.wide) {
                    items[n++] = (UiFocusItem){at.club_list.viewport, 1};
                } else {
                    items[n++] = ui_scroll_focus_item(at.rules_viewport, at.club_row.choice[0], 1, 0);
                }
                const UiChoiceRow* rows[5] = {&at.format, &at.rounds, &at.playoff_clubs, &at.series, &at.innings};
                for (int r = 0; r < 5; r++) {
                    for (int c = 0; c < rows[r]->count; c++)
                        items[n++] = ui_scroll_focus_item(at.rules_viewport, rows[r]->choice[c], 1, 0);
                }
                const char* fault = controls_fault(&shown.ui, items, n);
                snprintf(msg, sizeof(msg), "season setup on %s: %s", WINDOWS[w].name, fault ? fault : "");
                ASSERT(fault == NULL, msg);

                // Every choice pill (even scrolled ones) must be at least target_floor tall and wide.
                for (int r = 0; r < 5; r++) {
                    for (int c = 0; c < rows[r]->count; c++) {
                        const UiRect rc = rows[r]->choice[c];
                        const float side = rc.w < rc.h ? rc.w : rc.h;
                        snprintf(msg, sizeof(msg), "season setup pill size on %s", WINDOWS[w].name);
                        ASSERT(side >= shown.ui.metrics.target_floor - 0.01f, msg);
                    }
                }

                // Arrows reach every control in the active format (17 in full season, 14 in playoffs-only).
                const int expected = po ? 14 : 17;
                snprintf(msg, sizeof(msg), "season setup on %s: arrows reach every control", WINDOWS[w].name);
                ASSERT_EQ(expected, arrows_reach(&st, sizeof(st), st.focus, &shown, season_setup_arrow), msg);

                // Narrow club picker subview holds a valid full-size club list.
                if (!at.wide && po == 0) {
                    st.picking_club = 1;
                    const SeasonSetupLayout pick = season_setup_layout(&st, 12, &shown.ui, shown.lang);
                    const UiFocusItem list_only[1] = {{pick.club_list.viewport, 1}};
                    fault = controls_fault(&shown.ui, list_only, 1);
                    snprintf(msg, sizeof(msg), "season setup picker on %s: %s", WINDOWS[w].name, fault ? fault : "");
                    ASSERT(fault == NULL, msg);
                }
            }
        }
    }
    ASSERT(saw_wide > 0 && saw_narrow > 0, "season setup tests both wide and narrow layouts");
    clean_font();
    return TEST_PASSED;
}

static int season_slots_arrow(void* s, const Shown* shown, int key)
{
    const KeyStates ks = release_key(0, key);
    Season* season = NULL;
    update_season_slots(s, &season, &ks, NULL, &shown->ui, shown->lang);
    return ((SeasonSlotsState*)s)->focus;
}

int test_season_load_and_champions_lay_out_for_every_screen(void)
{
    init_font();
    char msg[160];
    int slots_wide = 0, slots_narrow = 0;
    int champs_wide = 0, champs_narrow = 0;
    SeasonSlotsState* slots = calloc(1, sizeof(*slots));
    ASSERT_NOT_NULL(slots, "allocate SeasonSlotsState");

    for (int w = 0; w < WINDOW_COUNT; w++) {
        for (int l = 0; l < LANG_COUNT; l++) {
            const Shown shown = {frame_of(&WINDOWS[w]), (Language)l};

            // Populated Load list: 5 readable saves + 1 unreadable save at the end (11 enabled controls).
            memset(slots, 0, sizeof(*slots));
            slots->count = 6;
            slots->confirm_delete = -1;
            slots->write_status = WRITE_COMPLETE;
            for (int i = 0; i < 6; i++) {
                slots->info[i].status = (i < 5) ? SEASON_LOAD_OK : SEASON_LOAD_INVALID;
                snprintf(slots->info[i].user_club_name, sizeof(slots->info[i].user_club_name), "Club %d", i + 1);
            }
            const SeasonSlotsLayout sl = season_slots_layout(slots->count, &shown.ui, shown.lang);
            slots_wide += sl.wide_card;
            slots_narrow += !sl.wide_card;

            UiFocusItem items[12];
            for (int i = 0; i < 6; i++) {
                const UiRect lr = season_slots_load_rect(&sl, 0.0f, i);
                const UiRect dr = season_slots_delete_rect(&sl, 0.0f, i);
                items[i * 2] = ui_scroll_focus_item(sl.viewport, lr, i < 5, 0);
                items[i * 2 + 1] = ui_scroll_focus_item(sl.viewport, dr, 1, 0);
                snprintf(msg, sizeof(msg), "season load card size on %s", WINDOWS[w].name);
                ASSERT((lr.w < lr.h ? lr.w : lr.h) >= shown.ui.metrics.target_floor - 0.01f, msg);
                ASSERT((dr.w < dr.h ? dr.w : dr.h) >= shown.ui.metrics.target_floor - 0.01f, msg);
                ASSERT(!overlap(lr, dr), "load card and delete button never overlap");
            }
            const char* fault = controls_fault(&shown.ui, items, 12);
            snprintf(msg, sizeof(msg), "season load on %s: %s", WINDOWS[w].name, fault ? fault : "");
            ASSERT(fault == NULL, msg);
            snprintf(msg, sizeof(msg), "season load on %s: arrows reach every enabled control", WINDOWS[w].name);
            ASSERT_EQ(11, arrows_reach(slots, sizeof(*slots), slots->focus, &shown, season_slots_arrow), msg);

            // Champions cards: 8 rows stay inside the safe area and scroll cleanly.
            const SeasonChampionsLayout cl = season_champions_layout(8, &shown.ui);
            champs_wide += cl.wide_card;
            champs_narrow += !cl.wide_card;
            const UiRect first_row = season_champions_row_rect(&cl, 0.0f, 0);
            snprintf(msg, sizeof(msg), "season champions on %s: first card inside viewport", WINDOWS[w].name);
            ASSERT(
                first_row.x >= shown.ui.safe.x &&
                    first_row.x + first_row.w <= shown.ui.safe.x + shown.ui.safe.w + 0.01f,
                msg
            );
            ASSERT(first_row.y >= shown.ui.safe.y && !overlap(first_row, ui_back_button_rect(&shown.ui)), msg);
            ASSERT(!overlap(first_row, shown.ui.corner), msg);
        }
    }
    free(slots);
    ASSERT(slots_wide > 0 && slots_narrow > 0, "season load tests both wide and narrow cards");
    ASSERT(champs_wide > 0 && champs_narrow > 0, "season champions tests both wide and narrow cards");
    clean_font();
    return TEST_PASSED;
}

static const Season* hub_test_season;
static int season_hub_arrow(void* s, const Shown* shown, int key)
{
    SeasonHubState* hub = s;
    const KeyStates ks = release_key(0, key);
    const SeasonHubTab tab = hub->tab;
    const int focus = hub->focus;
    float scroll;
    do {
        scroll = hub->scroll.scroll_y;
        update_season_hub(hub, hub_test_season, &ks, NULL, &shown->ui, shown->lang);
    } while (hub->tab == tab && hub->focus == focus && hub->scroll.scroll_y != scroll);
    return hub->focus;
}

int test_season_hub_lays_out_for_every_screen(void)
{
    init_font();
    TeamCatalog cat = {0};
    ASSERT_EQ(0, fill_player_data(&cat, "data/teams.xml"), "load shipped 12-club catalog");
    char msg[160];
    unsigned int seed = 42u;
    const SeasonConfig full_cfg = {
        .regular_format = SEASON_REGULAR_SHORTENED, .playoff_teams = 8, .wins_to_advance = 2, .innings_per_period = 2
    };
    Season* full = season_create(&full_cfg, cat.teams, cat.count, NULL, 0, 0, &seed);
    ASSERT_NOT_NULL(full, "create 12-club full season");

    int banner_wide = 0, banner_narrow = 0;
    int bracket_wide = 0, bracket_narrow = 0;
    for (int w = 0; w < WINDOW_COUNT; w++) {
        for (int l = 0; l < LANG_COUNT; l++) {
            const Shown shown = {frame_of(&WINDOWS[w]), (Language)l};
            for (int t = 0; t < SEASON_HUB_TAB_COUNT; t++) {
                SeasonHubState hub;
                enter_season_hub(&hub, full);
                hub.tab = (SeasonHubTab)t;
                if (t == SEASON_HUB_TAB_SCHEDULE && full->num_regular_rounds > 2) hub.day_view = 1;
                const SeasonHubLayout at = season_hub_layout(&hub, full, &shown.ui, shown.lang);
                banner_wide += at.banner_wide;
                banner_narrow += !at.banner_wide;
                if (t == SEASON_HUB_TAB_PLAYOFFS) {
                    bracket_wide += at.bracket_wide;
                    bracket_narrow += !at.bracket_wide;
                }

                UiFocusItem items[16];
                int n = 0;
                for (int i = 0; i < at.tabs.count; i++)
                    items[n++] = (UiFocusItem){ui_tab_strip_item_rect(&at.tabs, i), 1};
                items[n++] = (UiFocusItem){at.save, 1};
                items[n++] = (UiFocusItem){at.at.way_on, 1};
                if (t == SEASON_HUB_TAB_SCHEDULE) {
                    items[n++] = (UiFocusItem){at.sched_prev, 1};
                    items[n++] = (UiFocusItem){at.sched_next, 1};
                } else if (t == SEASON_HUB_TAB_STATS) {
                    items[n++] = (UiFocusItem){at.stats_batters, 1};
                    items[n++] = (UiFocusItem){at.stats_runners, 1};
                }
                const char* fault = controls_fault(&shown.ui, items, n);
                snprintf(msg, sizeof(msg), "season hub tab %d on %s: %s", t, WINDOWS[w].name, fault ? fault : "");
                ASSERT(fault == NULL, msg);
                ASSERT(!overlap(at.banner, at.panel), "banner and tab panel never overlap");

                // Every active tab's controls are reachable with arrows without switching tabs.
                hub_test_season = full;
                const int has_scroll = ui_scroll_max_offset(at.content_h, at.viewport.h) > 0.0f;
                const int extras = (t == SEASON_HUB_TAB_SCHEDULE || t == SEASON_HUB_TAB_STATS) ? 2 : 0;
                const int expected = 3 + has_scroll + extras; // tabs, save, main + optional body + tab buttons
                const int reached = arrows_reach(&hub, sizeof(hub), hub.focus, &shown, season_hub_arrow);
                snprintf(msg, sizeof(msg), "season hub tab %d on %s: arrows reach every control", t, WINDOWS[w].name);
                ASSERT(reached >= expected, msg);
            }
        }
    }
    ASSERT(banner_wide > 0 && banner_narrow > 0, "hub tests both wide and narrow banners");
    ASSERT(bracket_wide > 0 && bracket_narrow > 0, "hub tests both wide and stacked playoff brackets");
    season_destroy(full);
    clean_player_data(&cat);
    clean_font();
    return TEST_PASSED;
}

// Whichever day the Schedule opens on, and however few of its matches the screen holds, the player's own match is
// in view, whole: on a phone held sideways a day scrolls, and the player's match may be its last. Previous and Next
// page through every day of every kind of season, the regular rounds and the playoffs alike.
int test_season_schedule_pages_every_day_with_the_players_match_in_view(void)
{
    init_font();
    TeamCatalog cat = {0};
    ASSERT_EQ(0, fill_player_data(&cat, "data/teams.xml"), "load shipped 12-club catalog");
    const KeyStates next_tab = release_key(0, KEY_PLUS);
    const KeyStates act = release_key(0, KEY_2);
    char msg[160];
    int scrolled = 0;
    const SeasonRegularFormat formats[2] = {SEASON_REGULAR_SHORTENED, SEASON_REGULAR_NONE};
    for (int f = 0; f < 2; f++) {
        unsigned int seed = 42u;
        const SeasonConfig cfg = {
            .regular_format = formats[f], .playoff_teams = 8, .wins_to_advance = 2, .innings_per_period = 2
        };
        Season* season = season_create(&cfg, cat.teams, cat.count, NULL, 0, 0, &seed);
        ASSERT_NOT_NULL(season, "create 12-club season");
        while (!season_is_finished(season))
            season_finish_day(season, NULL, &seed);
        const int days = season_day_count(season);
        ASSERT(days >= season->num_regular_rounds + 6, "three playoff stages of at least two days each");
        for (int w = 0; w < WINDOW_COUNT; w++) {
            const UiFrame ui = frame_of(&WINDOWS[w]);
            SeasonHubState hub;
            enter_season_hub(&hub, season);
            while (hub.tab != SEASON_HUB_TAB_SCHEDULE)
                update_season_hub(&hub, season, &next_tab, NULL, &ui, LANG_FI);
            ASSERT_EQ(days - 1, hub.day_view, "a finished season's Schedule opens on its last day");
            for (int day = days - 1; day >= 0; day--) {
                ASSERT_EQ(day, hub.day_view, "Previous goes back one day");
                const SeasonDay shown = season_day(season, day);
                const SeasonHubLayout at = season_hub_layout(&hub, season, &ui, LANG_FI);
                for (int i = 0; i < shown.count; i++) {
                    if (shown.matches[i].club_a != season->user_club && shown.matches[i].club_b != season->user_club)
                        continue;
                    const float top = at.viewport.y + (float)i * (at.row_h + at.row_gap) - hub.scroll.scroll_y;
                    snprintf(msg, sizeof(msg), "day %d on %s: the player's match is in view", day + 1, WINDOWS[w].name);
                    ASSERT(
                        top >= at.viewport.y - 0.01f && top + at.row_h <= at.viewport.y + at.viewport.h + 0.01f, msg
                    );
                    scrolled += hub.scroll.scroll_y > 0.0f;
                }
                const ScreenGeometry screen = readable_of(&WINDOWS[w]);
                for (int l = 0; l < LANG_COUNT; l++) {
                    font_audit_reset();
                    draw_season_hub(&hub, season, NULL, &ui, &screen, (Language)l);
                    snprintf(
                        msg, sizeof(msg), "day %d on %s: '%s' is read whole", day + 1, WINDOWS[w].name,
                        font_audit()->first_cut
                    );
                    ASSERT_EQ(0, font_audit()->cut, msg);
                }
                hub.focus = 3; // Previous
                update_season_hub(&hub, season, &act, NULL, &ui, LANG_FI);
            }
            ASSERT_EQ(0, hub.day_view, "the first day is the last one back");
        }
        season_destroy(season);
    }
    ASSERT(scrolled > 0, "some screen had to scroll to show it");
    clean_player_data(&cat);
    clean_font();
    return TEST_PASSED;
}

static int controls_menu_arrow(void* s, const Shown* shown, int key)
{
    const KeyStates ks = release_key(0, key);
    KeyBindings bindings;
    key_config_set_defaults(&bindings);
    RawInputState raw;
    raw_input_clear(&raw);
    update_controls_menu(s, &bindings, &ks, NULL, &shown->ui, shown->lang, &raw);
    return ((ControlsMenuState*)s)->focus;
}

int test_controls_lays_out_for_every_screen(void)
{
    init_font();
    char msg[160];
    int saw_wide = 0, saw_narrow = 0;
    for (int w = 0; w < WINDOW_COUNT; w++) {
        for (int l = 0; l < LANG_COUNT; l++) {
            const Shown shown = {frame_of(&WINDOWS[w]), (Language)l};
            for (int t = 0; t < CONTROLS_TAB_COUNT; t++) {
                ControlsMenuState st;
                init_controls_menu(&st);
                st.tab = (ControlsTab)t;
                st.focus = (t == CONTROLS_TAB_KEYBOARD) ? 1 : 0;
                const ControlsLayout at = controls_layout(&st, &shown.ui, shown.lang);
                saw_wide += at.wide;
                saw_narrow += !at.wide;

                UiFocusItem items[32];
                int n = 0;
                for (int i = 0; i < CONTROLS_TAB_COUNT; i++)
                    items[n++] = (UiFocusItem){ui_tab_strip_item_rect(&at.tabs, i), 1};
                if (t == CONTROLS_TAB_KEYBOARD) {
                    for (int s = 0; s < KEY_BIND_SLOT_COUNT; s++) {
                        items[n++] = ui_scroll_focus_item(at.viewport, at.row[s], 1, 0);
                        snprintf(msg, sizeof(msg), "controls binding row size on %s", WINDOWS[w].name);
                        ASSERT(at.row[s].h >= shown.ui.metrics.target_floor - 0.01f, msg);
                    }
                    items[n++] = (UiFocusItem){at.reset, 1};
                } else if (t == CONTROLS_TAB_DIAGNOSTICS) {
                    items[n++] = (UiFocusItem){at.diag_export, 1};
                }
                const char* fault = controls_fault(&shown.ui, items, n);
                snprintf(msg, sizeof(msg), "controls tab %d on %s: %s", t, WINDOWS[w].name, fault ? fault : "");
                ASSERT(fault == NULL, msg);
            }

            // Arrows reach every Keyboard tab control (tabs + 17 bindings + Reset = 19) even when scrolled.
            ControlsMenuState kb;
            init_controls_menu(&kb);
            snprintf(msg, sizeof(msg), "controls keyboard on %s: arrows reach every control", WINDOWS[w].name);
            ASSERT(arrows_reach(&kb, sizeof(kb), kb.focus, &shown, controls_menu_arrow) >= 19, msg);
        }
    }
    ASSERT(saw_wide > 0 && saw_narrow > 0, "controls tests both wide and narrow layouts");
    clean_font();
    return TEST_PASSED;
}

static TeamCatalog clubs_test_catalog;
static int clubs_menu_arrow(void* s, const Shown* shown, int key)
{
    ClubsMenuState* cm = s;
    const KeyStates ks = release_key(0, key);
    RawInputState raw;
    raw_input_clear(&raw);
    const int focus = cm->focus;
    int club;
    do {
        club = cm->selected_club;
        update_clubs_menu(cm, &clubs_test_catalog, &ks, NULL, &shown->ui, shown->lang, &raw);
    } while (cm->focus == focus && cm->selected_club != club);
    return cm->focus;
}

int test_clubs_and_keyboard_lay_out_for_every_screen(void)
{
    init_font();
    ASSERT_EQ(0, fill_player_data(&clubs_test_catalog, "data/teams.xml"), "load shipped 12-club catalog");
    char msg[160];
    int saw_wide = 0, saw_narrow = 0;
    ClubsMenuState* st = calloc(1, sizeof(*st));
    ASSERT_NOT_NULL(st, "allocate ClubsMenuState");

    for (int w = 0; w < WINDOW_COUNT; w++) {
        for (int l = 0; l < LANG_COUNT; l++) {
            const Shown shown = {frame_of(&WINDOWS[w]), (Language)l};

            // 1. On-screen keyboard: keys sit inside safe area, never overlap, keep finger height floor and >= 29 ref
            // px width.
            const UiKeyboardLayout kl = ui_keyboard_layout(&shown.ui);
            const ScreenGeometry base = screen_geometry(
                (ScreenSurface){WINDOWS[w].width_px, WINDOWS[w].height_px, WINDOWS[w].px_per_reference, {0}}
            );
            const float ref_per_u = screen_readable(&base, ui_least_unit(WINDOWS[w].pointer)).reference_per_unit;
            for (int k = 0; k < UI_KEYBOARD_KEY_COUNT; k++) {
                const UiRect kr = kl.key[k];
                snprintf(msg, sizeof(msg), "keyboard key %d on %s", k, WINDOWS[w].name);
                ASSERT(kr.h >= shown.ui.metrics.target_floor - 0.01f, msg);
                ASSERT(kr.w * ref_per_u >= 29.0f, msg);
                ASSERT(
                    kr.x >= shown.ui.safe.x - 0.01f && kr.y >= shown.ui.safe.y - 0.01f &&
                        kr.x + kr.w <= shown.ui.safe.x + shown.ui.safe.w + 0.01f &&
                        kr.y + kr.h <= shown.ui.safe.y + shown.ui.safe.h + 0.01f,
                    msg
                );
            }

            // 2. Import modal: list + 3 buttons inside safe area, above pointer floor.
            const ClubsImportLayout il = clubs_import_layout(4, &shown.ui);
            const UiFocusItem modal_items[4] = {
                {il.list.viewport, 1}, {il.btn_import, 1}, {il.btn_refresh, 1}, {il.btn_close, 1}
            };
            for (int m = 0; m < 4; m++) {
                const UiRect r = modal_items[m].rect;
                ASSERT((r.w < r.h ? r.w : r.h) >= shown.ui.metrics.target_floor - 0.01f, "import modal target size");
                ASSERT(
                    r.x >= shown.ui.safe.x && r.y >= shown.ui.safe.y &&
                        r.x + r.w <= shown.ui.safe.x + shown.ui.safe.w + 0.01f &&
                        r.y + r.h <= shown.ui.safe.y + shown.ui.safe.h + 0.01f,
                    "import modal inside safe area"
                );
                for (int m2 = m + 1; m2 < 4; m2++)
                    ASSERT(!overlap(r, modal_items[m2].rect), "import modal controls never overlap");
            }

            // 3. Clubs list & Kit/Roster views.
            init_clubs_menu(st, clubs_test_catalog.count);
            const ClubsLayout list_lay = clubs_layout(st, clubs_test_catalog.count, 12, &shown.ui, shown.lang);
            saw_wide += list_lay.wide;
            saw_narrow += !list_lay.wide;
            if (!list_lay.wide) {
                const UiFocusItem step1[4] = {
                    {list_lay.club_list.viewport, 1},
                    {list_lay.btn_export, 1},
                    {list_lay.btn_import, 1},
                    {list_lay.btn_reset, 1}
                };
                const char* fault = controls_fault(&shown.ui, step1, 4);
                snprintf(msg, sizeof(msg), "clubs narrow list on %s: %s", WINDOWS[w].name, fault ? fault : "");
                ASSERT(fault == NULL, msg);
                // Narrow Step 1: arrows reach list + Export + Import + Reset (4 items).
                ASSERT_EQ(
                    4, arrows_reach(st, sizeof(*st), st->focus, &shown, clubs_menu_arrow), "narrow clubs list reach"
                );
            }

            // Editor view (Kit tab, then Roster tab).
            for (int tab = 0; tab < 2; tab++) {
                init_clubs_menu(st, clubs_test_catalog.count);
                st->narrow_editing = 1;
                st->active_tab = tab;
                st->focus = list_lay.wide ? 0 : 5;
                const ClubsLayout lay = clubs_layout(st, clubs_test_catalog.count, 12, &shown.ui, shown.lang);

                UiFocusItem items[140];
                int n = 0;
                if (lay.wide) {
                    items[n++] = (UiFocusItem){lay.club_list.viewport, 1};
                    items[n++] = (UiFocusItem){lay.btn_export, 1};
                    items[n++] = (UiFocusItem){lay.btn_import, 1};
                    items[n++] = (UiFocusItem){lay.btn_reset, 1};
                }
                for (int t = 0; t < 2; t++)
                    items[n++] = (UiFocusItem){ui_tab_strip_item_rect(&lay.tabs, t), 1};
                if (tab == 0) {
                    const UiRect kit_rects[] = {
                        lay.kit_name,      lay.kit_copy,         lay.kit_delete,        lay.kit_choice[0],
                        lay.kit_choice[1], lay.kit_pants_stripe, lay.kit_random_colors,
                    };
                    for (size_t i = 0; i < sizeof(kit_rects) / sizeof(kit_rects[0]); i++) {
                        items[n++] = ui_scroll_focus_item(lay.workspace_viewport, kit_rects[i], 1, 0);
                        ASSERT(
                            (kit_rects[i].w < kit_rects[i].h ? kit_rects[i].w : kit_rects[i].h) >=
                                shown.ui.metrics.target_floor - 0.01f,
                            "clubs kit control above pointer floor"
                        );
                    }
                    for (int p = 0; p < 4; p++)
                        items[n++] = ui_scroll_focus_item(lay.workspace_viewport, lay.kit_pattern[p], 1, 0);
                    for (int p = 0; p < 6; p++)
                        items[n++] = ui_scroll_focus_item(lay.workspace_viewport, lay.kit_part[p], 1, 0);
                    for (int c = 0; c < CLUBS_PALETTE_COUNT; c++) {
                        items[n++] = ui_scroll_focus_item(lay.workspace_viewport, lay.kit_swatch[c], 1, 0);
                        const UiRect sr = lay.kit_swatch[c];
                        ASSERT(
                            (sr.w < sr.h ? sr.w : sr.h) >= shown.ui.metrics.target_floor - 0.01f,
                            "clubs swatch above pointer floor"
                        );
                    }
                } else {
                    for (int r = 0; r < 12; r++) {
                        const UiRect rrects[7] = {lay.roster_name[r],    lay.roster_spd_dec[r], lay.roster_spd_inc[r],
                                                  lay.roster_pwr_dec[r], lay.roster_pwr_inc[r], lay.roster_up[r],
                                                  lay.roster_down[r]};
                        for (int c = 0; c < 7; c++) {
                            const int en = !((c == 5 && r == 0) || (c == 6 && r == 11));
                            items[n++] = ui_scroll_focus_item(lay.workspace_viewport, rrects[c], en, 0);
                            if (en) {
                                ASSERT(
                                    (rrects[c].w < rrects[c].h ? rrects[c].w : rrects[c].h) >=
                                        shown.ui.metrics.target_floor - 0.01f,
                                    "clubs roster stepper/button above pointer floor"
                                );
                            }
                        }
                    }
                }
                const char* fault = controls_fault(&shown.ui, items, n);
                snprintf(msg, sizeof(msg), "clubs tab %d on %s: %s", tab, WINDOWS[w].name, fault ? fault : "");
                ASSERT(fault == NULL, msg);
            }
            const ClubsImportLayout imp = clubs_import_layout(5, &shown.ui);
            ASSERT(
                imp.modal.x >= shown.ui.safe.x && imp.modal.y >= shown.ui.safe.y &&
                    imp.modal.x + imp.modal.w <= shown.ui.safe.x + shown.ui.safe.w + 0.01f &&
                    imp.modal.y + imp.modal.h <= shown.ui.safe.y + shown.ui.safe.h + 0.01f &&
                    !overlap(imp.modal, shown.ui.corner),
                "clubs import modal fits inside safe and clears the corner button"
            );
            ASSERT(
                !overlap(imp.btn_import, imp.btn_refresh) && !overlap(imp.btn_refresh, imp.btn_close) &&
                    !overlap(imp.list.viewport, imp.btn_import),
                "clubs import modal controls stay clear of one another"
            );
        }
    }
    free(st);
    clean_player_data(&clubs_test_catalog);
    ASSERT(saw_wide > 0 && saw_narrow > 0, "clubs tests both wide and narrow flows");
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

// However many phases a match took and whatever the runs, the card reads each of them whole and leaves the way on
// clear.
int test_a_result_card_reads_every_phase_whole(void)
{
    init_font();
    char msg[160];
    ResultPhases phases = {.phase_runs = {{18, 17}, {12, 14}, {10, 10}, {23, 21}}, .first = MATCH_PHASE_FIRST_PERIOD};
    for (int w = 0; w < WINDOW_COUNT; w++) {
        const UiFrame ui = frame_of(&WINDOWS[w]);
        for (int lang = 0; lang < LANG_COUNT; lang++) {
            for (int last = MATCH_PHASE_FIRST_PERIOD; last <= MATCH_PHASE_HOMERUN_CONTEST; last++) {
                phases.last = (MatchPhaseKind)last;
                const ResultCardLayout at = result_card_layout(&ui, &phases, (Language)lang);
                snprintf(msg, sizeof(msg), "a card of %d phases on %s", last + 1, WINDOWS[w].name);
                ASSERT(!overlap(at.card, ui.corner) && !overlap(at.card, ui_way_on_rect(&ui)), msg);
                for (int i = 0; i <= last; i++) {
                    char line[128];
                    snprintf(
                        line, sizeof(line), i18n_get((Language)lang, STR_PHASE_SCORE_FMT),
                        match_phase_name((MatchPhaseKind)i, (Language)lang), phases.phase_runs[i][0],
                        phases.phase_runs[i][1]
                    );
                    const UiTextSize body = ui_text(&ui.metrics, UI_TEXT_BODY);
                    const float need = get_text_width_2d(
                        line, (unsigned int)strlen(line), ui_text_fitted(body, ui_text_least(body, 16.0f))
                    );
                    ASSERT(need <= at.phase[i].w, msg);
                    ASSERT(
                        get_text_width_2d(line, (unsigned int)strlen(line), at.phase_size) <= at.phase[i].w + 0.01f, msg
                    );
                    ASSERT(at.phase[i].y + at.phase[i].h <= at.card.y + at.card.h, msg);
                }
            }
        }
    }
    clean_font();
    return TEST_PASSED;
}

// Every word the referee may call, in both languages, is read whole on every window: in play, with a choice open, and
// on a walk.
int test_every_referee_word_is_read_whole(void)
{
    init_font();
    char msg[200];
    static const AppUiContext MOMENTS[] = {
        APP_UI_CTX_BATTING, APP_UI_CTX_BATTING_SELECT, APP_UI_CTX_RETURN, APP_UI_CTX_WATCHING
    };
    for (int w = 0; w < WINDOW_COUNT; w++) {
        for (int c = 0; c < 8; c++) {
            DeckPicture deck = {0};
            HudSpace space = {
                .frame = frame_of(&WINDOWS[w]),
                .fullscreen_available = 1,
                .score_team_need = c < 4 ? 0.0f : 420.0f, // the longest team names, and the tallest scorebug
            };
            space.frame.corner = (UiRect){0};
            if (WINDOWS[w].pointer == UI_POINTER_COARSE) {
                deck.offer = touch_deck_offer(MOMENTS[c % 4], 1);
                deck.layout = touch_deck_layout(&space.frame, 1);
                space.deck = &deck;
            }
            const HudLayout at = hud_layout(&space);
            const UiTextSize title = hud_word_size(&space.frame.metrics);
            const UiTextSize least = ui_text_fitted(title, ui_text_least(title, 16.0f));
            for (int lang = 0; lang < LANG_COUNT; lang++) {
                for (int e = EVENT_NONE + 1; e <= EVENT_DELAY_WARNING; e++) {
                    const char* word = hud_info_event_text((GameEventType)e, (Language)lang);
                    const float need = get_text_width_2d(word, (unsigned int)strlen(word), least);
                    snprintf(msg, sizeof(msg), "%s on %s (moment %d) needs %.0f", word, WINDOWS[w].name, c, need);
                    ASSERT(need <= hud_word_room(at.word) && need <= hud_word_room(at.word_beside), msg);
                }
            }
        }
    }
    clean_font();
    return TEST_PASSED;
}

// Simultaneous referee verdicts (e.g. haava + palo, or 3rd-strike laiton + palo) must both survive
// on HudState.verdict_stack instead of overwriting one scalar, and fade out cleanly over game ticks.
int test_hud_stacks_simultaneous_referee_verdicts(void)
{
    HudState hud;
    hud_init(&hud);

    const RefereeVerdicts both = {.wound = true, .burn = true};
    GameEventType ann = EVENT_OUT;
    hud_after_tick(&hud, &both, &ann);
    ASSERT_EQ(EVENT_NONE, (int)ann, "announcement is consumed");
    ASSERT_EQ(2, hud.verdict_count, "both simultaneous verdicts are kept");
    ASSERT_EQ(EVENT_OUT, (int)hud.verdict_stack[0].event, "burn stands as the headline verdict");
    ASSERT_EQ(EVENT_WOUNDED, (int)hud.verdict_stack[1].event, "wound stays visible beneath it");
    ASSERT_EQ(EVENT_OUT, (int)hud.info_event, "info_event mirrors the headline slot");
    ASSERT_EQ(0, hud.info_event_timer, "clock starts at 0");

    // A fresh pitch verdict replaces stale play verdicts cleanly.
    const RefereeVerdicts ball = {.ball = true};
    hud_after_tick(&hud, &ball, &ann);
    ASSERT_EQ(1, hud.verdict_count, "a fresh ball replaces older play verdicts");
    ASSERT_EQ(EVENT_BALL, (int)hud.verdict_stack[0].event, "shows the ball verdict");

    // Empty ticks age and clear the stack.
    const RefereeVerdicts none = {0};
    for (int t = 0; t < 100; t++) {
        hud_after_tick(&hud, &none, &ann);
    }
    ASSERT_EQ(0, hud.verdict_count, "stack empties after verdict duration");
    ASSERT_EQ(-1, hud.info_event_timer, "info_event_timer resets to -1");
    return TEST_PASSED;
}
