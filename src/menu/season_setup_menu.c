#include "season_setup_menu.h"

#include <stdio.h>
#include <string.h>
#include "display.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "i18n.h"
#include "render.h"
#include "ui_layout.h"

static UiRect setup_left_panel(void)
{
    return (UiRect){84.0f, 132.0f, 580.0f, 848.0f};
}

static UiScrollListSpec setup_club_list_spec(int catalog_count)
{
    UiRect p = setup_left_panel();
    return (UiScrollListSpec){
        .viewport = {p.x + 20.0f, p.y + 68.0f, p.w - 40.0f, p.h - 392.0f},
        .item_count = catalog_count,
        .row_height = 54.0f,
        .row_gap = 6.0f,
        .scrollbar_w = 16.0f,
    };
}

static UiRect setup_scout_rect(void)
{
    UiRect p = setup_left_panel();
    return (UiRect){p.x + 20.0f, p.y + p.h - 312.0f, p.w - 40.0f, 292.0f};
}

static UiRect setup_right_panel(void)
{
    return (UiRect){692.0f, 132.0f, 1144.0f, 848.0f};
}

static UiRect setup_preset_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    const float gap = 12.0f;
    const float w = (p.w - 56.0f - 4.0f * gap) / 5.0f;
    return (UiRect){p.x + 28.0f + (float)idx * (w + gap), p.y + 30.0f, w, 58.0f};
}

static UiRect setup_format_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + 360.0f + (float)idx * 374.0f, p.y + 144.0f, 358.0f, 54.0f};
}

static UiRect setup_rounds_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + 360.0f + (float)idx * 170.0f, p.y + 234.0f, 152.0f, 54.0f};
}

static UiRect setup_playoff_clubs_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + 360.0f + (float)idx * 170.0f, p.y + 324.0f, 152.0f, 54.0f};
}

static UiRect setup_series_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + 360.0f + (float)idx * 246.0f, p.y + 414.0f, 230.0f, 54.0f};
}

static UiRect setup_innings_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + 360.0f + (float)idx * 170.0f, p.y + 504.0f, 152.0f, 54.0f};
}

static UiRect setup_start_btn_rect(void)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + p.w - 436.0f, p.y + p.h - 92.0f, 408.0f, 66.0f};
}

enum {
    SETUP_FOCUS_CLUB_LIST = 0,
    SETUP_FOCUS_PRESET = 1, // five preset pills
    SETUP_FOCUS_FORMAT = SETUP_FOCUS_PRESET + SEASON_PRESET_COUNT, // full season / playoffs only
    SETUP_FOCUS_ROUNDS = SETUP_FOCUS_FORMAT + 2, // 1x / 2x
    SETUP_FOCUS_PLAYOFF = SETUP_FOCUS_ROUNDS + 2, // 2 / 4 / 8 clubs
    SETUP_FOCUS_SERIES = SETUP_FOCUS_PLAYOFF + 3, // best of 1 / 3 / 5
    SETUP_FOCUS_INNINGS = SETUP_FOCUS_SERIES + 3, // 1 / 2 / 4 innings
    SETUP_FOCUS_START = SETUP_FOCUS_INNINGS + 3,
    SETUP_FOCUS_COUNT,
};

static int setup_focus_items(
    const SeasonSetupState* state, const UiScrollListSpec* spec, int num_teams, UiFocusItem items[SETUP_FOCUS_COUNT]
)
{
    const int regular = state->config.has_regular_season;
    const int po_vals[3] = {2, 4, 8};
    items[SETUP_FOCUS_CLUB_LIST] = (UiFocusItem){spec->viewport, 1};
    for (int i = 0; i < SEASON_PRESET_COUNT; i++) {
        items[SETUP_FOCUS_PRESET + i] = (UiFocusItem){setup_preset_pill_rect(i), 1};
    }
    for (int i = 0; i < 2; i++) {
        items[SETUP_FOCUS_FORMAT + i] = (UiFocusItem){setup_format_pill_rect(i), 1};
        items[SETUP_FOCUS_ROUNDS + i] = (UiFocusItem){setup_rounds_pill_rect(i), regular};
    }
    for (int i = 0; i < 3; i++) {
        items[SETUP_FOCUS_PLAYOFF + i] = (UiFocusItem){setup_playoff_clubs_pill_rect(i), num_teams >= po_vals[i]};
        items[SETUP_FOCUS_SERIES + i] = (UiFocusItem){setup_series_pill_rect(i), 1};
        items[SETUP_FOCUS_INNINGS + i] = (UiFocusItem){setup_innings_pill_rect(i), 1};
    }
    items[SETUP_FOCUS_START] = (UiFocusItem){setup_start_btn_rect(), 1};
    return SETUP_FOCUS_COUNT;
}

static void setup_apply_preset(SeasonSetupState* state, SeasonPreset preset, int num_teams)
{
    state->preset = preset;
    if (preset != SEASON_PRESET_CUSTOM) {
        state->config = season_config_for_preset(preset, num_teams);
    }
}

// One setup control acted on — by a click, or by Action 1 on the focused control. Returns 1 to start.
static int setup_activate(SeasonSetupState* state, int focus, int num_teams)
{
    SeasonConfig* cfg = &state->config;
    const int po_vals[3] = {2, 4, 8};
    const int inn_vals[3] = {1, 2, 4};

    if (focus == SETUP_FOCUS_CLUB_LIST) {
        // The club is chosen by moving through the list; choosing it moves on to Start.
        state->focus = SETUP_FOCUS_START;
        return 0;
    }
    if (focus == SETUP_FOCUS_START) {
        return 1;
    }
    if (focus >= SETUP_FOCUS_PRESET && focus < SETUP_FOCUS_PRESET + SEASON_PRESET_COUNT) {
        setup_apply_preset(state, (SeasonPreset)(focus - SETUP_FOCUS_PRESET), num_teams);
        return 0;
    }
    if (focus >= SETUP_FOCUS_FORMAT && focus < SETUP_FOCUS_FORMAT + 2) {
        cfg->has_regular_season = (focus == SETUP_FOCUS_FORMAT) ? 1 : 0;
    } else if (focus >= SETUP_FOCUS_ROUNDS && focus < SETUP_FOCUS_ROUNDS + 2) {
        if (!cfg->has_regular_season) return 0;
        cfg->rounds_multiplier = focus - SETUP_FOCUS_ROUNDS + 1;
    } else if (focus >= SETUP_FOCUS_PLAYOFF && focus < SETUP_FOCUS_PLAYOFF + 3) {
        if (num_teams < po_vals[focus - SETUP_FOCUS_PLAYOFF]) return 0;
        cfg->playoff_teams = po_vals[focus - SETUP_FOCUS_PLAYOFF];
    } else if (focus >= SETUP_FOCUS_SERIES && focus < SETUP_FOCUS_SERIES + 3) {
        cfg->wins_to_advance = focus - SETUP_FOCUS_SERIES + 1;
    } else if (focus >= SETUP_FOCUS_INNINGS && focus < SETUP_FOCUS_INNINGS + 3) {
        cfg->innings_per_period = inn_vals[focus - SETUP_FOCUS_INNINGS];
    } else {
        return 0;
    }
    state->preset = SEASON_PRESET_CUSTOM;
    return 0;
}

void enter_season_setup(SeasonSetupState* state, int num_clubs)
{
    memset(state, 0, sizeof(*state));
    state->preset = SEASON_PRESET_BALANCED;
    state->config = season_config_for_preset(SEASON_PRESET_BALANCED, (num_clubs >= 2) ? num_clubs : 2);
    state->focus = SETUP_FOCUS_CLUB_LIST;
}

int season_setup_needs_pick(const SeasonSetupState* state, int num_clubs)
{
    return !state->config.has_regular_season && num_clubs > state->config.playoff_teams;
}

ScreenResult
update_season_setup(SeasonSetupState* state, int num_clubs, const KeyStates* keyStates, const PointerState* pointer)
{
    if (num_clubs < 2) return SCREEN_BACK;
    if (state->user_club >= num_clubs) state->user_club = 0;

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;

    // A click inside the club list is the list's own: a row chooses your club.
    const UiScrollListSpec spec = setup_club_list_spec(num_clubs);
    const UiScrollListResult list_res = ui_scroll_list_update(&state->club_scroll, &spec, pointer);
    if (list_res.took_click) {
        if (list_res.clicked_index >= 0 && list_res.clicked_index < num_clubs)
            state->user_club = list_res.clicked_index;
        state->focus = SETUP_FOCUS_CLUB_LIST;
        return SCREEN_STAY;
    }

    UiFocusItem items[SETUP_FOCUS_COUNT];
    setup_focus_items(state, &spec, num_clubs, items);
    const int chosen = ui_focus_chosen(items, SETUP_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return setup_activate(state, chosen, num_clubs) ? SCREEN_DONE : SCREEN_STAY;

    const UiDir dir = ui_nav_dir(&nav);
    if (nav.prev_tab || nav.next_tab) {
        // The tab keys step through the ready-made presets from anywhere on the screen, stopping at either end.
        int preset = (state->preset == SEASON_PRESET_CUSTOM) ? 0 : (int)state->preset;
        ui_tabs_step(&preset, SEASON_PRESET_CUSTOM, nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        setup_apply_preset(state, (SeasonPreset)preset, num_clubs);
    } else if (state->focus == SETUP_FOCUS_CLUB_LIST && ui_list_step(&state->user_club, num_clubs, dir)) {
        ui_scroll_list_ensure_visible(&state->club_scroll, &spec, state->user_club);
    } else {
        state->focus = ui_focus_neighbor(items, SETUP_FOCUS_COUNT, state->focus, dir);
    }
    return SCREEN_STAY;
}

int launch_new_season(
    const SeasonSetupState* state, const unsigned char* picked, Season** season_ref, const TeamCatalog* catalog,
    unsigned int* rng_seed
)
{
    if (!catalog || catalog->teams == NULL || catalog->count < 2) return 0;
    const TeamData* catalog_teams = catalog->teams;
    int catalog_count = catalog->count;

    int selected[SEASON_MAX_CLUBS];
    int num_selected = 0;
    int user_pos = 0;

    if (picked != NULL) {
        int cap = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
        for (int i = 0; i < cap && num_selected < SEASON_MAX_CLUBS; i++) {
            if (!picked[i]) continue;
            if (i == state->user_club) user_pos = num_selected;
            selected[num_selected++] = i;
        }
    } else {
        int cap = (catalog_count > SEASON_MAX_CLUBS) ? SEASON_MAX_CLUBS : catalog_count;
        for (int i = 0; i < cap; i++) {
            if (i == state->user_club) user_pos = num_selected;
            selected[num_selected++] = i;
        }
        // If user selected a club past index 31 in a huge custom pack, swap it in cleanly.
        if (state->user_club >= SEASON_MAX_CLUBS && state->user_club < catalog_count) {
            selected[0] = state->user_club;
            user_pos = 0;
        }
    }

    Season* created =
        season_create(&state->config, catalog_teams, catalog_count, selected, num_selected, user_pos, rng_seed);
    if (!created) return 0;

    season_destroy((*season_ref));
    (*season_ref) = created;
    return 1;
}

void draw_season_setup(
    const SeasonSetupState* state, const TeamData* catalog, int catalog_count, const PointerState* pointer,
    const RenderState* rs
)
{
    draw_text_2d(i18n_get(STR_SEASON_NEW), VIRTUAL_WIDTH * 0.5f, 38.0f, 64.0f, TEXT_ALIGN_CENTER);

    // Left: Your Club selector + Scout Card
    UiRect lp = setup_left_panel();
    ui_draw_panel(lp);
    draw_text_2d(i18n_get(STR_SEASON_YOUR_CLUB), lp.x + 24.0f, lp.y + 18.0f, 34.0f, TEXT_ALIGN_LEFT);
    if (catalog && catalog_count > 0) {
        UiScrollListSpec spec = setup_club_list_spec(catalog_count);
        ui_draw_team_list(&spec, &state->club_scroll, catalog, state->user_club, pointer, rs);
        if (state->focus == SETUP_FOCUS_CLUB_LIST) {
            ui_draw_focus_ring(spec.viewport);
        }
        int idx = (state->user_club >= 0 && state->user_club < catalog_count) ? state->user_club : 0;
        ui_draw_team_scout_card(setup_scout_rect(), &catalog[idx]);
    }

    // Right: Presets + Inline Rules
    UiRect rp = setup_right_panel();
    ui_draw_panel(rp);

    const StringId preset_labels[5] = {
        STR_SEASON_PRESET_BALANCED, STR_SEASON_PRESET_MINIMAL, STR_SEASON_PRESET_SUPERPESIS,
        STR_SEASON_PRESET_PLAYOFFS, STR_SEASON_PRESET_CUSTOM,
    };
    for (int p = 0; p < 5; p++) {
        UiButtonStyle st = ((int)state->preset == p) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE;
        ui_draw_button(
            setup_preset_pill_rect(p), i18n_get(preset_labels[p]), 26.0f, st, state->focus == SETUP_FOCUS_PRESET + p, 1,
            pointer
        );
    }

    render_draw_rect_2d(rp.x + 28.0f, rp.y + 112.0f, rp.w - 56.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

    const SeasonConfig* cfg = &state->config;
    draw_text_2d(i18n_get(STR_SEASON_FORMAT_LABEL), rp.x + 28.0f, rp.y + 156.0f, 30.0f, TEXT_ALIGN_LEFT);
    ui_draw_button(
        setup_format_pill_rect(0), i18n_get(STR_SEASON_FMT_FULL), 26.0f,
        cfg->has_regular_season ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->focus == SETUP_FOCUS_FORMAT, 1, pointer
    );
    ui_draw_button(
        setup_format_pill_rect(1), i18n_get(STR_SEASON_FMT_PLAYOFFS), 26.0f,
        !cfg->has_regular_season ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->focus == SETUP_FOCUS_FORMAT + 1, 1, pointer
    );

    if (cfg->has_regular_season) {
        draw_text_2d(i18n_get(STR_SEASON_ROUNDS_LABEL), rp.x + 28.0f, rp.y + 246.0f, 30.0f, TEXT_ALIGN_LEFT);
        ui_draw_button(
            setup_rounds_pill_rect(0), "1x", 28.0f, (cfg->rounds_multiplier == 1) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE,
            state->focus == SETUP_FOCUS_ROUNDS, 1, pointer
        );
        ui_draw_button(
            setup_rounds_pill_rect(1), "2x", 28.0f, (cfg->rounds_multiplier == 2) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE,
            state->focus == SETUP_FOCUS_ROUNDS + 1, 1, pointer
        );
    }

    draw_text_2d(i18n_get(STR_SEASON_PLAYOFF_CLUBS_LABEL), rp.x + 28.0f, rp.y + 336.0f, 30.0f, TEXT_ALIGN_LEFT);
    const int po_vals[3] = {2, 4, 8};
    const char* po_strs[3] = {"2", "4", "8"};
    for (int i = 0; i < 3; i++) {
        int en = (catalog_count >= po_vals[i]);
        UiButtonStyle st = (cfg->playoff_teams == po_vals[i]) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE;
        ui_draw_button(
            setup_playoff_clubs_pill_rect(i), po_strs[i], 28.0f, st, state->focus == SETUP_FOCUS_PLAYOFF + i, en,
            pointer
        );
    }

    draw_text_2d(i18n_get(STR_SEASON_SERIES_LABEL), rp.x + 28.0f, rp.y + 426.0f, 30.0f, TEXT_ALIGN_LEFT);
    const StringId bo_strs[3] = {STR_SEASON_BO1, STR_SEASON_BO3, STR_SEASON_BO5};
    for (int i = 0; i < 3; i++) {
        UiButtonStyle st = (cfg->wins_to_advance == i + 1) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE;
        ui_draw_button(
            setup_series_pill_rect(i), i18n_get(bo_strs[i]), 26.0f, st, state->focus == SETUP_FOCUS_SERIES + i, 1,
            pointer
        );
    }

    draw_text_2d(i18n_get(STR_INNINGS_PER_PERIOD), rp.x + 28.0f, rp.y + 516.0f, 30.0f, TEXT_ALIGN_LEFT);
    const int inn_vals[3] = {1, 2, 4};
    const char* inn_strs[3] = {"1", "2", "4"};
    for (int i = 0; i < 3; i++) {
        UiButtonStyle st = (cfg->innings_per_period == inn_vals[i]) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE;
        ui_draw_button(
            setup_innings_pill_rect(i), inn_strs[i], 28.0f, st, state->focus == SETUP_FOCUS_INNINGS + i, 1, pointer
        );
    }

    // Concise live summary card
    render_draw_rect_2d(rp.x + 28.0f, rp.y + 602.0f, rp.w - 56.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);
    char summary[160];
    int season_clubs = (catalog_count > SEASON_MAX_CLUBS) ? SEASON_MAX_CLUBS : catalog_count;
    int base_rounds = (season_clubs & 1) ? season_clubs : (season_clubs - 1);
    const char* inn_unit = (i18n_get_language() == LANG_FI) ? "vp" : "inn";
    if (cfg->has_regular_season) {
        snprintf(
            summary, sizeof(summary), "%d · %dx (%d) · Top %d · %s · %d %s", season_clubs, cfg->rounds_multiplier,
            base_rounds * cfg->rounds_multiplier, cfg->playoff_teams, i18n_get(bo_strs[cfg->wins_to_advance - 1]),
            cfg->innings_per_period, inn_unit
        );
    } else {
        snprintf(
            summary, sizeof(summary), "%s · %d · %s · %d %s", i18n_get(STR_SEASON_FMT_PLAYOFFS), cfg->playoff_teams,
            i18n_get(bo_strs[cfg->wins_to_advance - 1]), cfg->innings_per_period, inn_unit
        );
    }
    draw_text_2d_fit(summary, rp.x + 28.0f, rp.y + 634.0f, rp.w - 56.0f, 30.0f, TEXT_ALIGN_LEFT);

    const char* cta = (!cfg->has_regular_season && catalog_count > cfg->playoff_teams) ? i18n_get(STR_SEASON_PICK_CLUBS)
                                                                                       : i18n_get(STR_SEASON_START);
    ui_draw_button(setup_start_btn_rect(), cta, 34.0f, UI_BTN_PRIMARY, state->focus == SETUP_FOCUS_START, 1, pointer);
}
