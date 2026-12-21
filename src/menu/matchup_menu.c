#include "matchup_menu.h"

#include <stdio.h>
#include <string.h>
#include "font.h"
#include "menu_helpers.h"
#include "rng.h"
#include "ui_draw.h"
#include "i18n.h"
#include "menu_types.h"
#include "render.h"
#include "team_data.h"
#include "team_scout.h"
#include "ui_layout.h"

static const int NORMAL_INNINGS_OPTIONS[3] = {1, 2, 4};
static const int CONTEST_PAIRS_OPTIONS[2] = {3, 5};

static int rule_option_count(const MatchupState* state)
{
    return state->contest ? 2 : 3;
}

static int rule_option_value(const MatchupState* state, int index)
{
    return state->contest ? CONTEST_PAIRS_OPTIONS[index] : NORMAL_INNINGS_OPTIONS[index];
}

static int rule_option_chosen(const MatchupState* state)
{
    const int current = state->contest ? state->contest_pairs : state->innings;
    for (int i = 0; i < rule_option_count(state); i++) {
        if (rule_option_value(state, i) == current) return i;
    }
    return 0;
}

static void choose_rule_option(MatchupState* state, int index)
{
    if (index < 0 || index >= rule_option_count(state)) return;
    if (state->contest) {
        state->contest_pairs = CONTEST_PAIRS_OPTIONS[index];
    } else {
        state->innings = NORMAL_INNINGS_OPTIONS[index];
    }
}

static StringId matchup_title(const MatchupState* state)
{
    return state->contest ? STR_SETUP_CONTEST_TITLE : STR_SETUP_TITLE;
}

#define MATCHUP_PAD 14.0f
#define MATCHUP_RULE_LABEL 272.0f
#define MATCHUP_RULE_LABEL_LEAST 200.0f
#define MATCHUP_RULE_PILL 72.0f
// A panel narrower than this names its team above the chosen club, not beside it.
#define MATCHUP_HEAD_ACROSS 480.0f
// The scout steps aside where it would leave the list fewer rows than this.
#define MATCHUP_LEAST_ROWS 5.0f

static float least_of(float a, float b)
{
    return a < b ? a : b;
}

static float panel_head_height(float panel_w)
{
    return panel_w < MATCHUP_HEAD_ACROSS ? 62.0f : 40.0f;
}

// What a panel needs to show every club and the scout.
static float panel_height(float w, const UiMetrics* metrics, int num_clubs)
{
    return 2.0f * MATCHUP_PAD + panel_head_height(w) + 10.0f +
           ui_grid_height(num_clubs, 1, ui_row_height(metrics), UI_ROW_GAP) + MATCHUP_PAD +
           team_scout_height(w - 2.0f * MATCHUP_PAD);
}

// One team's panel: its head, its list, and the scout beneath when the list keeps enough rows.
static void lay_out_panel(MatchupLayout* layout, int side, UiRect panel, const UiMetrics* metrics, int num_clubs)
{
    layout->panel[side] = panel;
    const UiCut head = ui_cut_top(ui_inset(panel, MATCHUP_PAD), panel_head_height(panel.w), 10.0f);
    layout->head[side] = head.strip;
    const float row_h = ui_row_height(metrics);
    const UiCut scout = ui_cut_bottom(head.rest, team_scout_height(head.rest.w), MATCHUP_PAD);
    const int scouted = scout.rest.h >= MATCHUP_LEAST_ROWS * (row_h + UI_ROW_GAP);
    layout->scout[side] = scouted ? scout.strip : (UiRect){0};
    layout->list[side] = (UiScrollListSpec){
        .viewport = scouted ? scout.rest : head.rest,
        .item_count = num_clubs,
        .row_height = row_h,
        .row_gap = UI_ROW_GAP,
        .scrollbar_w = UI_SCROLLBAR_WIDTH,
    };
}

MatchupLayout matchup_layout(const MatchupState* state, const UiFrame* ui)
{
    const float control_h = ui_control_height(&ui->metrics);
    const int rules = rule_option_count(state);
    const float pills_w = (float)rules * (MATCHUP_RULE_PILL + UI_GAP) - UI_GAP;
    const float rule_w = MATCHUP_RULE_LABEL + UI_GAP + pills_w;
    // Random stands at the left and the way on at the right; the match's length between them, or over them.
    const float beside_w = UI_LESSER_WIDTH + 2.0f * UI_GAP + MATCHUP_RULE_LABEL_LEAST + UI_GAP + pills_w;
    const float across = ui->safe.w - 2.0f * ui_margin(ui);
    const int one_row = beside_w + UI_GAP + UI_WAY_ON_WIDTH <= across;

    const UiScaffoldNeeds needs = {
        .dock_rows = one_row ? 1 : 2,
        .beside_w = one_row ? beside_w : UI_LESSER_WIDTH,
    };
    MatchupLayout layout = {.at = ui_scaffold(ui, &needs)};
    // The panels are as tall as their lists, and rest in what room there is.
    const float panel_w = ui_grid_cell(layout.at.body, 2, 0.0f, UI_GAP, 0.0f, 0).w;
    const UiRect both = ui_rest(layout.at.body, panel_height(panel_w, &ui->metrics, state->num_clubs));
    for (int side = 0; side < 2; side++) {
        const UiRect panel = ui_grid_cell(both, 2, both.h, UI_GAP, 0.0f, side);
        lay_out_panel(&layout, side, panel, &ui->metrics, state->num_clubs);
    }

    const UiCut random = ui_cut_left(layout.at.beside, least_of(UI_LESSER_WIDTH, layout.at.beside.w), UI_GAP);
    layout.random = random.strip;
    const UiRect rule_room = one_row ? random.rest : layout.at.upper;
    const float rule_shown = least_of(rule_w, rule_room.w - UI_GAP);
    const float rule_x =
        one_row ? rule_room.x + rule_room.w - UI_GAP - rule_shown : rule_room.x + 0.5f * (rule_room.w - rule_shown);
    const UiCut rule = ui_cut_right((UiRect){rule_x, rule_room.y, rule_shown, control_h}, pills_w, UI_GAP);
    layout.rule_label = rule.rest;
    for (int i = 0; i < rules; i++)
        layout.rule[i] = ui_grid_cell(rule.strip, rules, control_h, UI_GAP, 0.0f, i);
    return layout;
}

static void
matchup_focus_items(const MatchupState* state, const MatchupLayout* layout, UiFocusItem items[MATCHUP_FOCUS_COUNT])
{
    for (int side = 0; side < 2; side++)
        items[MATCHUP_FOCUS_LIST + side] = (UiFocusItem){layout->list[side].viewport, 1};
    items[MATCHUP_FOCUS_RANDOM] = (UiFocusItem){layout->random, state->num_clubs >= 2};
    for (int i = 0; i < MATCHUP_RULES_MAX; i++)
        items[MATCHUP_FOCUS_RULE + i] = (UiFocusItem){layout->rule[i], i < rule_option_count(state)};
    items[MATCHUP_FOCUS_NEXT] = (UiFocusItem){layout->at.way_on, 1};
}

static void randomize_matchup(MatchupState* state, unsigned int* rng_seed)
{
    if (state->num_clubs <= 1 || rng_seed == NULL) return;
    int t1 = seeded_rand(rng_seed, state->num_clubs);
    int t2 = seeded_rand(rng_seed, state->num_clubs - 1);
    if (t2 >= t1) t2++;
    state->clubs[0] = t1;
    state->clubs[1] = t2;
}

static int clamp_club(int club, int num_clubs, int fallback)
{
    if (club >= 0 && club < num_clubs) return club;
    return (fallback < num_clubs) ? fallback : 0;
}

void enter_matchup(MatchupState* state, const GameSetup* setup, int num_clubs)
{
    memset(state, 0, sizeof(*state));
    state->num_clubs = (num_clubs > 0) ? num_clubs : 1;
    state->contest = (setup->game_mode == GAME_MODE_HOMERUN_CONTEST);
    state->clubs[0] = clamp_club(setup->teams[0].club, state->num_clubs, 0);
    state->clubs[1] = clamp_club(setup->teams[1].club, state->num_clubs, 1);
    const int innings = setup->half_innings_in_period / 2;
    state->innings = (innings == 1 || innings == 2 || innings == 4) ? innings : 2;
    state->contest_pairs = (setup->contest_pairs == 3) ? 3 : 5; // the official five pairs unless three were chosen
    state->in_view[0] = state->in_view[1] = -1;
    state->focus = MATCHUP_FOCUS_LIST;
}

void finish_matchup(const MatchupState* state, GameSetup* setup)
{
    setup->teams[0].club = state->clubs[0];
    setup->teams[1].club = state->clubs[1];
    // A contest round is a half-inning a side; a match plays the chosen innings in each period.
    setup->half_innings_in_period = state->contest ? 4 : state->innings * 2;
    setup->contest_pairs = state->contest_pairs;
}

// Choosing a team's list moves on to the next thing to set: Team 2's list, then Side Select.
static ScreenResult matchup_activate(MatchupState* state, int item, unsigned int* rng_seed)
{
    if (item == MATCHUP_FOCUS_LIST) {
        state->focus = MATCHUP_FOCUS_LIST + 1;
    } else if (item == MATCHUP_FOCUS_LIST + 1) {
        state->focus = MATCHUP_FOCUS_NEXT;
    } else if (item == MATCHUP_FOCUS_RANDOM) {
        randomize_matchup(state, rng_seed);
    } else if (item >= MATCHUP_FOCUS_RULE && item < MATCHUP_FOCUS_NEXT) {
        choose_rule_option(state, item - MATCHUP_FOCUS_RULE);
    } else if (item == MATCHUP_FOCUS_NEXT) {
        return SCREEN_DONE;
    }
    return SCREEN_STAY;
}

// A list keeps Up and Down for its choice, so the dock beneath is reached by going on: Right from Team 2's list, as
// Action 1 does.
static int matchup_neighbor(const UiFocusItem items[MATCHUP_FOCUS_COUNT], int focus, UiDir dir)
{
    if (focus == MATCHUP_FOCUS_LIST + 1 && dir == UI_DIR_RIGHT) return MATCHUP_FOCUS_NEXT;
    return ui_focus_neighbor(items, MATCHUP_FOCUS_COUNT, focus, dir);
}

static ScreenResult matchup_step(
    MatchupState* state, const MatchupLayout* layout, const KeyStates* keyStates, const PointerState* pointer,
    unsigned int* rng_seed
)
{
    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;

    // A click inside a list is the list's own: a row chooses that club.
    for (int side = 0; side < 2; side++) {
        const UiScrollListResult res = ui_scroll_list_update(&state->scroll[side], &layout->list[side], pointer);
        if (res.took_click) {
            if (res.clicked_index >= 0 && res.clicked_index < state->num_clubs) state->clubs[side] = res.clicked_index;
            state->focus = MATCHUP_FOCUS_LIST + side;
            return SCREEN_STAY;
        }
    }

    UiFocusItem items[MATCHUP_FOCUS_COUNT];
    matchup_focus_items(state, layout, items);
    const int chosen = ui_focus_chosen(items, MATCHUP_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return matchup_activate(state, chosen, rng_seed);

    const UiDir dir = ui_nav_dir(&nav);
    if (nav.prev_tab || nav.next_tab) {
        // The tab keys step the rule from anywhere on the screen, stopping at either end.
        int option = rule_option_chosen(state);
        ui_tabs_step(&option, rule_option_count(state), nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        choose_rule_option(state, option);
        return SCREEN_STAY;
    }
    const int side = state->focus - MATCHUP_FOCUS_LIST;
    if (side < 2 && ui_list_step(&state->clubs[side], state->num_clubs, dir)) return SCREEN_STAY;
    state->focus = matchup_neighbor(items, state->focus, dir);
    return SCREEN_STAY;
}

// A list brings a new choice into view once, and is then the wheel's and the finger's to turn.
static void show_chosen_clubs(MatchupState* state, const MatchupLayout* layout)
{
    for (int side = 0; side < 2; side++) {
        if (state->in_view[side] == state->clubs[side]) continue;
        ui_scroll_list_ensure_visible(&state->scroll[side], &layout->list[side], state->clubs[side]);
        state->in_view[side] = state->clubs[side];
    }
}

ScreenResult update_matchup_menu(
    MatchupState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui,
    unsigned int* rng_seed
)
{
    const MatchupLayout layout = matchup_layout(state, ui);
    show_chosen_clubs(state, &layout); // the clubs the screen opened on, before a wheel turns their lists
    const ScreenResult result = matchup_step(state, &layout, keyStates, pointer, rng_seed);
    show_chosen_clubs(state, &layout);
    return result;
}

// --- Drawing ---

// Whose list it is and the club chosen: on one line, or beneath each other in a narrow panel.
static void draw_panel_head(UiRect r, int side, const TeamData* team, const UiMetrics* metrics, Language lang)
{
    const char* whose = i18n_get(lang, (side == 0) ? STR_TEAM_1 : STR_TEAM_2);
    const UiTextSize whose_size = ui_text(metrics, UI_TEXT_CAPTION);
    const UiTextSize name_size = ui_text(metrics, UI_TEXT_LABEL);
    const float swatch = 26.0f;
    const int across = r.w >= MATCHUP_HEAD_ACROSS - 2.0f * MATCHUP_PAD;
    const UiCut named = across ? ui_cut_left(r, 0.3f * r.w, UI_GAP) : ui_cut_top(r, 22.0f, 4.0f);
    ui_draw_words_left(whose, named.strip.x, named.strip.y + 0.5f * named.strip.h, named.strip.w, whose_size, 0);
    if (team == NULL) return;

    UiRect name = named.rest;
    if (across) {
        const float w = get_text_width_2d(team->name, (unsigned int)strlen(team->name), name_size) + swatch + 10.0f;
        if (w < name.w) name = ui_cut_right(name, w, 0.0f).strip;
    }
    const UiCut kit = ui_cut_left(name, swatch, 10.0f);
    const float cy = name.y + 0.5f * name.h;
    ui_draw_kit_swatch((UiRect){kit.strip.x, cy - 0.5f * swatch, swatch, swatch}, &team->kit);
    ui_draw_words_left(team->name, kit.rest.x, cy, kit.rest.w + 1.0f, name_size, 0);
}

void draw_matchup_menu(
    const MatchupState* state, const TeamData* teamData, const PointerState* pointer, const UiFrame* ui,
    const ScreenGeometry* screen, Language lang, ResourceManager* rm
)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const UiMetrics* m = &ui->metrics;
    const MatchupLayout layout = matchup_layout(state, ui);
    ui_draw_heading(layout.at.heading, i18n_get(lang, matchup_title(state)), NULL, m);

    for (int side = 0; side < 2; side++) {
        const int chosen = state->clubs[side];
        const TeamData* team = (teamData && chosen >= 0 && chosen < state->num_clubs) ? &teamData[chosen] : NULL;
        ui_draw_panel(layout.panel[side]);
        draw_panel_head(layout.head[side], side, team, m, lang);
        ui_draw_team_list(&layout.list[side], &state->scroll[side], teamData, chosen, m, pointer, screen);
        if (state->focus == MATCHUP_FOCUS_LIST + side) ui_draw_focus_ring(layout.list[side].viewport);
        draw_team_scout(layout.scout[side], team, m, lang);
    }

    const UiTextSize words = ui_text(m, UI_TEXT_BODY);
    ui_draw_button(
        layout.random, i18n_get(lang, STR_SETUP_RANDOM), words, UI_BTN_SUBTLE, state->focus == MATCHUP_FOCUS_RANDOM,
        state->num_clubs >= 2, pointer
    );
    const UiRect label = layout.rule_label;
    ui_draw_words_left(
        i18n_get(lang, state->contest ? STR_PAIRS_PER_ROUND : STR_INNINGS_PER_PERIOD), label.x,
        label.y + 0.5f * label.h, label.w, ui_text(m, UI_TEXT_LABEL), 0
    );
    for (int i = 0; i < rule_option_count(state); i++) {
        char number[16];
        snprintf(number, sizeof(number), "%d", rule_option_value(state, i));
        ui_draw_button(
            layout.rule[i], number, words, i == rule_option_chosen(state) ? UI_BTN_PRIMARY : UI_BTN_NORMAL,
            state->focus == MATCHUP_FOCUS_RULE + i, 1, pointer
        );
    }
    ui_draw_button(
        layout.at.way_on, i18n_get(lang, STR_SETUP_CHOOSE_SIDES), words, UI_BTN_PRIMARY,
        state->focus == MATCHUP_FOCUS_NEXT, 1, pointer
    );
}
