#include "matchup_menu.h"

#include <stdio.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "menu_helpers.h"
#include "rng.h"
#include "ui_draw.h"
#include "season.h"
#include "i18n.h"
#include "menu_types.h"
#include "render.h"
#include "team_data.h"
#include "ui_layout.h"

// --- Geometry (1920x1080 virtual coordinates) ---

static UiRect matchup_panel_rect(int side)
{
    return (side == 0) ? (UiRect){76.0f, 148.0f, 824.0f, 638.0f} : (UiRect){1020.0f, 148.0f, 824.0f, 638.0f};
}

static UiScrollListSpec matchup_list_spec(int side, int num_clubs)
{
    UiRect panel = matchup_panel_rect(side);
    return (UiScrollListSpec){
        .viewport = {panel.x + 20.0f, panel.y + 68.0f, panel.w - 40.0f, 354.0f},
        .item_count = num_clubs,
        .row_height = 54.0f,
        .row_gap = 6.0f,
        .scrollbar_w = 16.0f,
    };
}

static UiRect matchup_scout_rect(int side)
{
    UiRect panel = matchup_panel_rect(side);
    return (UiRect){panel.x + 20.0f, panel.y + 448.0f, panel.w - 40.0f, 172.0f};
}

static UiRect matchup_random_btn_rect(void)
{
    return (UiRect){908.0f, 474.0f, 104.0f, 56.0f};
}

static UiRect matchup_bottom_bar_rect(void)
{
    return (UiRect){76.0f, 808.0f, 1768.0f, 94.0f};
}

static UiRect matchup_rule_pill_rect(int contest, int index)
{
    const float start_x = 510.0f;
    const float w = contest ? 132.0f : 112.0f;
    const float gap = 16.0f;
    return (UiRect){start_x + (float)index * (w + gap), 824.0f, w, 62.0f};
}

static UiRect matchup_next_btn_rect(void)
{
    return (UiRect){1424.0f, 822.0f, 400.0f, 66.0f};
}

static const int NORMAL_INNINGS_OPTIONS[3] = {1, 2, 4};
static const int CONTEST_PAIRS_OPTIONS[2] = {3, 5};

enum {
    MATCHUP_FOCUS_LIST = 0, // one per team: 0 and 1
    MATCHUP_FOCUS_RANDOM = 2,
    MATCHUP_FOCUS_RULE = 3, // one per option: three innings choices, or two contest pair counts
    MATCHUP_FOCUS_NEXT = MATCHUP_FOCUS_RULE + 3,
    MATCHUP_FOCUS_COUNT
};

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

static void matchup_focus_items(const MatchupState* state, UiFocusItem items[MATCHUP_FOCUS_COUNT])
{
    for (int side = 0; side < 2; side++) {
        const UiScrollListSpec spec = matchup_list_spec(side, state->num_clubs);
        items[MATCHUP_FOCUS_LIST + side] = (UiFocusItem){spec.viewport, 1};
    }
    items[MATCHUP_FOCUS_RANDOM] = (UiFocusItem){matchup_random_btn_rect(), state->num_clubs >= 2};
    for (int i = 0; i < 3; i++) {
        items[MATCHUP_FOCUS_RULE + i] =
            (UiFocusItem){matchup_rule_pill_rect(state->contest, i), i < rule_option_count(state)};
    }
    items[MATCHUP_FOCUS_NEXT] = (UiFocusItem){matchup_next_btn_rect(), 1};
}

static void show_chosen_clubs(MatchupState* state)
{
    for (int side = 0; side < 2; side++) {
        const UiScrollListSpec spec = matchup_list_spec(side, state->num_clubs);
        ui_scroll_list_ensure_visible(&state->scroll[side], &spec, state->clubs[side]);
    }
}

static void randomize_matchup(MatchupState* state, unsigned int* rng_seed)
{
    if (state->num_clubs <= 1 || rng_seed == NULL) return;
    int t1 = seeded_rand(rng_seed, state->num_clubs);
    int t2 = seeded_rand(rng_seed, state->num_clubs - 1);
    if (t2 >= t1) t2++;
    state->clubs[0] = t1;
    state->clubs[1] = t2;
    show_chosen_clubs(state);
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
    state->focus = MATCHUP_FOCUS_LIST;
    show_chosen_clubs(state);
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

ScreenResult update_matchup_menu(
    MatchupState* state, const KeyStates* keyStates, const PointerState* pointer, unsigned int* rng_seed
)
{
    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;

    // A click inside a list is the list's own: a row chooses that club.
    for (int side = 0; side < 2; side++) {
        const UiScrollListSpec spec = matchup_list_spec(side, state->num_clubs);
        const UiScrollListResult res = ui_scroll_list_update(&state->scroll[side], &spec, pointer);
        if (res.took_click) {
            if (res.clicked_index >= 0 && res.clicked_index < state->num_clubs) state->clubs[side] = res.clicked_index;
            state->focus = MATCHUP_FOCUS_LIST + side;
            return SCREEN_STAY;
        }
    }

    UiFocusItem items[MATCHUP_FOCUS_COUNT];
    matchup_focus_items(state, items);
    const int chosen = ui_focus_chosen(items, MATCHUP_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return matchup_activate(state, chosen, rng_seed);

    const UiDir dir = ui_nav_dir(&nav);
    if (nav.prev_tab || nav.next_tab) {
        // The tab keys step the rule from anywhere on the screen, stopping at either end.
        int option = rule_option_chosen(state);
        ui_tabs_step(&option, rule_option_count(state), nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        choose_rule_option(state, option);
    } else if (state->focus == MATCHUP_FOCUS_LIST || state->focus == MATCHUP_FOCUS_LIST + 1) {
        const int side = state->focus - MATCHUP_FOCUS_LIST;
        if (ui_list_step(&state->clubs[side], state->num_clubs, dir)) {
            show_chosen_clubs(state);
        } else {
            state->focus = ui_focus_neighbor(items, MATCHUP_FOCUS_COUNT, state->focus, dir);
        }
    } else {
        state->focus = ui_focus_neighbor(items, MATCHUP_FOCUS_COUNT, state->focus, dir);
    }
    return SCREEN_STAY;
}

// --- Drawing ---

static void draw_compact_scout_footer(UiRect r, const TeamData* team, Language lang)
{
    if (!team || !team->players || team->num_players <= 0) return;

    float avg_speed = 0.0f;
    float avg_power = 0.0f;
    season_team_stat_averages(team, &avg_speed, &avg_power);

    const float bar_y = r.y + 10.0f;
    const float col2_x = r.x + r.w * 0.52f;
    const float bar_w = r.w * 0.44f;

    char spd_buf[48];
    char pwr_buf[48];
    snprintf(spd_buf, sizeof(spd_buf), "%s  %.1f", i18n_get(lang, STR_COL_SPEED), avg_speed);
    snprintf(pwr_buf, sizeof(pwr_buf), "%s  %.1f", i18n_get(lang, STR_COL_POWER), avg_power);

    draw_text_2d(spd_buf, r.x + 4.0f, bar_y, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);
    ui_draw_rating_bar(r.x + 4.0f, bar_y + 34.0f, bar_w, 16.0f, avg_speed, 5.0f, 0);

    draw_text_2d(pwr_buf, col2_x, bar_y, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);
    ui_draw_rating_bar(col2_x, bar_y + 34.0f, bar_w, 16.0f, avg_power, 5.0f, 1);

    int fast_idx = 0;
    int strong_idx = 0;
    for (int i = 1; i < team->num_players; i++) {
        if (team->players[i].speed > team->players[fast_idx].speed) fast_idx = i;
        if (team->players[i].power > team->players[strong_idx].power) strong_idx = i;
    }

    char fast_buf[96];
    char strong_buf[96];
    snprintf(
        fast_buf, sizeof(fast_buf), i18n_get(lang, STR_UI_SCOUT_FASTEST_FMT), team->players[fast_idx].name,
        team->players[fast_idx].speed
    );
    snprintf(
        strong_buf, sizeof(strong_buf), i18n_get(lang, STR_UI_SCOUT_STRONGEST_FMT), team->players[strong_idx].name,
        team->players[strong_idx].power
    );

    draw_text_2d_fit(fast_buf, r.x + 4.0f, r.y + 84.0f, r.w - 8.0f, ui_text_unchecked(25.0f), TEXT_ALIGN_LEFT);
    draw_text_2d_fit(strong_buf, r.x + 4.0f, r.y + 118.0f, r.w - 8.0f, ui_text_unchecked(25.0f), TEXT_ALIGN_LEFT);
}

void draw_matchup_menu(
    const MatchupState* state, const TeamData* teamData, const PointerState* pointer, const ScreenGeometry* screen,
    Language lang, ResourceManager* rm
)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const float center_x = VIRTUAL_WIDTH * 0.5f;
    StringId title_id = state->contest ? STR_SETUP_CONTEST_TITLE : STR_SETUP_TITLE;
    draw_text_2d(i18n_get(lang, title_id), center_x, 48.0f, ui_text_unchecked(68.0f), TEXT_ALIGN_CENTER);

    for (int side = 0; side < 2; side++) {
        UiRect panel = matchup_panel_rect(side);
        ui_draw_panel(panel);

        const int selected = state->clubs[side];
        const UiScrollState* scroll = &state->scroll[side];
        const char* header = i18n_get(lang, (side == 0) ? STR_TEAM_1 : STR_TEAM_2);

        draw_text_2d(header, panel.x + 24.0f, panel.y + 18.0f, ui_text_unchecked(32.0f), TEXT_ALIGN_LEFT);
        if (teamData && selected >= 0 && selected < state->num_clubs) {
            const char* name = teamData[selected].name;
            float max_w = panel.w - 318.0f;
            float fitted = font_atlas_fit_size(get_font_atlas(), name, (unsigned int)strlen(name), max_w, 34.0f, 20.0f);
            float tw = get_text_width_2d(name, (unsigned int)strlen(name), ui_text_unchecked(fitted));
            float name_x = panel.x + panel.w - 24.0f - tw;
            ui_draw_kit_swatch((UiRect){name_x - 36.0f, panel.y + 21.0f, 26.0f, 26.0f}, &teamData[selected].kit);
            print_text_2d_rgba(
                name, (unsigned int)strlen(name), name_x, panel.y + 18.0f + (34.0f - fitted) * 0.5f,
                ui_text_unchecked(fitted), 0.08f, 0.24f, 0.06f, 1.0f
            );
        }

        UiScrollListSpec spec = matchup_list_spec(side, state->num_clubs);
        ui_draw_team_list(&spec, scroll, teamData, selected, pointer, screen);
        if (state->focus == MATCHUP_FOCUS_LIST + side) ui_draw_focus_ring(spec.viewport);
        if (teamData && selected >= 0 && selected < state->num_clubs) {
            draw_compact_scout_footer(matchup_scout_rect(side), &teamData[selected], lang);
        }
    }

    // Center VS badge + Random button
    UiRect vs_box = {916.0f, 388.0f, 88.0f, 62.0f};
    render_draw_rect_2d(vs_box.x, vs_box.y, vs_box.w, vs_box.h, 0.08f, 0.22f, 0.06f, 0.96f);
    ui_draw_border_2d(vs_box, 2.0f, 0.05f, 0.12f, 0.03f, 1.0f);
    float vs_w = get_text_width_2d("VS", 2u, ui_text_unchecked(36.0f));
    print_text_2d_rgba(
        "VS", 2u, vs_box.x + (vs_box.w - vs_w) * 0.5f, vs_box.y + 13.0f, ui_text_unchecked(36.0f), 0.96f, 0.99f, 0.88f,
        1.0f
    );

    if (state->num_clubs >= 2) {
        ui_draw_button(
            matchup_random_btn_rect(), i18n_get(lang, STR_SETUP_RANDOM), ui_text_unchecked(26.0f), UI_BTN_SUBTLE,
            state->focus == MATCHUP_FOCUS_RANDOM, 1, pointer
        );
    }

    // Bottom Rules & Continue bar
    UiRect bar = matchup_bottom_bar_rect();
    ui_draw_panel(bar);

    StringId rules_lbl = state->contest ? STR_PAIRS_PER_ROUND : STR_INNINGS_PER_PERIOD;
    draw_text_2d_fit(
        i18n_get(lang, rules_lbl), bar.x + 28.0f, bar.y + 30.0f, 390.0f, ui_text_unchecked(32.0f), TEXT_ALIGN_LEFT
    );

    for (int i = 0; i < rule_option_count(state); i++) {
        const int val = rule_option_value(state, i);
        const int active = (i == rule_option_chosen(state));
        char lbl[16];
        snprintf(lbl, sizeof(lbl), "%d", val);
        UiButtonStyle style = active ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(
            matchup_rule_pill_rect(state->contest, i), lbl, ui_text_unchecked(34.0f), style,
            state->focus == MATCHUP_FOCUS_RULE + i, 1, pointer
        );
    }

    ui_draw_button(
        matchup_next_btn_rect(), i18n_get(lang, STR_SETUP_CHOOSE_SIDES), ui_text_unchecked(34.0f), UI_BTN_PRIMARY,
        state->focus == MATCHUP_FOCUS_NEXT, 1, pointer
    );
}
