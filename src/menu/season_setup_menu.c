#include "season_setup_menu.h"

#include <stdio.h>
#include <string.h>
#include "font.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "i18n.h"
#include "log.h"
#include "render.h"
#include "ui_layout.h"

#define SETUP_WIDE_LEAST 1100.0f
#define SETUP_PAD 16.0f
#define SETUP_ROW_GAP 12.0f
#define SETUP_PILL_GAP 10.0f
#define SETUP_CLUB_HEAD_H 38.0f
#define SETUP_NARROW_MOST_W 960.0f
#define SETUP_LABEL_MIN 220.0f
#define SETUP_LABEL_MAX 330.0f

static const SeasonRegularFormat regular_formats[] = {
    SEASON_REGULAR_SHORTENED,
    SEASON_REGULAR_ONCE,
    SEASON_REGULAR_TWICE,
};
static const int playoff_sizes[] = {2, 4, 8};
static const int innings_values[] = {1, 2, 4};

enum {
    SETUP_FOCUS_PRESETS = 0, // preset tab strip: one control, Left/Right steps presets
    SETUP_FOCUS_CLUB_LIST, // club list (wide / narrow picker) or "Your club" choice button (narrow rules)
    SETUP_FOCUS_FORMAT, // 2 choices
    SETUP_FOCUS_ROUNDS = SETUP_FOCUS_FORMAT + 2, // up to 3 choices
    SETUP_FOCUS_PLAYOFF = SETUP_FOCUS_ROUNDS + 3, // up to 3 choices
    SETUP_FOCUS_SERIES = SETUP_FOCUS_PLAYOFF + 3, // 3 choices
    SETUP_FOCUS_INNINGS = SETUP_FOCUS_SERIES + 3, // 3 choices
    SETUP_FOCUS_START = SETUP_FOCUS_INNINGS + 3,
    SETUP_FOCUS_COUNT,
};

static void setup_preset_labels(Language lang, const char* labels[SEASON_PRESET_COUNT])
{
    static const StringId IDS[SEASON_PRESET_COUNT] = {
        STR_SEASON_PRESET_SHORT,
        STR_SEASON_PRESET_LONG,
        STR_SEASON_PRESET_PLAYOFFS,
        STR_SEASON_PRESET_CUSTOM,
    };
    for (int i = 0; i < SEASON_PRESET_COUNT; i++)
        labels[i] = i18n_get(lang, IDS[i]);
}

static int setup_playoff_count(int num_clubs)
{
    int n = 0;
    for (int i = 0; i < 3; i++) {
        if (num_clubs >= playoff_sizes[i]) n++;
    }
    return n > 0 ? n : 1;
}

static float choice_min_width(const UiMetrics* metrics, const char* const* labels, int count)
{
    const UiTextSize label_size = ui_text(metrics, UI_TEXT_LABEL);
    // Keep button words comfortably readable (at least ~72% of body/label size or role floor) before folding.
    const float min_font = label_size.least > 0.72f * label_size.units ? label_size.least : 0.72f * label_size.units;
    const UiTextSize measure = {label_size.units, min_font};
    float w = ui_labels_least_width(get_font_atlas(), labels, count, measure, UI_BUTTON_TEXT_INSET);
    const float target = ui_control_height(metrics);
    return w < target ? target : w;
}

static float label_min_width(const UiMetrics* metrics, const char* label, const char* note)
{
    const UiTextSize label_size = ui_text(metrics, UI_TEXT_LABEL);
    const float label_floor = label_size.least > 0.78f * label_size.units ? label_size.least : 0.78f * label_size.units;
    const UiTextSize measure = {label_size.units, label_floor};
    float w = ui_labels_least_width(get_font_atlas(), &label, 1, measure, 8.0f);
    if (note && note[0] != '\0') {
        const float note_w = ui_labels_least_width(get_font_atlas(), &note, 1, ui_text(metrics, UI_TEXT_CAPTION), 8.0f);
        if (note_w > w) w = note_w;
    }
    return w;
}

static float row_label_width(float base_lw, float need_lw)
{
    return need_lw > base_lw ? need_lw : base_lw;
}

static void shift_choice_row(UiChoiceRow* row, float dy)
{
    row->bounds.y += dy;
    row->label.y += dy;
    row->choices.y += dy;
    for (int i = 0; i < row->count; i++)
        row->choice[i].y += dy;
}

static void layout_rule_rows(
    SeasonSetupLayout* layout, const SeasonSetupState* state, int num_clubs, const UiFrame* ui, Language lang
)
{
    const UiMetrics* m = &ui->metrics;
    const float control_h = ui_control_height(m);
    const float label_h = ui_text(m, UI_TEXT_LABEL).units + 8.0f;
    const float sub_label_h = ui_text(m, UI_TEXT_LABEL).units + ui_text(m, UI_TEXT_CAPTION).units + 12.0f;
    const int regular = state->config.regular_format != SEASON_REGULAR_NONE;
    const int field = season_field_size(&state->config, num_clubs);
    const float x = layout->rules_viewport.x;
    const float w = layout->rules_viewport.w;

    float label_w = 0.30f * w;
    if (label_w < SETUP_LABEL_MIN) label_w = SETUP_LABEL_MIN;
    if (label_w > SETUP_LABEL_MAX) label_w = SETUP_LABEL_MAX;

    const char* fmt_labels[2] = {i18n_get(lang, STR_SEASON_FMT_FULL), i18n_get(lang, STR_SEASON_FMT_PLAYOFFS)};
    const char* series_labels[3] = {
        i18n_get(lang, STR_SEASON_BO1), i18n_get(lang, STR_SEASON_BO3), i18n_get(lang, STR_SEASON_BO5)
    };
    const char* num_labels[3] = {"2", "4", "8"};

    layout->rounds_first = season_regular_games_per_club(SEASON_REGULAR_SHORTENED, field) ? 0 : 1;
    char round_bufs[3][64];
    const char* round_labels[3];
    const int round_count = 3 - layout->rounds_first;
    for (int i = 0; i < round_count; i++) {
        const SeasonRegularFormat fmt = regular_formats[layout->rounds_first + i];
        snprintf(
            round_bufs[i], sizeof(round_bufs[i]), "%s · %d", season_regular_format_label(fmt, lang),
            season_regular_games_per_club(fmt, field)
        );
        round_labels[i] = round_bufs[i];
    }

    const float fmt_w = choice_min_width(m, fmt_labels, 2);
    const float rounds_w = choice_min_width(m, round_labels, round_count);
    const float series_w = choice_min_width(m, series_labels, 3);
    const float num_w = choice_min_width(m, num_labels, 3);

    const float club_lw = label_min_width(m, i18n_get(lang, STR_SEASON_YOUR_CLUB), NULL);
    const float fmt_lw = label_min_width(m, i18n_get(lang, STR_SEASON_FORMAT_LABEL), NULL);
    const float rounds_lw =
        label_min_width(m, i18n_get(lang, STR_SEASON_ROUNDS_LABEL), i18n_get(lang, STR_SEASON_MATCHES_PER_CLUB));
    const float po_lw =
        label_min_width(m, i18n_get(lang, regular ? STR_SEASON_PLAYOFF_CLUBS_LABEL : STR_SEASON_CLUBS_LABEL), NULL);
    const float series_lw = label_min_width(m, i18n_get(lang, STR_SEASON_SERIES_LABEL), NULL);
    const float inn_lw = label_min_width(m, i18n_get(lang, STR_INNINGS_PER_PERIOD), NULL);

    // Lay out twice if the content overflows the viewport so rows clear the scrollbar cleanly.
    for (int pass = 0; pass < 2; pass++) {
        const float avail_w = (pass == 1) ? (w - UI_SCROLLBAR_WIDTH - 8.0f) : w;
        float lw = label_w;
        if (lw > 0.36f * avail_w) lw = 0.36f * avail_w;
        float y = layout->rules_viewport.y;

        if (!layout->wide) {
            layout->club_row = ui_choice_row(
                x, y, avail_w, row_label_width(lw, club_lw), label_h, 1, 240.0f, control_h, SETUP_PILL_GAP
            );
            y += layout->club_row.bounds.h + SETUP_ROW_GAP;
        } else {
            layout->club_row = (UiChoiceRow){0};
        }

        layout->format =
            ui_choice_row(x, y, avail_w, row_label_width(lw, fmt_lw), label_h, 2, fmt_w, control_h, SETUP_PILL_GAP);
        y += layout->format.bounds.h + SETUP_ROW_GAP;

        if (regular) {
            layout->rounds = ui_choice_row(
                x, y, avail_w, row_label_width(lw, rounds_lw), sub_label_h, round_count, rounds_w, control_h,
                SETUP_PILL_GAP
            );
            y += layout->rounds.bounds.h + SETUP_ROW_GAP;
        } else {
            layout->rounds = (UiChoiceRow){0};
        }

        const int po_count = setup_playoff_count(num_clubs);
        layout->playoff_clubs = ui_choice_row(
            x, y, avail_w, row_label_width(lw, po_lw), label_h, po_count, num_w, control_h, SETUP_PILL_GAP
        );
        y += layout->playoff_clubs.bounds.h + SETUP_ROW_GAP;

        layout->series = ui_choice_row(
            x, y, avail_w, row_label_width(lw, series_lw), label_h, 3, series_w, control_h, SETUP_PILL_GAP
        );
        y += layout->series.bounds.h + SETUP_ROW_GAP;

        layout->innings =
            ui_choice_row(x, y, avail_w, row_label_width(lw, inn_lw), label_h, 3, num_w, control_h, SETUP_PILL_GAP);
        y += layout->innings.bounds.h;

        layout->rules_content_h = y - layout->rules_viewport.y;
        if (pass == 0 && ui_scroll_max_offset(layout->rules_content_h, layout->rules_viewport.h) <= 0.0f) break;
    }

    const float sy = state->rules_scroll.scroll_y;
    if (sy > 0.0f && ui_scroll_max_offset(layout->rules_content_h, layout->rules_viewport.h) > 0.0f) {
        if (!layout->wide) shift_choice_row(&layout->club_row, -sy);
        shift_choice_row(&layout->format, -sy);
        if (regular) shift_choice_row(&layout->rounds, -sy);
        shift_choice_row(&layout->playoff_clubs, -sy);
        shift_choice_row(&layout->series, -sy);
        shift_choice_row(&layout->innings, -sy);
    }
}

SeasonSetupLayout season_setup_layout(const SeasonSetupState* state, int num_clubs, const UiFrame* ui, Language lang)
{
    const UiMetrics* m = &ui->metrics;
    const float control_h = ui_control_height(m);
    const float across = ui->safe.w - 2.0f * ui_margin(ui);
    const int wide = across >= SETUP_WIDE_LEAST;
    const int picking = !wide && state->picking_club;

    const char* preset_labels[SEASON_PRESET_COUNT];
    setup_preset_labels(lang, preset_labels);
    const UiTabs tabs = ui_tabs(ui, get_font_atlas(), preset_labels, SEASON_PRESET_COUNT);

    // Wide asks for enough body height to show presets + all 5 rows without scrolling when possible (dock moves to bar
    // on a landscape phone so the whole form fits at once).
    const float wide_body_h = 2.0f * SETUP_PAD + control_h + 14.0f + 5.0f * control_h + 4.0f * SETUP_ROW_GAP;
    const UiScaffoldNeeds needs = {
        .tabs = (!wide && !picking) ? &tabs : NULL,
        .most_w = wide ? 0.0f : SETUP_NARROW_MOST_W,
        .body_h = picking ? 0.0f : wide_body_h,
        .dock_rows = picking ? 0 : 1,
    };
    SeasonSetupLayout layout = {.at = ui_scaffold(ui, &needs), .wide = wide, .picking_club = picking};

    const float row_h = ui_row_height(m);
    if (picking) {
        layout.left_panel = layout.at.body;
        layout.club_list = (UiScrollListSpec){
            .viewport = ui_inset(layout.left_panel, SETUP_PAD),
            .item_count = num_clubs,
            .row_height = row_h,
            .row_gap = UI_ROW_GAP,
            .scrollbar_w = UI_SCROLLBAR_WIDTH,
        };
        return layout;
    }

    if (wide) {
        float left_w = 0.30f * layout.at.body.w;
        if (left_w < 360.0f) left_w = 360.0f;
        if (left_w > 560.0f) left_w = 560.0f;
        const float list_full_h =
            2.0f * SETUP_PAD + SETUP_CLUB_HEAD_H + 8.0f + ui_grid_height(num_clubs, 1, row_h, UI_ROW_GAP);
        const float want_h = list_full_h > wide_body_h ? list_full_h : wide_body_h;
        const UiRect both = ui_rest(layout.at.body, want_h);
        const UiCut split = ui_cut_left(both, left_w, UI_GAP);
        layout.left_panel = split.strip;
        layout.right_panel = split.rest;

        const UiCut head = ui_cut_top(ui_inset(layout.left_panel, SETUP_PAD), SETUP_CLUB_HEAD_H, 8.0f);
        layout.club_head = head.strip;
        layout.club_list = (UiScrollListSpec){
            .viewport = head.rest,
            .item_count = num_clubs,
            .row_height = row_h,
            .row_gap = UI_ROW_GAP,
            .scrollbar_w = UI_SCROLLBAR_WIDTH,
        };

        const UiCut preset_cut = ui_cut_top(ui_inset(layout.right_panel, SETUP_PAD), control_h, 14.0f);
        layout.presets = (UiTabStripSpec){
            .bounds = preset_cut.strip,
            .count = SEASON_PRESET_COUNT,
            .gap = 10.0f,
            .columns = 0,
        };
        layout.rules_viewport = preset_cut.rest;
    } else {
        layout.presets = ui_tabs_spec(&tabs, &layout.at);
        layout.right_panel = layout.at.body;
        layout.rules_viewport = ui_inset(layout.right_panel, SETUP_PAD);
    }

    layout_rule_rows(&layout, state, num_clubs, ui, lang);

    // On tall narrow screens where all rows fit comfortably, rest the panel instead of stretching empty space.
    if (!wide) {
        const float needed_panel_h = layout.rules_content_h + 2.0f * SETUP_PAD;
        if (needed_panel_h < layout.at.body.h) {
            const UiRect rested = ui_rest(layout.at.body, needed_panel_h);
            const float dy = rested.y - layout.right_panel.y;
            layout.right_panel = rested;
            layout.rules_viewport = ui_inset(rested, SETUP_PAD);
            if (dy != 0.0f) {
                shift_choice_row(&layout.club_row, dy);
                shift_choice_row(&layout.format, dy);
                if (layout.rounds.count > 0) shift_choice_row(&layout.rounds, dy);
                shift_choice_row(&layout.playoff_clubs, dy);
                shift_choice_row(&layout.series, dy);
                shift_choice_row(&layout.innings, dy);
            }
        }
    }
    return layout;
}

static void setup_focus_items(
    const SeasonSetupState* state, const SeasonSetupLayout* layout, int clip_scroll,
    UiFocusItem items[SETUP_FOCUS_COUNT]
)
{
    memset(items, 0, sizeof(UiFocusItem) * SETUP_FOCUS_COUNT);
    if (layout->picking_club) {
        items[SETUP_FOCUS_CLUB_LIST] = (UiFocusItem){layout->club_list.viewport, 1};
        return;
    }

    const UiRect vp = layout->rules_viewport;
    if (layout->wide) {
        items[SETUP_FOCUS_CLUB_LIST] = (UiFocusItem){layout->club_list.viewport, 1};
    } else {
        items[SETUP_FOCUS_CLUB_LIST] =
            clip_scroll ? ui_scroll_focus_item(vp, layout->club_row.choice[0], 1, state->focus == SETUP_FOCUS_CLUB_LIST)
                        : (UiFocusItem){layout->club_row.choice[0], 1};
    }
    items[SETUP_FOCUS_PRESETS] = (UiFocusItem){layout->presets.bounds, 1};

    for (int i = 0; i < 2; i++) {
        const int id = SETUP_FOCUS_FORMAT + i;
        items[id] = clip_scroll ? ui_scroll_focus_item(vp, layout->format.choice[i], 1, state->focus == id)
                                : (UiFocusItem){layout->format.choice[i], 1};
    }
    for (int i = 0; i < 3; i++) {
        const int id = SETUP_FOCUS_ROUNDS + i;
        const int ok = layout->rounds.count > 0 && i >= layout->rounds_first;
        const UiRect r = ok ? layout->rounds.choice[i - layout->rounds_first] : (UiRect){0};
        items[id] = clip_scroll ? ui_scroll_focus_item(vp, r, ok, state->focus == id) : (UiFocusItem){r, ok};
    }
    for (int i = 0; i < 3; i++) {
        const int id = SETUP_FOCUS_PLAYOFF + i;
        const int ok = i < layout->playoff_clubs.count;
        const UiRect r = ok ? layout->playoff_clubs.choice[i] : (UiRect){0};
        items[id] = clip_scroll ? ui_scroll_focus_item(vp, r, ok, state->focus == id) : (UiFocusItem){r, ok};
    }
    for (int i = 0; i < 3; i++) {
        const int id = SETUP_FOCUS_SERIES + i;
        items[id] = clip_scroll ? ui_scroll_focus_item(vp, layout->series.choice[i], 1, state->focus == id)
                                : (UiFocusItem){layout->series.choice[i], 1};
    }
    for (int i = 0; i < 3; i++) {
        const int id = SETUP_FOCUS_INNINGS + i;
        items[id] = clip_scroll ? ui_scroll_focus_item(vp, layout->innings.choice[i], 1, state->focus == id)
                                : (UiFocusItem){layout->innings.choice[i], 1};
    }
    items[SETUP_FOCUS_START] = (UiFocusItem){layout->at.way_on, 1};
}

static void setup_apply_preset(SeasonSetupState* state, SeasonPreset preset, int num_teams)
{
    state->preset = preset;
    if (preset != SEASON_PRESET_CUSTOM) {
        state->config = season_config_for_preset(preset, num_teams);
    }
}

static int setup_activate(SeasonSetupState* state, const SeasonSetupLayout* layout, int focus)
{
    SeasonConfig* cfg = &state->config;
    if (focus == SETUP_FOCUS_CLUB_LIST) {
        if (layout->wide) {
            state->focus = SETUP_FOCUS_START;
        } else if (layout->picking_club) {
            state->picking_club = 0;
            state->focus = SETUP_FOCUS_CLUB_LIST;
        } else {
            state->picking_club = 1;
            state->club_in_view = -1;
            state->focus = SETUP_FOCUS_CLUB_LIST;
        }
        return 0;
    }
    if (focus == SETUP_FOCUS_START) {
        return 1;
    }
    if (focus == SETUP_FOCUS_FORMAT) {
        if (cfg->regular_format == SEASON_REGULAR_NONE) cfg->regular_format = SEASON_REGULAR_ONCE;
    } else if (focus == SETUP_FOCUS_FORMAT + 1) {
        cfg->regular_format = SEASON_REGULAR_NONE;
    } else if (focus >= SETUP_FOCUS_ROUNDS && focus < SETUP_FOCUS_PLAYOFF) {
        cfg->regular_format = regular_formats[focus - SETUP_FOCUS_ROUNDS];
    } else if (focus >= SETUP_FOCUS_PLAYOFF && focus < SETUP_FOCUS_SERIES) {
        cfg->playoff_teams = playoff_sizes[focus - SETUP_FOCUS_PLAYOFF];
    } else if (focus >= SETUP_FOCUS_SERIES && focus < SETUP_FOCUS_INNINGS) {
        cfg->wins_to_advance = focus - SETUP_FOCUS_SERIES + 1;
    } else if (focus >= SETUP_FOCUS_INNINGS && focus < SETUP_FOCUS_START) {
        cfg->innings_per_period = innings_values[focus - SETUP_FOCUS_INNINGS];
    } else {
        return 0;
    }
    state->preset = SEASON_PRESET_CUSTOM;
    return 0;
}

void enter_season_setup(SeasonSetupState* state, int num_clubs)
{
    memset(state, 0, sizeof(*state));
    state->preset = SEASON_PRESET_SHORT;
    state->config = season_config_for_preset(SEASON_PRESET_SHORT, num_clubs);
    state->club_in_view = -1;
    state->focus = SETUP_FOCUS_CLUB_LIST;
}

int season_setup_needs_pick(const SeasonSetupState* state, int num_clubs)
{
    return num_clubs > season_field_size(&state->config, num_clubs);
}

static void show_chosen_club(SeasonSetupState* state, const SeasonSetupLayout* layout)
{
    if (!layout->wide && !layout->picking_club) return;
    if (state->club_in_view == state->user_club) return;
    ui_scroll_list_ensure_visible(&state->club_scroll, &layout->club_list, state->user_club);
    state->club_in_view = state->user_club;
}

ScreenResult update_season_setup(
    SeasonSetupState* state, int num_clubs, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui,
    Language lang
)
{
    if (num_clubs < 2) return SCREEN_BACK;
    if (state->user_club >= num_clubs) state->user_club = 0;

    SeasonSetupLayout layout = season_setup_layout(state, num_clubs, ui, lang);
    if (layout.wide && state->picking_club) state->picking_club = 0;
    show_chosen_club(state, &layout);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) {
        if (state->picking_club) {
            state->picking_club = 0;
            state->focus = SETUP_FOCUS_CLUB_LIST;
            return SCREEN_STAY;
        }
        return SCREEN_BACK;
    }

    if (layout.picking_club) {
        const UiScrollListResult res = ui_scroll_list_update(&state->club_scroll, &layout.club_list, pointer);
        if (res.took_click) {
            if (res.clicked_index >= 0 && res.clicked_index < num_clubs) {
                state->user_club = res.clicked_index;
                state->picking_club = 0;
                state->focus = SETUP_FOCUS_CLUB_LIST;
            }
            return SCREEN_STAY;
        }
        if (nav.confirm) {
            state->picking_club = 0;
            state->focus = SETUP_FOCUS_CLUB_LIST;
            return SCREEN_STAY;
        }
        if (ui_list_step(&state->user_club, num_clubs, ui_nav_dir(&nav))) {
            ui_scroll_list_ensure_visible(&state->club_scroll, &layout.club_list, state->user_club);
            state->club_in_view = state->user_club;
        }
        return SCREEN_STAY;
    }

    ui_scroll_pane_update(
        &state->rules_scroll, layout.rules_viewport, layout.rules_content_h, UI_SCROLLBAR_WIDTH, pointer
    );
    layout = season_setup_layout(state, num_clubs, ui, lang);

    if (layout.wide) {
        const UiScrollListResult list_res = ui_scroll_list_update(&state->club_scroll, &layout.club_list, pointer);
        if (list_res.took_click) {
            if (list_res.clicked_index >= 0 && list_res.clicked_index < num_clubs)
                state->user_club = list_res.clicked_index;
            state->focus = SETUP_FOCUS_CLUB_LIST;
            state->club_in_view = state->user_club;
            return SCREEN_STAY;
        }
    }

    const int clicked_preset = ui_tab_strip_update(&layout.presets, pointer);
    if (clicked_preset >= 0) {
        setup_apply_preset(state, (SeasonPreset)clicked_preset, num_clubs);
        state->focus = SETUP_FOCUS_PRESETS;
        return SCREEN_STAY;
    }

    UiFocusItem visible[SETUP_FOCUS_COUNT];
    UiFocusItem all[SETUP_FOCUS_COUNT];
    setup_focus_items(state, &layout, 1, visible);
    setup_focus_items(state, &layout, 0, all);

    // If a format change hid the focused rounds pill, hand focus to Format.
    if (state->focus < 0 || state->focus >= SETUP_FOCUS_COUNT || !all[state->focus].enabled) {
        state->focus = SETUP_FOCUS_FORMAT;
    }

    const PointerState* rules_ptr =
        (pointer && !state->rules_scroll.drag_active && !state->rules_scroll.thumb_drag) ? pointer : NULL;
    const int chosen = ui_focus_chosen(visible, SETUP_FOCUS_COUNT, rules_ptr, &nav, &state->focus);
    if (chosen >= 0) return setup_activate(state, &layout, chosen) ? SCREEN_DONE : SCREEN_STAY;

    const UiDir dir = ui_nav_dir(&nav);
    if (nav.prev_tab || nav.next_tab) {
        int preset = state->preset;
        if (ui_tabs_step(&preset, SEASON_PRESET_COUNT, nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT)) {
            setup_apply_preset(state, (SeasonPreset)preset, num_clubs);
            state->focus = SETUP_FOCUS_PRESETS;
        }
        return SCREEN_STAY;
    }
    if (layout.wide && state->focus == SETUP_FOCUS_CLUB_LIST && ui_list_step(&state->user_club, num_clubs, dir)) {
        ui_scroll_list_ensure_visible(&state->club_scroll, &layout.club_list, state->user_club);
        state->club_in_view = state->user_club;
        return SCREEN_STAY;
    }
    if (state->focus == SETUP_FOCUS_PRESETS) {
        int preset = state->preset;
        if (!(layout.at.dock_in_bar && dir == UI_DIR_RIGHT && preset + 1 >= SEASON_PRESET_COUNT) &&
            ui_tabs_step(&preset, SEASON_PRESET_COUNT, dir)) {
            setup_apply_preset(state, (SeasonPreset)preset, num_clubs);
            return SCREEN_STAY;
        }
    }

    // Choice rows inside the scrolling rules pane: Format..Innings on wide, Club..Innings on narrow.
    const int pane_first = layout.wide ? SETUP_FOCUS_FORMAT : SETUP_FOCUS_CLUB_LIST;
    ui_scroll_pane_move_focus(
        &state->rules_scroll, layout.rules_viewport, layout.rules_content_h, all, visible, SETUP_FOCUS_COUNT,
        pane_first, SETUP_FOCUS_START - pane_first, &state->focus, dir
    );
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

    int selected[SEASON_NEW_CLUB_LIMIT];
    const int field = season_field_size(&state->config, catalog_count);
    int num_selected = 0;
    int user_pos = -1;
    for (int i = 0; i < catalog_count; i++) {
        if (picked != NULL && !picked[i]) continue;
        if (num_selected == field) {
            num_selected++;
            break;
        }
        if (i == state->user_club) user_pos = num_selected;
        selected[num_selected++] = i;
    }
    if (num_selected != field || user_pos < 0 || (picked == NULL && field != catalog_count)) {
        pnb_log(LOG_WARN, "Cannot start Season: expected %d teams including the player's team", field);
        return 0;
    }

    Season* created =
        season_create(&state->config, catalog_teams, catalog_count, selected, num_selected, user_pos, rng_seed);
    if (!created) return 0;

    season_autosave(created);
    season_destroy((*season_ref));
    (*season_ref) = created;
    return 1;
}

static void draw_club_choice_button(
    UiRect r, const TeamData* club, const UiMetrics* metrics, int focused, const PointerState* pointer
)
{
    const UiButtonResult st = ui_button_interact(r, pointer, 1);
    const char* name = club ? club->name : "";
    const int light = ui_draw_row_bg(r, name, focused, 0, st.hovered, st.pressed, 0);
    const UiRect inner = ui_inset(r, 12.0f);
    const float cy = r.y + 0.5f * r.h;
    const float swatch = 26.0f;
    const UiCut arrow = ui_cut_right(inner, 22.0f, 8.0f);
    if (club != NULL) {
        const UiCut kit = ui_cut_left(arrow.rest, swatch, 10.0f);
        ui_draw_kit_swatch((UiRect){kit.strip.x, cy - 0.5f * swatch, swatch, swatch}, &club->kit);
        ui_draw_words_left(name, kit.rest.x, cy, kit.rest.w, ui_text(metrics, UI_TEXT_LABEL), light);
    }
    ui_draw_words_left(">", arrow.strip.x, cy, arrow.strip.w, ui_text(metrics, UI_TEXT_LABEL), light);
}

static void draw_choice_pills(
    const UiChoiceRow* row, const char* const* labels, int active_index, int focus_base, int current_focus,
    const UiMetrics* metrics, const PointerState* pointer
)
{
    const UiTextSize words = ui_text(metrics, UI_TEXT_LABEL);
    for (int i = 0; i < row->count; i++) {
        ui_draw_button(
            row->choice[i], labels[i], words, i == active_index ? UI_BTN_PRIMARY : UI_BTN_SUBTLE,
            current_focus == focus_base + i, 1, pointer
        );
    }
}

void draw_season_setup(
    const SeasonSetupState* state, const TeamData* catalog, int catalog_count, const PointerState* pointer,
    const UiFrame* ui, const ScreenGeometry* screen, Language lang
)
{
    const UiMetrics* m = &ui->metrics;
    const SeasonSetupLayout layout = season_setup_layout(state, catalog_count, ui, lang);

    if (layout.picking_club) {
        ui_draw_heading(layout.at.heading, i18n_get(lang, STR_SEASON_YOUR_CLUB), NULL, m);
        ui_draw_panel(layout.left_panel);
        if (catalog && catalog_count > 0) {
            ui_draw_team_list(&layout.club_list, &state->club_scroll, catalog, state->user_club, m, pointer, screen);
            ui_draw_focus_ring(layout.club_list.viewport);
        }
        return;
    }

    const char* preset_labels[SEASON_PRESET_COUNT];
    setup_preset_labels(lang, preset_labels);

    if (layout.wide) {
        ui_draw_heading(layout.at.heading, i18n_get(lang, STR_SEASON_NEW), NULL, m);
        ui_draw_panel(layout.left_panel);
        const UiRect head = layout.club_head;
        const float cy = head.y + 0.5f * head.h;
        ui_draw_words_left(i18n_get(lang, STR_SEASON_YOUR_CLUB), head.x, cy, head.w, ui_text(m, UI_TEXT_LABEL), 0);
        if (catalog && catalog_count > 0) {
            ui_draw_team_list(&layout.club_list, &state->club_scroll, catalog, state->user_club, m, pointer, screen);
            if (state->focus == SETUP_FOCUS_CLUB_LIST) ui_draw_focus_ring(layout.club_list.viewport);
        }
    } else {
        ui_draw_tab_strip(
            &layout.presets, preset_labels, (int)state->preset, ui_text(m, UI_TEXT_LABEL),
            state->focus == SETUP_FOCUS_PRESETS, pointer
        );
    }

    ui_draw_panel(layout.right_panel);
    if (layout.wide) {
        ui_draw_tab_strip(
            &layout.presets, preset_labels, (int)state->preset, ui_text(m, UI_TEXT_LABEL),
            state->focus == SETUP_FOCUS_PRESETS, pointer
        );
        const UiRect p = layout.presets.bounds;
        render_draw_rect_2d(p.x, p.y + p.h + 6.0f, p.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);
    }

    const SeasonConfig* cfg = &state->config;
    const int regular = cfg->regular_format != SEASON_REGULAR_NONE;
    const int field = season_field_size(cfg, catalog_count);
    const UiRect vp = layout.rules_viewport;
    const PointerState* vp_ptr = (pointer && !pointer->dragging && !state->rules_scroll.thumb_drag &&
                                  ui_rect_contains(vp, pointer->x, pointer->y))
                                     ? pointer
                                     : NULL;

    render_set_scissor_2d(screen, layout.right_panel.x, vp.y - 6.0f, layout.right_panel.w, vp.h + 12.0f);
    if (!layout.wide) {
        const TeamData* club =
            (catalog && state->user_club >= 0 && state->user_club < catalog_count) ? &catalog[state->user_club] : NULL;
        ui_draw_choice_label(layout.club_row.label, i18n_get(lang, STR_SEASON_YOUR_CLUB), NULL, m);
        draw_club_choice_button(layout.club_row.choice[0], club, m, state->focus == SETUP_FOCUS_CLUB_LIST, vp_ptr);
    }

    const char* fmt_labels[2] = {i18n_get(lang, STR_SEASON_FMT_FULL), i18n_get(lang, STR_SEASON_FMT_PLAYOFFS)};
    ui_draw_choice_label(layout.format.label, i18n_get(lang, STR_SEASON_FORMAT_LABEL), NULL, m);
    draw_choice_pills(&layout.format, fmt_labels, regular ? 0 : 1, SETUP_FOCUS_FORMAT, state->focus, m, vp_ptr);

    if (regular) {
        char round_bufs[3][64];
        const char* round_labels[3];
        int active_round = 0;
        for (int i = 0; i < layout.rounds.count; i++) {
            const SeasonRegularFormat fmt = regular_formats[layout.rounds_first + i];
            snprintf(
                round_bufs[i], sizeof(round_bufs[i]), "%s · %d", season_regular_format_label(fmt, lang),
                season_regular_games_per_club(fmt, field)
            );
            round_labels[i] = round_bufs[i];
            if (cfg->regular_format == fmt) active_round = i;
        }
        ui_draw_choice_label(
            layout.rounds.label, i18n_get(lang, STR_SEASON_ROUNDS_LABEL), i18n_get(lang, STR_SEASON_MATCHES_PER_CLUB), m
        );
        draw_choice_pills(
            &layout.rounds, round_labels, active_round, SETUP_FOCUS_ROUNDS + layout.rounds_first, state->focus, m,
            vp_ptr
        );
    }

    const char* po_labels[3] = {"2", "4", "8"};
    int active_po = 0;
    for (int i = 0; i < layout.playoff_clubs.count; i++) {
        if (cfg->playoff_teams == playoff_sizes[i]) active_po = i;
    }
    ui_draw_choice_label(
        layout.playoff_clubs.label, i18n_get(lang, regular ? STR_SEASON_PLAYOFF_CLUBS_LABEL : STR_SEASON_CLUBS_LABEL),
        NULL, m
    );
    draw_choice_pills(&layout.playoff_clubs, po_labels, active_po, SETUP_FOCUS_PLAYOFF, state->focus, m, vp_ptr);

    const char* series_labels[3] = {
        i18n_get(lang, STR_SEASON_BO1), i18n_get(lang, STR_SEASON_BO3), i18n_get(lang, STR_SEASON_BO5)
    };
    ui_draw_choice_label(layout.series.label, i18n_get(lang, STR_SEASON_SERIES_LABEL), NULL, m);
    draw_choice_pills(
        &layout.series, series_labels, cfg->wins_to_advance - 1, SETUP_FOCUS_SERIES, state->focus, m, vp_ptr
    );

    const char* inn_labels[3] = {"1", "2", "4"};
    int active_inn = 1;
    for (int i = 0; i < 3; i++) {
        if (cfg->innings_per_period == innings_values[i]) active_inn = i;
    }
    ui_draw_choice_label(layout.innings.label, i18n_get(lang, STR_INNINGS_PER_PERIOD), NULL, m);
    draw_choice_pills(&layout.innings, inn_labels, active_inn, SETUP_FOCUS_INNINGS, state->focus, m, vp_ptr);
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout.rules_content_h, UI_SCROLLBAR_WIDTH, &state->rules_scroll, pointer);

    if (regular) {
        char count[64];
        snprintf(count, sizeof(count), i18n_get(lang, STR_SEASON_CLUB_COUNT_FMT), field);
        ui_draw_hint(layout.at.hint, count, m);
    }
    const StringId cta = season_setup_needs_pick(state, catalog_count) ? STR_SEASON_PICK_CLUBS : STR_SEASON_START;
    ui_draw_button(
        layout.at.way_on, i18n_get(lang, cta), ui_text(m, UI_TEXT_BODY), UI_BTN_PRIMARY,
        state->focus == SETUP_FOCUS_START, 1, pointer
    );
}
