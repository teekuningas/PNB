#include "season_hub_menu.h"

#include <stdio.h>
#include <string.h>
#include "font.h"
#include "i18n.h"
#include "menu_helpers.h"
#include "render.h"
#include "ui_draw.h"
#include "ui_layout.h"

enum {
    HUB_FOCUS_TABS = 0, // the tab strip: one control, whose choice is the tab shown
    HUB_FOCUS_SAVE,
    HUB_FOCUS_BODY,
    HUB_FOCUS_ROUND_PREV,
    HUB_FOCUS_ROUND_NEXT,
    HUB_FOCUS_STATS_BATTERS,
    HUB_FOCUS_STATS_RUNNERS,
    HUB_FOCUS_MAIN,
    HUB_FOCUS_COUNT,
};

#define HUB_PANEL_PAD 16.0f
#define HUB_BANNER_GAP 10.0f
#define HUB_SCROLL_STEP 144.0f
#define HUB_BANNER_WIDE 740.0f
#define HUB_SCHED_WIDE 680.0f
#define HUB_BRACKET_HEAD_H 34.0f
#define HUB_BRACKET_CARD_H 108.0f
#define HUB_BRACKET_FINAL_H 126.0f
#define HUB_BRACKET_GAP 10.0f
// The leaderboard's length on the Stats page.
#define HUB_STATS_ROWS 20

static const SeasonHubTab full_tabs[] = {
    SEASON_HUB_TAB_STANDINGS, SEASON_HUB_TAB_SCHEDULE, SEASON_HUB_TAB_PLAYOFFS,
    SEASON_HUB_TAB_STATS,     SEASON_HUB_TAB_SETTINGS,
};
static const SeasonHubTab playoffs_tabs[] = {
    SEASON_HUB_TAB_PLAYOFFS,
    SEASON_HUB_TAB_SCHEDULE,
    SEASON_HUB_TAB_STATS,
    SEASON_HUB_TAB_SETTINGS,
};

static int hub_tab_count(int has_regular)
{
    return has_regular ? (int)(sizeof(full_tabs) / sizeof(*full_tabs))
                       : (int)(sizeof(playoffs_tabs) / sizeof(*playoffs_tabs));
}

static SeasonHubTab hub_visible_tab_to_enum(int has_regular, int vis_idx)
{
    return (has_regular ? full_tabs : playoffs_tabs)[vis_idx];
}

static int hub_enum_to_visible_tab(int has_regular, SeasonHubTab tab)
{
    const int n = hub_tab_count(has_regular);
    for (int i = 0; i < n; i++) {
        if (hub_visible_tab_to_enum(has_regular, i) == tab) return i;
    }
    return 0;
}

static void hub_tab_labels(int has_regular, Language lang, const char* labels[SEASON_HUB_TAB_COUNT])
{
    static const StringId tab_names[SEASON_HUB_TAB_COUNT] = {
        [SEASON_HUB_TAB_STANDINGS] = STR_SEASON_TAB_STANDINGS, [SEASON_HUB_TAB_SCHEDULE] = STR_SEASON_TAB_SCHEDULE,
        [SEASON_HUB_TAB_PLAYOFFS] = STR_SEASON_TAB_PLAYOFFS,   [SEASON_HUB_TAB_STATS] = STR_SEASON_TAB_STATS,
        [SEASON_HUB_TAB_SETTINGS] = STR_SEASON_TAB_SETTINGS,
    };
    const int n = hub_tab_count(has_regular);
    for (int i = 0; i < n; i++)
        labels[i] = i18n_get(lang, tab_names[hub_visible_tab_to_enum(has_regular, i)]);
}

const char* season_playoff_step_name(int step, int has_bronze, Language lang)
{
    if (step == 0) return i18n_get(lang, STR_SEASON_PHASE_QF);
    if (step == 1) return i18n_get(lang, STR_SEASON_PHASE_SF);
    return i18n_get(lang, has_bronze ? STR_SEASON_PHASE_FINALS_DAY : STR_SEASON_PHASE_FINAL);
}

static int hub_schedule_match_count(const SeasonHubState* state, const Season* season)
{
    if (season->config.regular_format == SEASON_REGULAR_NONE || season->num_regular_rounds <= 0) {
        SeasonScheduledSlot slots[SEASON_MAX_DAY_MATCHES];
        return season_get_todays_matches(season, slots, SEASON_MAX_DAY_MATCHES);
    }
    int rnd = state->round_view;
    if (rnd < 0) rnd = 0;
    if (rnd >= season->num_regular_rounds) rnd = season->num_regular_rounds - 1;
    const int base = rnd * season->games_per_round;
    int count = 0;
    for (int g = 0; g < season->games_per_round; g++) {
        const SeasonMatch* m = &season->regular_matches[base + g];
        if (m->club_a >= 0 && m->club_b >= 0) count++;
    }
    return count;
}

static float hub_bracket_stacked_height(int playoff_teams)
{
    if (playoff_teams == 8) {
        const float qf = HUB_BRACKET_HEAD_H + 4.0f * HUB_BRACKET_CARD_H + 3.0f * HUB_BRACKET_GAP;
        const float sf = HUB_BRACKET_HEAD_H + 2.0f * HUB_BRACKET_CARD_H + HUB_BRACKET_GAP;
        const float fin = HUB_BRACKET_HEAD_H + 2.0f * HUB_BRACKET_FINAL_H + HUB_BRACKET_GAP;
        return qf + 16.0f + sf + 16.0f + fin;
    }
    if (playoff_teams == 4) {
        const float sf = HUB_BRACKET_HEAD_H + 2.0f * HUB_BRACKET_CARD_H + HUB_BRACKET_GAP;
        const float fin = HUB_BRACKET_HEAD_H + 2.0f * HUB_BRACKET_FINAL_H + HUB_BRACKET_GAP;
        return sf + 16.0f + fin;
    }
    return HUB_BRACKET_FINAL_H + 24.0f;
}

typedef struct {
    const char* label;
    const char* value;
} HubSettingEntry;

static int hub_collect_settings(const Season* season, Language lang, char bufs[4][16], HubSettingEntry out[7])
{
    static const StringId series_names[] = {STR_SEASON_BO1, STR_SEASON_BO3, STR_SEASON_BO5};
    const SeasonConfig* cfg = &season->config;
    const int regular = cfg->regular_format != SEASON_REGULAR_NONE;
    snprintf(bufs[0], 16, "%d", season_regular_games_per_club(cfg->regular_format, season->num_clubs));
    snprintf(bufs[1], 16, "%d", season->num_clubs);
    snprintf(bufs[2], 16, "%d", cfg->playoff_teams);
    snprintf(bufs[3], 16, "%d", cfg->innings_per_period);

    const struct {
        StringId label;
        const char* value;
    } all[7] = {
        {STR_SEASON_FORMAT_LABEL, i18n_get(lang, regular ? STR_SEASON_FMT_FULL : STR_SEASON_FMT_PLAYOFFS)},
        {STR_SEASON_CLUBS_LABEL, bufs[1]},
        {STR_SEASON_ROUNDS_LABEL, regular ? season_regular_format_label(cfg->regular_format, lang) : NULL},
        {STR_SEASON_MATCHES_PER_CLUB, regular ? bufs[0] : NULL},
        {STR_SEASON_PLAYOFF_CLUBS_LABEL, regular ? bufs[2] : NULL},
        {STR_SEASON_SERIES_LABEL, i18n_get(lang, series_names[cfg->wins_to_advance - 1])},
        {STR_INNINGS_PER_PERIOD, bufs[3]},
    };
    int n = 0;
    for (int i = 0; i < 7; i++) {
        if (!all[i].value) continue;
        out[n].label = i18n_get(lang, all[i].label);
        out[n].value = all[i].value;
        n++;
    }
    return n;
}

static float hub_settings_layout_rows(
    const Season* season, UiRect viewport, const UiMetrics* m, Language lang, UiChoiceRow out_rows[7], int* out_count
)
{
    char bufs[4][16];
    HubSettingEntry entries[7];
    const int count = hub_collect_settings(season, lang, bufs, entries);
    if (out_count) *out_count = count;

    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    const UiTextSize value_sz = ui_text(m, UI_TEXT_BODY);
    const float label_h = label_sz.units + 10.0f;
    const float val_h = value_sz.units + 12.0f;
    const float row_gap = 12.0f;
    const UiTextSize measure_l = {label_sz.units, label_sz.units};
    const UiTextSize measure_v = {
        value_sz.units, value_sz.least > 0.78f * value_sz.units ? value_sz.least : 0.78f * value_sz.units
    };

    float max_lw = 0.0f;
    for (int i = 0; i < count; i++) {
        const float w = ui_labels_least_width(get_font_atlas(), &entries[i].label, 1, measure_l, 20.0f);
        if (w > max_lw) max_lw = w;
    }

    float content_h = 0.0f;
    for (int pass = 0; pass < 2; pass++) {
        const float avail_w = (pass == 1) ? (viewport.w - UI_SCROLLBAR_WIDTH - 10.0f) : viewport.w;
        const float row_w = avail_w > 1100.0f ? 1100.0f : avail_w;
        const float row_x = viewport.x + 0.5f * (avail_w - row_w);
        float base_lw = 0.44f * row_w;
        if (base_lw < max_lw) base_lw = max_lw;
        float y = viewport.y;
        for (int i = 0; i < count; i++) {
            const float vw = ui_labels_least_width(get_font_atlas(), &entries[i].value, 1, measure_v, 16.0f);
            const UiChoiceRow row = ui_choice_row(row_x, y, row_w, base_lw, label_h, 1, vw, val_h, 16.0f);
            if (out_rows) out_rows[i] = row;
            y += row.bounds.h + row_gap;
        }
        content_h = (count > 0) ? (y - viewport.y - row_gap) : 0.0f;
        if (pass == 0 && ui_scroll_max_offset(content_h, viewport.h) <= 0.0f) break;
    }
    return content_h;
}

SeasonHubLayout season_hub_layout(const SeasonHubState* state, const Season* season, const UiFrame* ui, Language lang)
{
    const UiMetrics* m = &ui->metrics;
    const int has_reg = season->config.regular_format != SEASON_REGULAR_NONE;
    const int tcount = hub_tab_count(has_reg);
    const char* tlabels[SEASON_HUB_TAB_COUNT];
    hub_tab_labels(has_reg, lang, tlabels);
    const UiTabs tabs = ui_tabs(ui, get_font_atlas(), tlabels, tcount);

    const UiScaffoldNeeds needs = {
        .tabs = &tabs,
        .body_h = 340.0f,
        .dock_rows = 1,
        .beside_w = UI_LESSER_WIDTH,
    };
    SeasonHubLayout layout = {.at = ui_scaffold(ui, &needs)};
    layout.tabs = ui_tabs_spec(&tabs, &layout.at);

    // Dock: Keep a copy / Retry on the left, optional status message beside it when wide, day's way-on on the right.
    layout.save = layout.at.beside;
    const float save_want = 240.0f;
    if (layout.save.w > save_want) layout.save.w = save_want;
    if (layout.at.beside.w < 210.0f && layout.at.beside.y == layout.at.way_on.y) {
        const float dock_right = layout.at.way_on.x + layout.at.way_on.w;
        const float dock_w = dock_right - layout.at.beside.x - UI_GAP;
        const float save_w = dock_w * 0.46f;
        layout.save.w = save_w;
        layout.at.way_on.x = layout.save.x + save_w + UI_GAP;
        layout.at.way_on.w = dock_right - layout.at.way_on.x;
    }
    if (layout.at.beside.w > layout.save.w + 150.0f) {
        layout.save_status = (UiRect){
            layout.save.x + layout.save.w + 16.0f,
            layout.save.y,
            layout.at.beside.w - layout.save.w - 16.0f,
            layout.save.h,
        };
    }

    // Body: compact "who plays today" banner at top, tab panel beneath.
    const float control_h = ui_control_height(m);
    const float label_h = ui_text(m, UI_TEXT_LABEL).units;
    const float cap_h = ui_text(m, UI_TEXT_CAPTION).units;
    layout.banner_wide = (layout.at.body.w >= HUB_BANNER_WIDE) ? 1 : 0;
    const float banner_h = layout.banner_wide ? (label_h + 24.0f > 54.0f ? label_h + 24.0f : 54.0f)
                                              : (cap_h + label_h + 28.0f > 78.0f ? cap_h + label_h + 28.0f : 78.0f);
    const UiCut top_split = ui_cut_top(layout.at.body, banner_h, HUB_BANNER_GAP);
    layout.banner = top_split.strip;
    layout.panel = top_split.rest;

    const UiRect inner = ui_inset(layout.panel, HUB_PANEL_PAD);
    if (state->tab == SEASON_HUB_TAB_STANDINGS) {
        const float head_h = cap_h + 16.0f > 36.0f ? cap_h + 16.0f : 36.0f;
        const UiCut hcut = ui_cut_top(inner, head_h, 8.0f);
        layout.header = hcut.strip;
        layout.viewport = hcut.rest;
        layout.row_h = label_h + 14.0f > 42.0f ? label_h + 14.0f : 42.0f;
        layout.row_gap = UI_ROW_GAP;
        layout.content_h =
            (season->num_clubs > 0) ? ((float)season->num_clubs * (layout.row_h + layout.row_gap) + 8.0f) : 0.0f;
        layout.has_scrollbar = ui_scroll_max_offset(layout.content_h, layout.viewport.h) > 0.0f;
    } else if (state->tab == SEASON_HUB_TAB_SCHEDULE) {
        if (has_reg && season->num_regular_rounds > 0) {
            const char* nav_labels[2] = {i18n_get(lang, STR_UI_PREV), i18n_get(lang, STR_UI_NEXT)};
            const UiTextSize btn_sz = ui_text(m, UI_TEXT_LABEL);
            float btn_w = ui_labels_least_width(get_font_atlas(), nav_labels, 2, btn_sz, UI_BUTTON_TEXT_INSET);
            if (btn_w < 136.0f) btn_w = 136.0f;
            if (btn_w > 220.0f) btn_w = 220.0f;
            if (btn_w > 0.34f * inner.w) btn_w = 0.34f * inner.w;
            if (btn_w < m->target_floor) btn_w = m->target_floor;

            const int legend_below = (inner.w < 760.0f);
            const float head_h = legend_below ? (control_h + cap_h + 10.0f) : (control_h + 10.0f);
            const UiCut hcut = ui_cut_top(inner, head_h, 10.0f);
            layout.header = hcut.strip;
            layout.viewport = hcut.rest;
            layout.sched_prev = (UiRect){layout.header.x, layout.header.y, btn_w, control_h};
            layout.sched_next = (UiRect){layout.header.x + layout.header.w - btn_w, layout.header.y, btn_w, control_h};
        } else {
            const float head_h = label_h + 14.0f;
            const UiCut hcut = ui_cut_top(inner, head_h, 10.0f);
            layout.header = hcut.strip;
            layout.viewport = hcut.rest;
        }
        const int match_count = hub_schedule_match_count(state, season);
        layout.row_gap = 10.0f;
        for (int pass = 0; pass < 2; pass++) {
            const float sb = (pass == 1) ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
            layout.sched_wide = (layout.viewport.w - sb >= HUB_SCHED_WIDE) ? 1 : 0;
            layout.row_h = layout.sched_wide ? 70.0f : 86.0f;
            layout.content_h =
                (match_count > 0) ? ((float)match_count * (layout.row_h + layout.row_gap) - layout.row_gap) : 0.0f;
            layout.has_scrollbar = ui_scroll_max_offset(layout.content_h, layout.viewport.h) > 0.0f;
            if (pass == 0 && !layout.has_scrollbar) break;
        }
    } else if (state->tab == SEASON_HUB_TAB_PLAYOFFS) {
        const int n = season->config.playoff_teams;
        const int has_note = (season->phase == SEASON_PHASE_REGULAR) || (has_reg && n == 8);
        if (has_note) {
            const UiCut hcut = ui_cut_top(inner, cap_h + 10.0f, 8.0f);
            layout.header = hcut.strip;
            layout.viewport = hcut.rest;
        } else {
            layout.viewport = inner;
        }
        if (n == 8) {
            layout.bracket_wide = (layout.viewport.w >= 1020.0f && layout.viewport.h >= 490.0f) ? 1 : 0;
        } else if (n == 4) {
            layout.bracket_wide = (layout.viewport.w >= 680.0f && layout.viewport.h >= 340.0f) ? 1 : 0;
        } else {
            layout.bracket_wide = (layout.viewport.h >= HUB_BRACKET_FINAL_H) ? 1 : 0;
        }
        layout.content_h = layout.bracket_wide ? 0.0f : hub_bracket_stacked_height(n);
        layout.has_scrollbar = ui_scroll_max_offset(layout.content_h, layout.viewport.h) > 0.0f;
    } else if (state->tab == SEASON_HUB_TAB_STATS) {
        const UiCut tcut = ui_cut_top(inner, control_h, 10.0f);
        const float toggle_gap = 12.0f;
        float tw = 300.0f;
        if (2.0f * tw + toggle_gap > tcut.strip.w) tw = 0.5f * (tcut.strip.w - toggle_gap);
        layout.stats_batters = (UiRect){tcut.strip.x, tcut.strip.y, tw, control_h};
        layout.stats_runners = (UiRect){tcut.strip.x + tw + toggle_gap, tcut.strip.y, tw, control_h};

        const float head_h = cap_h + 14.0f > 34.0f ? cap_h + 14.0f : 34.0f;
        const UiCut hcut = ui_cut_top(tcut.rest, head_h, 8.0f);
        layout.header = hcut.strip;
        layout.viewport = hcut.rest;
        layout.row_h = label_h + 14.0f > 42.0f ? label_h + 14.0f : 42.0f;
        layout.row_gap = UI_ROW_GAP;
        SeasonLeaderboardEntry entries[HUB_STATS_ROWS];
        const int rows = (state->stats_mode == 0) ? season_get_top_batters(season, entries, HUB_STATS_ROWS)
                                                  : season_get_top_runners(season, entries, HUB_STATS_ROWS);
        layout.content_h = (float)rows * (layout.row_h + layout.row_gap) + 8.0f;
        layout.has_scrollbar = ui_scroll_max_offset(layout.content_h, layout.viewport.h) > 0.0f;
    } else {
        // Settings tab: read-only choice rows at rest.
        layout.viewport = inner;
        layout.content_h = hub_settings_layout_rows(season, layout.viewport, m, lang, NULL, NULL);
        layout.has_scrollbar = ui_scroll_max_offset(layout.content_h, layout.viewport.h) > 0.0f;
    }
    return layout;
}

static int hub_focus_items(
    const SeasonHubState* state, const Season* season, const SeasonHubLayout* layout, UiFocusItem items[HUB_FOCUS_COUNT]
)
{
    const int has_reg = season->config.regular_format != SEASON_REGULAR_NONE;
    const int schedule = (state->tab == SEASON_HUB_TAB_SCHEDULE && has_reg && season->num_regular_rounds > 0);
    const int stats = (state->tab == SEASON_HUB_TAB_STATS);
    items[HUB_FOCUS_TABS] = (UiFocusItem){layout->tabs.bounds, 1};
    items[HUB_FOCUS_SAVE] = (UiFocusItem){layout->save, state->copy_status != WRITE_PENDING};
    items[HUB_FOCUS_BODY] =
        (UiFocusItem){layout->viewport, ui_scroll_max_offset(layout->content_h, layout->viewport.h) > 0.0f};
    items[HUB_FOCUS_ROUND_PREV] = (UiFocusItem){layout->sched_prev, schedule && state->round_view > 0};
    items[HUB_FOCUS_ROUND_NEXT] =
        (UiFocusItem){layout->sched_next, schedule && state->round_view + 1 < season->num_regular_rounds};
    items[HUB_FOCUS_STATS_BATTERS] = (UiFocusItem){layout->stats_batters, stats};
    items[HUB_FOCUS_STATS_RUNNERS] = (UiFocusItem){layout->stats_runners, stats};
    items[HUB_FOCUS_MAIN] = (UiFocusItem){layout->at.way_on, 1};
    return HUB_FOCUS_COUNT;
}

static void hub_select_tab(SeasonHubState* state, int has_reg, int visible_index)
{
    state->tab = hub_visible_tab_to_enum(has_reg, visible_index);
    memset(&state->scroll, 0, sizeof(state->scroll));
    if (state->focus != HUB_FOCUS_TABS && state->focus != HUB_FOCUS_SAVE && state->focus != HUB_FOCUS_MAIN) {
        state->focus = HUB_FOCUS_TABS;
    }
}

void enter_season_hub(SeasonHubState* state, const Season* season)
{
    memset(state, 0, sizeof(*state));
    if (season->config.regular_format != SEASON_REGULAR_NONE) {
        state->tab = (season->phase == SEASON_PHASE_PLAYOFFS) ? SEASON_HUB_TAB_PLAYOFFS : SEASON_HUB_TAB_STANDINGS;
    } else {
        state->tab = SEASON_HUB_TAB_PLAYOFFS;
    }
    state->round_view =
        (season->current_round < season->num_regular_rounds) ? season->current_round : (season->num_regular_rounds - 1);
    if (state->round_view < 0) state->round_view = 0;
    state->copy_status = WRITE_COMPLETE;
    state->focus = HUB_FOCUS_MAIN;
}

SeasonHubItem season_hub_chosen(const SeasonHubState* state)
{
    return (state->focus == HUB_FOCUS_SAVE) ? SEASON_HUB_SAVE : SEASON_HUB_PLAY;
}

void season_hub_show_day(SeasonHubState* state, const Season* season)
{
    if (season->phase == SEASON_PHASE_REGULAR && season->current_round < season->num_regular_rounds) {
        state->round_view = season->current_round;
    } else if (season->phase == SEASON_PHASE_PLAYOFFS) {
        state->tab = SEASON_HUB_TAB_PLAYOFFS;
    }
}

static ScreenResult hub_activate(SeasonHubState* state, const Season* season, int item)
{
    if (item == HUB_FOCUS_ROUND_PREV) {
        if (state->round_view > 0) {
            state->round_view--;
            memset(&state->scroll, 0, sizeof(state->scroll));
            if (state->round_view == 0 && state->focus == HUB_FOCUS_ROUND_PREV) {
                state->focus =
                    (state->round_view + 1 < season->num_regular_rounds) ? HUB_FOCUS_ROUND_NEXT : HUB_FOCUS_TABS;
            }
        }
    } else if (item == HUB_FOCUS_ROUND_NEXT) {
        if (state->round_view + 1 < season->num_regular_rounds) {
            state->round_view++;
            memset(&state->scroll, 0, sizeof(state->scroll));
            if (state->round_view + 1 >= season->num_regular_rounds && state->focus == HUB_FOCUS_ROUND_NEXT) {
                state->focus = (state->round_view > 0) ? HUB_FOCUS_ROUND_PREV : HUB_FOCUS_TABS;
            }
        }
    } else if (item == HUB_FOCUS_STATS_BATTERS || item == HUB_FOCUS_STATS_RUNNERS) {
        state->stats_mode = (item == HUB_FOCUS_STATS_RUNNERS) ? 1 : 0;
        memset(&state->scroll, 0, sizeof(state->scroll));
    } else if (item == HUB_FOCUS_SAVE || item == HUB_FOCUS_MAIN) {
        return SCREEN_DONE;
    }
    return SCREEN_STAY;
}

// Which row of the Schedule's list is the player's own match, in the round shown (or today, in a playoffs-only
// season); -1 where they do not play.
static int hub_schedule_user_row(const SeasonHubState* state, const Season* season)
{
    if (season->config.regular_format == SEASON_REGULAR_NONE || season->num_regular_rounds <= 0) {
        SeasonScheduledSlot slots[SEASON_MAX_DAY_MATCHES];
        const int count = season_get_todays_matches(season, slots, SEASON_MAX_DAY_MATCHES);
        for (int i = 0; i < count; i++) {
            if (slots[i].club_a == season->user_club || slots[i].club_b == season->user_club) return i;
        }
        return -1;
    }
    int rnd = state->round_view;
    if (rnd < 0) rnd = 0;
    if (rnd >= season->num_regular_rounds) rnd = season->num_regular_rounds - 1;
    const int base = rnd * season->games_per_round;
    int row = 0;
    for (int g = 0; g < season->games_per_round; g++) {
        const SeasonMatch* m = &season->regular_matches[base + g];
        if (m->club_a < 0 || m->club_b < 0) continue;
        if (m->club_a == season->user_club || m->club_b == season->user_club) return row;
        row++;
    }
    return -1;
}

static ScreenResult update_season_hub_input(
    SeasonHubState* state, const Season* season, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui, Language lang
)
{
    if (state->copy_status == WRITE_PENDING) {
        state->copy_status = (state->copy_path[0] != '\0') ? platform_file_status(state->copy_path) : WRITE_FAILED;
    } else if (state->copy_flash > 0) {
        state->copy_flash--;
    }
    const int has_reg = season->config.regular_format != SEASON_REGULAR_NONE;
    const SeasonHubLayout layout = season_hub_layout(state, season, ui, lang);
    if (state->focus < 0 || state->focus >= HUB_FOCUS_COUNT) state->focus = HUB_FOCUS_MAIN;

    if (layout.content_h > 0.0f) {
        ui_scroll_pane_update(&state->scroll, layout.viewport, layout.content_h, UI_SCROLLBAR_WIDTH, pointer);
    }

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;

    const int clicked_tab = ui_tab_strip_update(&layout.tabs, pointer);
    if (clicked_tab >= 0) {
        hub_select_tab(state, has_reg, clicked_tab);
        state->focus = HUB_FOCUS_TABS;
        return SCREEN_STAY;
    }

    UiFocusItem items[HUB_FOCUS_COUNT];
    hub_focus_items(state, season, &layout, items);
    // Keep focus parked on Save while it is briefly busy (WRITE_PENDING) so Enter retries in place if it fails.
    if (!items[state->focus].enabled && state->focus != HUB_FOCUS_SAVE) state->focus = HUB_FOCUS_TABS;
    const int chosen = ui_focus_chosen(items, HUB_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return hub_activate(state, season, chosen);

    const UiDir dir = ui_nav_dir(&nav);
    int tab = hub_enum_to_visible_tab(has_reg, state->tab);
    if (nav.prev_tab || nav.next_tab) {
        ui_tabs_step(&tab, layout.tabs.count, nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        if (tab != hub_enum_to_visible_tab(has_reg, state->tab)) hub_select_tab(state, has_reg, tab);
    } else if (state->focus == HUB_FOCUS_TABS &&
               !(layout.at.dock_in_bar && dir == UI_DIR_RIGHT && tab + 1 >= layout.tabs.count) &&
               ui_tabs_step(&tab, layout.tabs.count, dir)) {
        if (tab != hub_enum_to_visible_tab(has_reg, state->tab)) hub_select_tab(state, has_reg, tab);
    } else if (state->focus == HUB_FOCUS_BODY &&
               ui_scroll_pane_step(&state->scroll, layout.viewport.h, layout.content_h, dir, HUB_SCROLL_STEP)) {
        // The body scrolled; focus leaves it only once it reaches its edge.
    } else {
        state->focus = ui_focus_neighbor(items, HUB_FOCUS_COUNT, state->focus, dir);
    }
    return SCREEN_STAY;
}

// The Schedule opens on a round with the player's own match in view.
ScreenResult update_season_hub(
    SeasonHubState* state, const Season* season, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui, Language lang
)
{
    if (!season) return SCREEN_BACK;
    const SeasonHubTab tab_before = state->tab;
    const int round_before = state->round_view;
    const ScreenResult result = update_season_hub_input(state, season, keyStates, pointer, ui, lang);
    const int opened = state->tab != tab_before || state->round_view != round_before;
    const int row = (state->tab == SEASON_HUB_TAB_SCHEDULE && opened) ? hub_schedule_user_row(state, season) : -1;
    if (row >= 0) {
        const SeasonHubLayout at = season_hub_layout(state, season, ui, lang);
        const UiScrollListSpec list = {
            .viewport = at.viewport,
            .item_count = hub_schedule_match_count(state, season),
            .row_height = at.row_h,
            .row_gap = at.row_gap,
            .scrollbar_w = UI_SCROLLBAR_WIDTH,
        };
        ui_scroll_list_ensure_visible(&state->scroll, &list, row);
    }
    return result;
}

static void draw_cell_centered(const char* text, float x, float w, float cy, UiTextSize size)
{
    ui_draw_words_fitted(text, x + 0.5f * w, cy, w, size, 0.0f, 0.0f, 0.0f, 1.0f);
}

static void draw_hub_standings(
    const SeasonHubState* state, const Season* season, const SeasonHubLayout* layout, const UiMetrics* m,
    const ScreenGeometry* screen, const PointerState* pointer, Language lang
)
{
    SeasonStandingRow rows[SEASON_MAX_CLUBS];
    season_compute_standings(season, rows);

    static const UiTableColSpec COLS[11] = {
        {40.0f, 0.0f, 0}, // #
        {196.0f, 1.0f, 0}, // Club
        {52.0f, 0.0f, 0}, // GP / O
        {48.0f, 0.0f, 2}, // W / V
        {48.0f, 0.0f, 2}, // L / H
        {50.0f, 0.0f, 3}, // 3p
        {50.0f, 0.0f, 3}, // 2p
        {50.0f, 0.0f, 3}, // 1p
        {50.0f, 0.0f, 3}, // 0p
        {86.0f, 0.0f, 1}, // R / J
        {60.0f, 0.0f, 0}, // PTS / P
    };

    const float sb = layout->has_scrollbar ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
    const float table_w = layout->viewport.w - sb - 8.0f;
    const UiTableColumns cols = ui_table_columns(layout->viewport.x + 4.0f, table_w, COLS, 11, 8.0f);
    const UiTextSize head_sz = ui_text(m, UI_TEXT_CAPTION);
    const UiTextSize cell_sz = ui_text(m, UI_TEXT_LABEL);
    const UiTextSize small_sz = ui_text(m, UI_TEXT_CAPTION);

    const char* hdrs[11] = {
        "#",
        i18n_get(lang, STR_COL_NAME),
        i18n_get(lang, STR_SEASON_COL_O),
        i18n_get(lang, STR_SEASON_COL_V),
        i18n_get(lang, STR_SEASON_COL_H),
        "3p",
        "2p",
        "1p",
        "0p",
        i18n_get(lang, STR_SEASON_COL_J),
        i18n_get(lang, STR_SEASON_COL_P),
    };
    const float hcy = layout->header.y + 0.5f * layout->header.h;
    for (int c = 0; c < 11; c++) {
        if (!cols.shown[c]) continue;
        if (c <= 1) {
            ui_draw_words_left(hdrs[c], cols.x[c], hcy, cols.w[c], head_sz, 0);
        } else {
            draw_cell_centered(hdrs[c], cols.x[c], cols.w[c], hcy, head_sz);
        }
    }
    render_draw_rect_2d(
        layout->header.x, layout->header.y + layout->header.h + 2.0f, layout->header.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.22f
    );

    const UiRect vp = layout->viewport;
    const float step = layout->row_h + layout->row_gap;
    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    for (int i = 0; i < season->num_clubs; i++) {
        const SeasonStandingRow* r = &rows[i];
        const float ry = vp.y + (float)i * step - state->scroll.scroll_y;
        if (ry + layout->row_h < vp.y || ry > vp.y + vp.h) continue;

        const int is_user = (r->club_index == season->user_club);
        const UiRect row_rect = {vp.x, ry, vp.w - sb, layout->row_h};
        if (is_user) {
            render_draw_rect_2d(row_rect.x, row_rect.y, row_rect.w, row_rect.h, 0.99f, 0.97f, 0.78f, 0.92f);
            ui_draw_border_2d(row_rect, 2.0f, 0.10f, 0.22f, 0.06f, 0.60f);
        } else if ((i & 1) == 0) {
            render_draw_rect_2d(row_rect.x, row_rect.y, row_rect.w, row_rect.h, 0.90f, 0.96f, 0.78f, 0.45f);
        }

        const float cy = ry + 0.5f * layout->row_h;
        char buf[32];
        snprintf(buf, sizeof(buf), "%d.", i + 1);
        ui_draw_words_left(buf, cols.x[0], cy, cols.w[0], cell_sz, 0);

        const float swatch_w = 22.0f;
        const float swatch_h = 26.0f;
        ui_draw_kit_swatch(
            (UiRect){cols.x[1], cy - 0.5f * swatch_h, swatch_w, swatch_h}, &season->clubs[r->club_index].kit
        );
        ui_draw_words_left(
            season->clubs[r->club_index].name, cols.x[1] + swatch_w + 10.0f, cy, cols.w[1] - swatch_w - 10.0f, cell_sz,
            0
        );

        const int vals[7] = {r->played, r->wins, r->losses, r->wins_3p, r->wins_2p, r->losses_1p, r->losses_0p};
        for (int c = 2; c <= 8; c++) {
            if (!cols.shown[c]) continue;
            snprintf(buf, sizeof(buf), "%d", vals[c - 2]);
            draw_cell_centered(buf, cols.x[c], cols.w[c], cy, c >= 5 ? small_sz : cell_sz);
        }
        if (cols.shown[9]) {
            snprintf(buf, sizeof(buf), "%d-%d", r->runs_for, r->runs_against);
            draw_cell_centered(buf, cols.x[9], cols.w[9], cy, small_sz);
        }
        if (cols.shown[10]) {
            snprintf(buf, sizeof(buf), "%d", r->points);
            draw_cell_centered(buf, cols.x[10], cols.w[10], cy, cell_sz);
        }

        if (i + 1 == season->config.playoff_teams && i + 1 < season->num_clubs) {
            render_draw_rect_2d(
                row_rect.x + 4.0f, ry + layout->row_h + 1.0f, row_rect.w - 8.0f, 3.0f, 0.14f, 0.44f, 0.16f, 0.80f
            );
        }
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout->content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);
}

static void format_match_scoreline(const SeasonMatch* m, char* out, size_t out_size)
{
    if (!m->played) {
        snprintf(out, out_size, "vs");
        return;
    }
    const SeasonMatchResult scores = season_match_result(m);
    int periods[2];
    season_result_periods_won(&scores, periods);
    if (scores.decided_in == SEASON_DECIDED_REGULATION) {
        snprintf(
            out, out_size, "%d-%d (%d-%d, %d-%d)", periods[0], periods[1], scores.p0_runs[0], scores.p0_runs[1],
            scores.p1_runs[0], scores.p1_runs[1]
        );
    } else if (scores.decided_in == SEASON_DECIDED_SUPER) {
        snprintf(
            out, out_size, "%d-%ds (%d-%d, %d-%d, %d-%d)", periods[0], periods[1], scores.p0_runs[0], scores.p0_runs[1],
            scores.p1_runs[0], scores.p1_runs[1], scores.super_runs[0], scores.super_runs[1]
        );
    } else {
        snprintf(
            out, out_size, "%d-%dk (%d-%d, %d-%d, %d-%d)", periods[0], periods[1], scores.p0_runs[0], scores.p0_runs[1],
            scores.p1_runs[0], scores.p1_runs[1], scores.contest_runs[0], scores.contest_runs[1]
        );
    }
}

static void draw_hub_schedule(
    const SeasonHubState* state, const Season* season, const SeasonHubLayout* layout, const UiMetrics* m,
    const ScreenGeometry* screen, const PointerState* pointer, Language lang
)
{
    const UiRect vp = layout->viewport;
    const float sb = layout->has_scrollbar ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
    const float card_w = (vp.w - sb > 1320.0f) ? 1320.0f : (vp.w - sb);
    const float card_x = vp.x + 0.5f * ((vp.w - sb) - card_w);
    const float step = layout->row_h + layout->row_gap;

    if (season->config.regular_format == SEASON_REGULAR_NONE || season->num_regular_rounds <= 0) {
        const char* stage =
            season_playoff_step_name(season->playoff_round_step, season->series[SEASON_SERIES_BRONZE].active, lang);
        ui_draw_words_fitted(
            stage, layout->header.x + 0.5f * layout->header.w, layout->header.y + 0.5f * layout->header.h,
            layout->header.w, ui_text(m, UI_TEXT_BODY), 0.0f, 0.0f, 0.0f, 1.0f
        );
        SeasonScheduledSlot slots[SEASON_MAX_DAY_MATCHES];
        const int count = season_get_todays_matches(season, slots, SEASON_MAX_DAY_MATCHES);
        if (count == 0) {
            // A playoffs-only season lists only today's games; once it is over, the Playoffs page has its results.
            const UiTextSize body = ui_text(m, UI_TEXT_BODY);
            const UiRect inner = ui_inset(vp, 20.0f);
            draw_text_block_2d(
                i18n_get(lang, STR_SEASON_ALL_PLAYED), inner.x, inner.y + 18.0f, inner.w, body, body.units * 1.4f
            );
            return;
        }
        render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
        for (int i = 0; i < count; i++) {
            const float ry = vp.y + (float)i * step - state->scroll.scroll_y;
            if (ry + layout->row_h < vp.y || ry > vp.y + vp.h) continue;
            const int is_user = (slots[i].club_a == season->user_club || slots[i].club_b == season->user_club);
            char mid[32];
            snprintf(mid, sizeof(mid), "%d - %d", slots[i].wins_a, slots[i].wins_b);
            ui_draw_club_pairing(
                (UiRect){card_x, ry, card_w, layout->row_h}, &season->clubs[slots[i].club_a],
                &season->clubs[slots[i].club_b], mid, m, is_user
            );
        }
        render_clear_scissor_2d();
        ui_draw_scrollbar(vp, layout->content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);
        return;
    }

    int rnd = state->round_view;
    if (rnd < 0) rnd = 0;
    if (rnd >= season->num_regular_rounds) rnd = season->num_regular_rounds - 1;

    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);
    ui_draw_button(
        layout->sched_prev, i18n_get(lang, STR_UI_PREV), label_sz, UI_BTN_SUBTLE, state->focus == HUB_FOCUS_ROUND_PREV,
        rnd > 0, pointer
    );
    ui_draw_button(
        layout->sched_next, i18n_get(lang, STR_UI_NEXT), label_sz, UI_BTN_SUBTLE, state->focus == HUB_FOCUS_ROUND_NEXT,
        rnd + 1 < season->num_regular_rounds, pointer
    );

    char title[64];
    snprintf(title, sizeof(title), i18n_get(lang, STR_SEASON_ROUND_FMT), rnd + 1, season->num_regular_rounds);
    const float mid_x = layout->header.x + 0.5f * layout->header.w;
    const float mid_w = layout->sched_next.x - (layout->sched_prev.x + layout->sched_prev.w) - 16.0f;
    const int legend_below = (layout->header.w < 760.0f);
    if (legend_below) {
        ui_draw_words_fitted(
            title, mid_x, layout->sched_prev.y + 0.5f * layout->sched_prev.h, mid_w, ui_text(m, UI_TEXT_BODY), 0.0f,
            0.0f, 0.0f, 1.0f
        );
        ui_draw_words_fitted(
            i18n_get(lang, STR_SEASON_SCORE_LEGEND), mid_x, layout->header.y + layout->header.h - 0.5f * cap_sz.units,
            layout->header.w, cap_sz, 0.08f, 0.12f, 0.05f, 0.85f
        );
    } else {
        ui_draw_words_fitted(
            title, mid_x, layout->header.y + layout->sched_prev.h * 0.34f, mid_w, ui_text(m, UI_TEXT_BODY), 0.0f, 0.0f,
            0.0f, 1.0f
        );
        ui_draw_words_fitted(
            i18n_get(lang, STR_SEASON_SCORE_LEGEND), mid_x, layout->header.y + layout->sched_prev.h * 0.82f, mid_w,
            cap_sz, 0.08f, 0.12f, 0.05f, 0.85f
        );
    }
    render_draw_rect_2d(
        layout->header.x, layout->header.y + layout->header.h + 4.0f, layout->header.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f
    );

    const int base = rnd * season->games_per_round;
    int drawn = 0;
    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    for (int g = 0; g < season->games_per_round; g++) {
        const SeasonMatch* match = &season->regular_matches[base + g];
        if (match->club_a < 0 || match->club_b < 0) continue;
        const float ry = vp.y + (float)drawn * step - state->scroll.scroll_y;
        drawn++;
        if (ry + layout->row_h < vp.y || ry > vp.y + vp.h) continue;

        const int is_user = (match->club_a == season->user_club || match->club_b == season->user_club);
        char score[64];
        format_match_scoreline(match, score, sizeof(score));
        ui_draw_club_pairing(
            (UiRect){card_x, ry, card_w, layout->row_h}, &season->clubs[match->club_a], &season->clubs[match->club_b],
            score, m, is_user
        );
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout->content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);
}

static void
draw_series_card(UiRect r, const Season* season, const char* header, const PlayoffSeries* s, const UiMetrics* m)
{
    const int user_in = (s->club_a == season->user_club || s->club_b == season->user_club);
    render_draw_rect_2d(
        r.x, r.y, r.w, r.h, user_in ? 0.99f : 0.94f, user_in ? 0.97f : 0.98f, user_in ? 0.80f : 0.86f, 0.94f
    );
    ui_draw_border_2d(r, user_in ? 2.5f : 1.5f, 0.08f, 0.12f, 0.05f, user_in ? 0.80f : 0.45f);

    const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    const int has_header = (header && header[0] != '\0');
    const float head_h = has_header ? (cap_sz.units + 8.0f) : 0.0f;
    if (has_header) {
        ui_draw_words_left(header, r.x + 12.0f, r.y + 4.0f + 0.5f * cap_sz.units, r.w - 24.0f, cap_sz, 0);
    }

    const int clubs[2] = {s->club_a, s->club_b};
    const int seeds[2] = {s->seed_a, s->seed_b};
    const int wins[2] = {s->wins_a, s->wins_b};
    const float row_y0 = r.y + (has_header ? (head_h + 4.0f) : 6.0f);
    const float row_h = (r.h - (has_header ? (head_h + 10.0f) : 12.0f)) * 0.5f;

    for (int side = 0; side < 2; side++) {
        const float y = row_y0 + (float)side * row_h;
        const float cy = y + 0.5f * row_h;
        const int c = clubs[side];
        if (side == 1) {
            render_draw_rect_2d(r.x + 10.0f, y - 1.0f, r.w - 20.0f, 1.5f, 0.08f, 0.12f, 0.05f, 0.16f);
        }
        if (s->winner_club >= 0 && s->winner_club == c) {
            render_draw_rect_2d(r.x + 4.0f, y + 1.0f, r.w - 8.0f, row_h - 3.0f, 0.78f, 0.93f, 0.56f, 0.55f);
        }

        if (c >= 0 && c < season->num_clubs) {
            float x = r.x + 12.0f;
            if (seeds[side] > 0) {
                char sb[16];
                snprintf(sb, sizeof(sb), "#%d", seeds[side]);
                ui_draw_words_left(sb, x, cy, 36.0f, cap_sz, 0);
                x += 38.0f;
            }
            const float sw = 20.0f;
            const float sh = row_h - 10.0f < 24.0f ? (row_h - 10.0f) : 24.0f;
            ui_draw_kit_swatch((UiRect){x, cy - 0.5f * sh, sw, sh}, &season->clubs[c].kit);
            x += sw + 8.0f;

            const float score_w = 34.0f;
            const float name_w = (r.x + r.w - 10.0f - score_w) - x;
            ui_draw_words_left(season->clubs[c].name, x, cy, name_w, label_sz, 0);

            char wb[8];
            snprintf(wb, sizeof(wb), "%d", wins[side]);
            draw_cell_centered(wb, r.x + r.w - 10.0f - score_w, score_w, cy, label_sz);
        } else {
            ui_draw_words_left("-", r.x + 16.0f, cy, 24.0f, label_sz, 0);
        }
    }
}

static void draw_hub_playoffs(
    const SeasonHubState* state, const Season* season, const SeasonHubLayout* layout, const UiMetrics* m,
    const ScreenGeometry* screen, const PointerState* pointer, Language lang
)
{
    const int n = season->config.playoff_teams;
    const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    if (layout->header.h > 0.0f) {
        const StringId note =
            (season->phase == SEASON_PHASE_REGULAR) ? STR_SEASON_PLAYOFFS_PENDING : STR_SEASON_RESEED_NOTE;
        ui_draw_words_fitted(
            i18n_get(lang, note), layout->header.x + 0.5f * layout->header.w,
            layout->header.y + 0.5f * layout->header.h, layout->header.w, cap_sz, 0.08f, 0.12f, 0.05f, 0.90f
        );
    }

    const UiRect vp = layout->viewport;
    if (layout->bracket_wide) {
        if (n == 8) {
            float col_gap = vp.w * 0.055f;
            if (col_gap < 32.0f) col_gap = 32.0f;
            if (col_gap > 96.0f) col_gap = 96.0f;
            float col_w = (vp.w - 2.0f * col_gap) / 3.0f;
            if (col_w > 480.0f) col_w = 480.0f;
            const float total_w = 3.0f * col_w + 2.0f * col_gap;
            const float x0 = vp.x + 0.5f * (vp.w - total_w);
            const float x1 = x0 + col_w + col_gap;
            const float x2 = x1 + col_w + col_gap;

            const UiCut hcut = ui_cut_top(vp, HUB_BRACKET_HEAD_H, 8.0f);
            const float hcy = hcut.strip.y + 0.5f * hcut.strip.h;
            draw_cell_centered(i18n_get(lang, STR_SEASON_PHASE_QF), x0, col_w, hcy, label_sz);
            draw_cell_centered(i18n_get(lang, STR_SEASON_PHASE_SF), x1, col_w, hcy, label_sz);
            draw_cell_centered(i18n_get(lang, STR_SEASON_PHASE_FINAL), x2, col_w, hcy, label_sz);

            const float gap_y = 14.0f;
            float card_h = (hcut.rest.h - 3.0f * gap_y) * 0.25f;
            if (card_h > 116.0f) card_h = 116.0f;
            const float block_h = 4.0f * card_h + 3.0f * gap_y;
            const float y0 = hcut.rest.y + 0.5f * (hcut.rest.h - block_h);

            UiRect qf[4];
            for (int i = 0; i < 4; i++) {
                qf[i] = (UiRect){x0, y0 + (float)i * (card_h + gap_y), col_w, card_h};
                draw_series_card(qf[i], season, NULL, &season->series[SEASON_SERIES_QF0 + i], m);
            }
            const UiRect sf0 = {x1, 0.5f * (qf[0].y + qf[1].y), col_w, card_h};
            const UiRect sf1 = {x1, 0.5f * (qf[2].y + qf[3].y), col_w, card_h};
            draw_series_card(sf0, season, NULL, &season->series[SEASON_SERIES_SF0], m);
            draw_series_card(sf1, season, NULL, &season->series[SEASON_SERIES_SF1], m);

            const float fin_h = card_h + 18.0f > 128.0f ? 128.0f : (card_h + 18.0f);
            const UiRect fin = {x2, sf0.y + 0.5f * (sf1.y - sf0.y) - 0.35f * fin_h, col_w, fin_h};
            const float brz_y = (fin.y + fin.h + 24.0f > qf[3].y + qf[3].h - fin_h) ? (qf[3].y + qf[3].h - fin_h)
                                                                                    : (fin.y + fin.h + 24.0f);
            const UiRect brz = {x2, brz_y, col_w, fin_h};
            draw_series_card(
                fin, season, i18n_get(lang, STR_SEASON_PHASE_FINAL), &season->series[SEASON_SERIES_FINAL], m
            );
            draw_series_card(
                brz, season, i18n_get(lang, STR_SEASON_PHASE_BRONZE), &season->series[SEASON_SERIES_BRONZE], m
            );

            ui_draw_line_2d(
                x1 + col_w, sf0.y + 0.5f * sf0.h, x2, fin.y + 0.35f * fin.h, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
            );
            ui_draw_line_2d(
                x1 + col_w, sf1.y + 0.5f * sf1.h, x2, fin.y + 0.65f * fin.h, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
            );
        } else if (n == 4) {
            float col_gap = vp.w * 0.10f;
            if (col_gap < 40.0f) col_gap = 40.0f;
            if (col_gap > 160.0f) col_gap = 160.0f;
            float col_w = 0.5f * (vp.w - col_gap);
            if (col_w > 540.0f) col_w = 540.0f;
            const float x0 = vp.x + 0.5f * (vp.w - (2.0f * col_w + col_gap));
            const float x1 = x0 + col_w + col_gap;

            const UiCut hcut = ui_cut_top(vp, HUB_BRACKET_HEAD_H, 12.0f);
            const float hcy = hcut.strip.y + 0.5f * hcut.strip.h;
            draw_cell_centered(i18n_get(lang, STR_SEASON_PHASE_SF), x0, col_w, hcy, label_sz);
            draw_cell_centered(i18n_get(lang, STR_SEASON_PHASE_FINALS_DAY), x1, col_w, hcy, label_sz);

            const float gap_y = 28.0f;
            float card_h = (hcut.rest.h - gap_y) * 0.5f;
            if (card_h > 144.0f) card_h = 144.0f;
            const float y0 = hcut.rest.y + 0.5f * (hcut.rest.h - (2.0f * card_h + gap_y));
            const UiRect sf0 = {x0, y0, col_w, card_h};
            const UiRect sf1 = {x0, y0 + card_h + gap_y, col_w, card_h};
            const UiRect fin = {x1, y0, col_w, card_h};
            const UiRect brz = {x1, y0 + card_h + gap_y, col_w, card_h};
            draw_series_card(sf0, season, NULL, &season->series[SEASON_SERIES_SF0], m);
            draw_series_card(sf1, season, NULL, &season->series[SEASON_SERIES_SF1], m);
            draw_series_card(
                fin, season, i18n_get(lang, STR_SEASON_PHASE_FINAL), &season->series[SEASON_SERIES_FINAL], m
            );
            draw_series_card(
                brz, season, i18n_get(lang, STR_SEASON_PHASE_BRONZE), &season->series[SEASON_SERIES_BRONZE], m
            );

            ui_draw_line_2d(
                x0 + col_w, sf0.y + 0.5f * sf0.h, x1, fin.y + 0.40f * fin.h, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
            );
            ui_draw_line_2d(
                x0 + col_w, sf1.y + 0.5f * sf1.h, x1, fin.y + 0.60f * fin.h, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
            );
        } else {
            const float cw = vp.w > 640.0f ? 640.0f : vp.w;
            const float ch = vp.h > 176.0f ? 176.0f : vp.h;
            const UiRect fin = {vp.x + 0.5f * (vp.w - cw), vp.y + 0.5f * (vp.h - ch), cw, ch};
            draw_series_card(
                fin, season, i18n_get(lang, STR_SEASON_PHASE_FINAL), &season->series[SEASON_SERIES_FINAL], m
            );
        }
        return;
    }

    // Narrow or short: rounds stacked vertically in a scrollable column, without connecting lines.
    const float sb = layout->has_scrollbar ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
    const float cw = (vp.w - sb > 680.0f) ? 680.0f : (vp.w - sb);
    const float cx = vp.x + 0.5f * ((vp.w - sb) - cw);
    float y = vp.y - state->scroll.scroll_y;

    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    if (n == 8) {
        ui_draw_words_left(i18n_get(lang, STR_SEASON_PHASE_QF), cx, y + 0.5f * HUB_BRACKET_HEAD_H, cw, label_sz, 0);
        y += HUB_BRACKET_HEAD_H;
        for (int i = 0; i < 4; i++) {
            const UiRect r = {cx, y, cw, HUB_BRACKET_CARD_H};
            if (r.y + r.h >= vp.y && r.y <= vp.y + vp.h) {
                draw_series_card(r, season, NULL, &season->series[SEASON_SERIES_QF0 + i], m);
            }
            y += HUB_BRACKET_CARD_H + HUB_BRACKET_GAP;
        }
        y += 6.0f;
    }
    if (n >= 4) {
        ui_draw_words_left(i18n_get(lang, STR_SEASON_PHASE_SF), cx, y + 0.5f * HUB_BRACKET_HEAD_H, cw, label_sz, 0);
        y += HUB_BRACKET_HEAD_H;
        for (int i = 0; i < 2; i++) {
            const UiRect r = {cx, y, cw, HUB_BRACKET_CARD_H};
            if (r.y + r.h >= vp.y && r.y <= vp.y + vp.h) {
                draw_series_card(r, season, NULL, &season->series[SEASON_SERIES_SF0 + i], m);
            }
            y += HUB_BRACKET_CARD_H + HUB_BRACKET_GAP;
        }
        y += 6.0f;
        ui_draw_words_left(
            i18n_get(lang, STR_SEASON_PHASE_FINALS_DAY), cx, y + 0.5f * HUB_BRACKET_HEAD_H, cw, label_sz, 0
        );
        y += HUB_BRACKET_HEAD_H;
        const UiRect fin = {cx, y, cw, HUB_BRACKET_FINAL_H};
        if (fin.y + fin.h >= vp.y && fin.y <= vp.y + vp.h) {
            draw_series_card(
                fin, season, i18n_get(lang, STR_SEASON_PHASE_FINAL), &season->series[SEASON_SERIES_FINAL], m
            );
        }
        y += HUB_BRACKET_FINAL_H + HUB_BRACKET_GAP;
        const UiRect brz = {cx, y, cw, HUB_BRACKET_FINAL_H};
        if (brz.y + brz.h >= vp.y && brz.y <= vp.y + vp.h) {
            draw_series_card(
                brz, season, i18n_get(lang, STR_SEASON_PHASE_BRONZE), &season->series[SEASON_SERIES_BRONZE], m
            );
        }
    } else {
        const UiRect fin = {cx, y + 12.0f, cw, HUB_BRACKET_FINAL_H};
        draw_series_card(fin, season, i18n_get(lang, STR_SEASON_PHASE_FINAL), &season->series[SEASON_SERIES_FINAL], m);
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout->content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);
}

static void draw_hub_stats(
    const SeasonHubState* state, const Season* season, const SeasonHubLayout* layout, const UiMetrics* m,
    const ScreenGeometry* screen, const PointerState* pointer, Language lang
)
{
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    const UiTextSize head_sz = ui_text(m, UI_TEXT_CAPTION);
    ui_draw_button(
        layout->stats_batters, i18n_get(lang, STR_SEASON_STATS_BATTERS), label_sz,
        (state->stats_mode == 0) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->focus == HUB_FOCUS_STATS_BATTERS, 1, pointer
    );
    ui_draw_button(
        layout->stats_runners, i18n_get(lang, STR_SEASON_STATS_RUNNERS), label_sz,
        (state->stats_mode == 1) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->focus == HUB_FOCUS_STATS_RUNNERS, 1, pointer
    );

    SeasonLeaderboardEntry entries[HUB_STATS_ROWS];
    const int count = (state->stats_mode == 0) ? season_get_top_batters(season, entries, HUB_STATS_ROWS)
                                               : season_get_top_runners(season, entries, HUB_STATS_ROWS);
    const UiRect vp = layout->viewport;
    if (count == 0) {
        const UiTextSize body = ui_text(m, UI_TEXT_BODY);
        const UiRect inner = ui_inset(vp, 20.0f);
        draw_text_block_2d(
            i18n_get(lang, STR_SEASON_NO_STATS_YET), inner.x, inner.y + 18.0f, inner.w, body, body.units * 1.4f
        );
        return;
    }

    static const UiTableColSpec BAT_COLS[6] = {
        {40.0f, 0.0f, 0}, // #
        {170.0f, 1.0f, 0}, // Player
        {150.0f, 0.65f, 2}, // Club
        {50.0f, 0.0f, 1}, // GP / O
        {102.0f, 0.0f, 0}, // HR + RBI / K + L
        {64.0f, 0.0f, 0}, // TOT / YHT
    };
    static const UiTableColSpec RUN_COLS[5] = {
        {40.0f, 0.0f, 0}, // #
        {170.0f, 1.0f, 0}, // Player
        {150.0f, 0.65f, 2}, // Club
        {50.0f, 0.0f, 1}, // GP / O
        {108.0f, 0.0f, 0}, // RUNS / TUODUT
    };

    const int is_bat = (state->stats_mode == 0);
    const int ncols = is_bat ? 6 : 5;
    const float sb = layout->has_scrollbar ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
    const UiTableColumns cols =
        ui_table_columns(vp.x + 4.0f, vp.w - sb - 8.0f, is_bat ? BAT_COLS : RUN_COLS, ncols, 8.0f);

    const char* hdrs[6] = {
        "#",
        i18n_get(lang, STR_COL_NAME),
        i18n_get(lang, STR_SEASON_COL_CLUB),
        i18n_get(lang, STR_SEASON_COL_O),
        i18n_get(lang, is_bat ? STR_SEASON_COL_KL : STR_SEASON_COL_TUODUT),
        i18n_get(lang, STR_SEASON_COL_YHT),
    };
    const float hcy = layout->header.y + 0.5f * layout->header.h;
    for (int c = 0; c < ncols; c++) {
        if (!cols.shown[c]) continue;
        if (c <= 2) {
            ui_draw_words_left(hdrs[c], cols.x[c], hcy, cols.w[c], head_sz, 0);
        } else {
            draw_cell_centered(hdrs[c], cols.x[c], cols.w[c], hcy, head_sz);
        }
    }
    render_draw_rect_2d(
        layout->header.x, layout->header.y + layout->header.h + 2.0f, layout->header.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f
    );

    const float step = layout->row_h + layout->row_gap;
    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    for (int i = 0; i < count; i++) {
        const SeasonLeaderboardEntry* e = &entries[i];
        const float ry = vp.y + (float)i * step - state->scroll.scroll_y;
        if (ry + layout->row_h < vp.y || ry > vp.y + vp.h) continue;

        const int is_user = (e->club_index == season->user_club);
        if (is_user) {
            render_draw_rect_2d(vp.x, ry, vp.w - sb, layout->row_h, 0.99f, 0.97f, 0.78f, 0.90f);
        } else if ((i & 1) == 0) {
            render_draw_rect_2d(vp.x, ry, vp.w - sb, layout->row_h, 0.90f, 0.96f, 0.78f, 0.45f);
        }

        const float cy = ry + 0.5f * layout->row_h;
        char buf[32];
        snprintf(buf, sizeof(buf), "%d.", i + 1);
        ui_draw_words_left(buf, cols.x[0], cy, cols.w[0], label_sz, 0);

        const TeamData* club = &season->clubs[e->club_index];
        const char* pname = (e->player_index < club->num_players) ? club->players[e->player_index].name : "?";
        const float sw = 20.0f;
        const float sh = 24.0f;
        if (!cols.shown[2]) {
            // Club column stepped aside on a narrow screen: keep the club's kit swatch beside the player's name.
            ui_draw_kit_swatch((UiRect){cols.x[1], cy - 0.5f * sh, sw, sh}, &club->kit);
            ui_draw_words_left(pname, cols.x[1] + sw + 8.0f, cy, cols.w[1] - sw - 8.0f, label_sz, 0);
        } else {
            ui_draw_words_left(pname, cols.x[1], cy, cols.w[1], label_sz, 0);
            ui_draw_kit_swatch((UiRect){cols.x[2], cy - 0.5f * sh, sw, sh}, &club->kit);
            ui_draw_words_left(club->name, cols.x[2] + sw + 8.0f, cy, cols.w[2] - sw - 8.0f, label_sz, 0);
        }

        if (cols.shown[3]) {
            snprintf(buf, sizeof(buf), "%d", e->matches);
            draw_cell_centered(buf, cols.x[3], cols.w[3], cy, label_sz);
        }
        if (is_bat) {
            snprintf(buf, sizeof(buf), "%d+%d", e->kunnarit, e->lyodyt);
            draw_cell_centered(buf, cols.x[4], cols.w[4], cy, label_sz);
            snprintf(buf, sizeof(buf), "%d", e->kunnarit + e->lyodyt);
            draw_cell_centered(buf, cols.x[5], cols.w[5], cy, label_sz);
        } else {
            snprintf(buf, sizeof(buf), "%d", e->tuodut);
            draw_cell_centered(buf, cols.x[4], cols.w[4], cy, label_sz);
        }
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout->content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);
}

static void draw_hub_settings(
    const SeasonHubState* state, const Season* season, const SeasonHubLayout* layout, const UiMetrics* m,
    const ScreenGeometry* screen, const PointerState* pointer, Language lang
)
{
    char bufs[4][16];
    HubSettingEntry entries[7];
    UiChoiceRow rows[7];
    int count = 0;
    hub_collect_settings(season, lang, bufs, entries);
    hub_settings_layout_rows(season, layout->viewport, m, lang, rows, &count);

    const UiRect vp = layout->viewport;
    const UiTextSize val_sz = ui_text(m, UI_TEXT_BODY);
    const float sy = layout->has_scrollbar ? state->scroll.scroll_y : 0.0f;

    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    for (int i = 0; i < count; i++) {
        UiRect lr = rows[i].label;
        UiRect vr = rows[i].choice[0];
        UiRect br = rows[i].bounds;
        lr.y -= sy;
        vr.y -= sy;
        br.y -= sy;
        if (br.y + br.h < vp.y || br.y > vp.y + vp.h) continue;

        ui_draw_choice_label(lr, entries[i].label, NULL, m);
        ui_draw_words_left(entries[i].value, vr.x, vr.y + 0.5f * vr.h, vr.w, val_sz, 0);
        render_draw_rect_2d(br.x, br.y + br.h + 4.0f, br.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.18f);
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout->content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);
}

static void draw_hub_banner(
    const Season* season, const SeasonHubLayout* layout, const UiMetrics* m, Language lang, const char* status_msg
)
{
    ui_draw_panel(layout->banner);
    const UiRect inner = ui_inset(layout->banner, 12.0f);
    const UiTextSize body_sz = ui_text(m, UI_TEXT_BODY);
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);

    if (season_is_finished(season)) {
        char champ_buf[96];
        const char* cname = (season->gold_club >= 0 && season->gold_club < season->num_clubs)
                                ? season->clubs[season->gold_club].name
                                : "";
        snprintf(champ_buf, sizeof(champ_buf), i18n_get(lang, STR_SEASON_FINISHED_BANNER_FMT), cname);
        const float cy = inner.y + 0.5f * inner.h;
        float tx = inner.x;
        if (season->gold_club >= 0 && season->gold_club < season->num_clubs) {
            const float sh = inner.h < 36.0f ? inner.h : 36.0f;
            ui_draw_kit_swatch((UiRect){inner.x, cy - 0.5f * sh, 24.0f, sh}, &season->clubs[season->gold_club].kit);
            tx += 34.0f;
        }
        ui_draw_words_left(champ_buf, tx, cy, inner.x + inner.w - tx, body_sz, 0);
        return;
    }

    SeasonScheduledSlot user_slot;
    if (!season_find_user_match_today(season, &user_slot)) {
        const char* msg = (season->phase == SEASON_PHASE_REGULAR) ? i18n_get(lang, STR_SEASON_BYE_DAY)
                                                                  : i18n_get(lang, STR_SEASON_ELIMINATED_DAY);
        ui_draw_words_left(msg, inner.x, inner.y + 0.5f * inner.h, inner.w, label_sz, 0);
        return;
    }

    char meta[96];
    if (!user_slot.is_playoff) {
        snprintf(
            meta, sizeof(meta), i18n_get(lang, STR_SEASON_ROUND_FMT), season->current_round + 1,
            season->num_regular_rounds
        );
    } else {
        const char* stage_lbl = (user_slot.index == SEASON_SERIES_BRONZE) ? i18n_get(lang, STR_SEASON_PHASE_BRONZE)
                                : (user_slot.index == SEASON_SERIES_FINAL)
                                    ? i18n_get(lang, STR_SEASON_PHASE_FINAL)
                                    : season_playoff_step_name(
                                          season->playoff_round_step, season->series[SEASON_SERIES_BRONZE].active, lang
                                      );
        snprintf(meta, sizeof(meta), "%s · %d - %d", stage_lbl, user_slot.wins_a, user_slot.wins_b);
    }

    const TeamData* club_a = &season->clubs[user_slot.club_a];
    const TeamData* club_b = &season->clubs[user_slot.club_b];
    const float sw = 22.0f;
    const float sh = 26.0f;
    const float vs_w = 34.0f;

    if (layout->banner_wide) {
        const UiCut left = ui_cut_left(inner, inner.w * 0.34f, 16.0f);
        const float cy = inner.y + 0.5f * inner.h;
        ui_draw_words_left(meta, left.strip.x, cy, left.strip.w, label_sz, 0);

        const UiRect pair = left.rest;
        const float side_w = 0.5f * (pair.w - vs_w) - 6.0f;
        const float text_w = side_w - sw - 8.0f;
        ui_draw_kit_swatch((UiRect){pair.x, cy - 0.5f * sh, sw, sh}, &club_a->kit);
        ui_draw_words_left(club_a->name, pair.x + sw + 8.0f, cy, text_w, label_sz, 0);
        draw_cell_centered("vs", pair.x + side_w + 6.0f, vs_w, cy, cap_sz);
        const float sb_x = pair.x + pair.w - sw;
        ui_draw_kit_swatch((UiRect){sb_x, cy - 0.5f * sh, sw, sh}, &club_b->kit);
        ui_draw_words_right(club_b->name, sb_x - 8.0f, cy, text_w, label_sz, 0);
    } else {
        const float top_cy = inner.y + 0.5f * cap_sz.units + 1.0f;
        const float bot_cy = inner.y + inner.h - 0.5f * label_sz.units - 1.0f;
        if (status_msg && layout->save_status.w <= 0.0f) {
            const UiCut split = ui_cut_right(inner, inner.w * 0.40f, 10.0f);
            ui_draw_words_left(meta, split.rest.x, top_cy, split.rest.w, cap_sz, 0);
            ui_draw_words_right(status_msg, split.strip.x + split.strip.w, top_cy, split.strip.w, cap_sz, 0);
        } else {
            ui_draw_words_left(meta, inner.x, top_cy, inner.w, cap_sz, 0);
        }
        const float side_w = 0.5f * (inner.w - vs_w) - 4.0f;
        const float text_w = side_w - sw - 8.0f;
        ui_draw_kit_swatch((UiRect){inner.x, bot_cy - 0.5f * sh, sw, sh}, &club_a->kit);
        ui_draw_words_left(club_a->name, inner.x + sw + 8.0f, bot_cy, text_w, label_sz, 0);
        draw_cell_centered("vs", inner.x + side_w + 4.0f, vs_w, bot_cy, cap_sz);
        const float sb_x = inner.x + inner.w - sw;
        ui_draw_kit_swatch((UiRect){sb_x, bot_cy - 0.5f * sh, sw, sh}, &club_b->kit);
        ui_draw_words_right(club_b->name, sb_x - 8.0f, bot_cy, text_w, label_sz, 0);
    }
}

void draw_season_hub(
    const SeasonHubState* state, const Season* season, const PointerState* pointer, const UiFrame* ui,
    const ScreenGeometry* screen, Language lang
)
{
    const UiMetrics* m = &ui->metrics;
    const int has_reg = season->config.regular_format != SEASON_REGULAR_NONE;
    const SeasonHubLayout layout = season_hub_layout(state, season, ui, lang);

    const char* tlabels[SEASON_HUB_TAB_COUNT];
    hub_tab_labels(has_reg, lang, tlabels);
    ui_draw_tab_strip(
        &layout.tabs, tlabels, hub_enum_to_visible_tab(has_reg, state->tab), ui_text(m, UI_TEXT_LABEL),
        state->focus == HUB_FOCUS_TABS, pointer
    );

    const int autosave_failed = (season_save_status(season) == WRITE_FAILED);
    const int save_failed = state->copy_status == WRITE_FAILED || autosave_failed;
    const char* status_msg = NULL;
    if (state->copy_flash > 0 || save_failed) {
        const StringId msg_id = save_failed                           ? STR_SAVE_FAILED
                                : state->copy_status == WRITE_PENDING ? STR_SAVING
                                                                      : STR_CONTROLS_SAVED;
        status_msg = i18n_get(lang, msg_id);
    }

    draw_hub_banner(season, &layout, m, lang, status_msg);

    ui_draw_panel(layout.panel);
    switch (state->tab) {
    case SEASON_HUB_TAB_STANDINGS:
        draw_hub_standings(state, season, &layout, m, screen, pointer, lang);
        break;
    case SEASON_HUB_TAB_SCHEDULE:
        draw_hub_schedule(state, season, &layout, m, screen, pointer, lang);
        break;
    case SEASON_HUB_TAB_PLAYOFFS:
        draw_hub_playoffs(state, season, &layout, m, screen, pointer, lang);
        break;
    case SEASON_HUB_TAB_SETTINGS:
        draw_hub_settings(state, season, &layout, m, screen, pointer, lang);
        break;
    case SEASON_HUB_TAB_STATS:
    default:
        draw_hub_stats(state, season, &layout, m, screen, pointer, lang);
        break;
    }
    if (state->focus == HUB_FOCUS_BODY && layout.has_scrollbar) {
        ui_draw_focus_ring(layout.viewport);
    }

    ui_draw_button(
        layout.save, i18n_get(lang, autosave_failed ? STR_CLUBS_RETRY_SAVE : STR_SEASON_KEEP_COPY),
        ui_text(m, UI_TEXT_LABEL), UI_BTN_SUBTLE, state->focus == HUB_FOCUS_SAVE, state->copy_status != WRITE_PENDING,
        pointer
    );
    if (status_msg && layout.save_status.w > 0.0f) {
        ui_draw_words_left(
            status_msg, layout.save_status.x, layout.save_status.y + 0.5f * layout.save_status.h, layout.save_status.w,
            ui_text(m, UI_TEXT_CAPTION), 0
        );
    }

    StringId cta_id;
    SeasonScheduledSlot user_slot;
    if (season_is_finished(season)) {
        cta_id = STR_SEASON_CEREMONY_BTN;
    } else if (season_find_user_match_today(season, &user_slot)) {
        cta_id = STR_SEASON_PLAY_MATCH;
    } else {
        cta_id = STR_SEASON_SIM_ROUND;
    }
    ui_draw_button(
        layout.at.way_on, i18n_get(lang, cta_id), ui_text(m, UI_TEXT_BODY), UI_BTN_PRIMARY,
        state->focus == HUB_FOCUS_MAIN, 1, pointer
    );
}
