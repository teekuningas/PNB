#include "season_hub_menu.h"

#include <stdio.h>
#include <string.h>
#include "font.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "i18n.h"
#include "render.h"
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

#define HUB_SCROLL_STEP 138.0f // three table rows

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

static UiTabStripSpec hub_tab_spec(int has_regular)
{
    return (UiTabStripSpec){
        .bounds = {336.0f, 36.0f, 1440.0f, 62.0f},
        .count = has_regular ? sizeof(full_tabs) / sizeof(*full_tabs) : sizeof(playoffs_tabs) / sizeof(*playoffs_tabs),
        .gap = 12.0f,
    };
}

static UiRect hub_card_rect(void)
{
    return (UiRect){84.0f, 126.0f, 1752.0f, 710.0f};
}

static UiRect hub_dock_rect(void)
{
    return (UiRect){84.0f, 854.0f, 1752.0f, 126.0f};
}

static UiRect hub_save_btn_rect(void)
{
    UiRect d = hub_dock_rect();
    return (UiRect){d.x + d.w - 724.0f, d.y + 28.0f, 268.0f, 70.0f};
}

static UiRect hub_cta_btn_rect(void)
{
    UiRect d = hub_dock_rect();
    return (UiRect){d.x + d.w - 436.0f, d.y + 28.0f, 408.0f, 70.0f};
}

static UiRect hub_sched_prev_rect(void)
{
    UiRect c = hub_card_rect();
    return (UiRect){c.x + 28.0f, c.y + 22.0f, 220.0f, 52.0f};
}

static UiRect hub_sched_next_rect(void)
{
    UiRect c = hub_card_rect();
    return (UiRect){c.x + c.w - 248.0f, c.y + 22.0f, 220.0f, 52.0f};
}

static UiRect hub_stats_toggle_rect(int idx)
{
    UiRect c = hub_card_rect();
    return (UiRect){c.x + 28.0f + (float)idx * 364.0f, c.y + 22.0f, 348.0f, 52.0f};
}

static SeasonHubTab hub_visible_tab_to_enum(int has_regular, int vis_idx)
{
    return (has_regular ? full_tabs : playoffs_tabs)[vis_idx];
}

static int hub_enum_to_visible_tab(int has_regular, SeasonHubTab tab)
{
    for (int i = 0; i < hub_tab_spec(has_regular).count; i++) {
        if (hub_visible_tab_to_enum(has_regular, i) == tab) return i;
    }
    return 0;
}

const char* season_playoff_step_name(int step, int has_bronze, Language lang)
{
    if (step == 0) return i18n_get(lang, STR_SEASON_PHASE_QF);
    if (step == 1) return i18n_get(lang, STR_SEASON_PHASE_SF);
    return i18n_get(lang, has_bronze ? STR_SEASON_PHASE_FINALS_DAY : STR_SEASON_PHASE_FINAL);
}

static UiRect hub_body_viewport(void)
{
    UiRect card = hub_card_rect();
    return (UiRect){card.x + 20.0f, card.y + 84.0f, card.w - 40.0f, card.h - 104.0f};
}

// Height of the scrolling body on the tabs that scroll (standings, stats); 0 on the others.
static float hub_body_content_height(const SeasonHubState* state, const Season* season)
{
    if (state->tab == SEASON_HUB_TAB_STANDINGS) return (float)season->num_clubs * 46.0f + 16.0f;
    if (state->tab == SEASON_HUB_TAB_STATS) return 20.0f * 46.0f + 16.0f;
    return 0.0f;
}

static int hub_focus_items(const SeasonHubState* state, const Season* season, UiFocusItem items[HUB_FOCUS_COUNT])
{
    const int has_reg = season->config.regular_format != SEASON_REGULAR_NONE;
    const UiTabStripSpec tabs = hub_tab_spec(has_reg);
    const UiRect body = hub_body_viewport();
    items[HUB_FOCUS_TABS] = (UiFocusItem){tabs.bounds, 1};
    const int schedule = (state->tab == SEASON_HUB_TAB_SCHEDULE && has_reg && season->num_regular_rounds > 0);
    const int stats = (state->tab == SEASON_HUB_TAB_STATS);
    items[HUB_FOCUS_SAVE] = (UiFocusItem){hub_save_btn_rect(), 1};
    items[HUB_FOCUS_BODY] =
        (UiFocusItem){body, ui_scroll_max_offset(hub_body_content_height(state, season), body.h) > 0.0f};
    items[HUB_FOCUS_ROUND_PREV] = (UiFocusItem){hub_sched_prev_rect(), schedule};
    items[HUB_FOCUS_ROUND_NEXT] = (UiFocusItem){hub_sched_next_rect(), schedule};
    items[HUB_FOCUS_STATS_BATTERS] = (UiFocusItem){hub_stats_toggle_rect(0), stats};
    items[HUB_FOCUS_STATS_RUNNERS] = (UiFocusItem){hub_stats_toggle_rect(1), stats};
    items[HUB_FOCUS_MAIN] = (UiFocusItem){hub_cta_btn_rect(), 1};
    return HUB_FOCUS_COUNT;
}

static void hub_select_tab(SeasonHubState* state, int has_reg, int visible_index)
{
    state->tab = hub_visible_tab_to_enum(has_reg, visible_index);
    memset(&state->scroll, 0, sizeof(state->scroll));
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

// The tabs, the round arrows and the stat toggles change the page in place; Save and the day's action are the
// area's to open.
static ScreenResult hub_activate(SeasonHubState* state, const Season* season, int item)
{
    if (item == HUB_FOCUS_ROUND_PREV) {
        if (state->round_view > 0) state->round_view--;
    } else if (item == HUB_FOCUS_ROUND_NEXT) {
        if (state->round_view + 1 < season->num_regular_rounds) state->round_view++;
    } else if (item == HUB_FOCUS_STATS_BATTERS || item == HUB_FOCUS_STATS_RUNNERS) {
        state->stats_mode = (item == HUB_FOCUS_STATS_RUNNERS) ? 1 : 0;
        memset(&state->scroll, 0, sizeof(state->scroll));
    } else if (item == HUB_FOCUS_SAVE || item == HUB_FOCUS_MAIN) {
        return SCREEN_DONE;
    }
    return SCREEN_STAY;
}

ScreenResult
update_season_hub(SeasonHubState* state, const Season* season, const KeyStates* keyStates, const PointerState* pointer)
{
    if (!season) return SCREEN_BACK;
    if (state->copy_status == WRITE_PENDING) {
        state->copy_status = (state->copy_path[0] != '\0') ? platform_file_status(state->copy_path) : WRITE_FAILED;
    } else if (state->copy_flash > 0) {
        state->copy_flash--;
    }
    const int has_reg = season->config.regular_format != SEASON_REGULAR_NONE;
    const UiTabStripSpec tabs = hub_tab_spec(has_reg);
    if (state->focus < 0 || state->focus >= HUB_FOCUS_COUNT) state->focus = HUB_FOCUS_MAIN;

    // The standings and the stats scroll inside the card.
    const UiRect body = hub_body_viewport();
    const float body_h = hub_body_content_height(state, season);
    if (body_h > 0.0f) ui_scroll_pane_update(&state->scroll, body, body_h, 16.0f, pointer);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;

    // A click on a tab is the strip's own: it shows that tab.
    const int clicked_tab = ui_tab_strip_update(&tabs, pointer);
    if (clicked_tab >= 0) {
        hub_select_tab(state, has_reg, clicked_tab);
        state->focus = HUB_FOCUS_TABS;
        return SCREEN_STAY;
    }

    UiFocusItem items[HUB_FOCUS_COUNT];
    hub_focus_items(state, season, items);
    const int chosen = ui_focus_chosen(items, HUB_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return hub_activate(state, season, chosen);

    const UiDir dir = ui_nav_dir(&nav);
    int tab = hub_enum_to_visible_tab(has_reg, state->tab);
    if (nav.prev_tab || nav.next_tab) {
        // The tab keys turn the tab from anywhere.
        ui_tabs_step(&tab, tabs.count, nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        if (tab != hub_enum_to_visible_tab(has_reg, state->tab)) hub_select_tab(state, has_reg, tab);
    } else if (state->focus == HUB_FOCUS_TABS && ui_tabs_step(&tab, tabs.count, dir)) {
        if (tab != hub_enum_to_visible_tab(has_reg, state->tab)) hub_select_tab(state, has_reg, tab);
    } else if (state->focus == HUB_FOCUS_BODY &&
               ui_scroll_pane_step(&state->scroll, body.h, body_h, dir, HUB_SCROLL_STEP)) {
        // The body scrolled; focus leaves it only once it reaches its edge.
    } else {
        state->focus = ui_focus_neighbor(items, HUB_FOCUS_COUNT, state->focus, dir);
    }
    return SCREEN_STAY;
}

static void draw_hub_standings(
    const SeasonHubState* state, const Season* season, const ScreenGeometry* screen, const PointerState* pointer,
    Language lang
)
{
    UiRect c = hub_card_rect();
    SeasonStandingRow rows[SEASON_MAX_CLUBS];
    season_compute_standings(season, rows);

    // Header row
    const float hy = c.y + 24.0f;
    const float col_rank = c.x + 34.0f;
    const float col_club = c.x + 136.0f;
    const float col_o = c.x + 680.0f;
    const float col_v = c.x + 780.0f;
    const float col_h = c.x + 880.0f;
    const float col_3p = c.x + 985.0f;
    const float col_2p = c.x + 1085.0f;
    const float col_1p = c.x + 1185.0f;
    const float col_0p = c.x + 1285.0f;
    const float col_j = c.x + 1415.0f;
    const float col_p = c.x + 1620.0f;

    draw_text_2d("#", col_rank, hy, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(lang, STR_COL_NAME), col_club, hy, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(lang, STR_SEASON_COL_O), col_o, hy, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
    draw_text_2d(i18n_get(lang, STR_SEASON_COL_V), col_v, hy, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
    draw_text_2d(i18n_get(lang, STR_SEASON_COL_H), col_h, hy, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
    draw_text_2d("3p", col_3p, hy, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
    draw_text_2d("2p", col_2p, hy, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
    draw_text_2d("1p", col_1p, hy, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
    draw_text_2d("0p", col_0p, hy, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
    draw_text_2d(i18n_get(lang, STR_SEASON_COL_J), col_j, hy, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
    draw_text_2d(i18n_get(lang, STR_SEASON_COL_P), col_p, hy, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
    render_draw_rect_2d(c.x + 24.0f, c.y + 66.0f, c.w - 48.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.22f);

    UiRect vp = {c.x + 20.0f, c.y + 78.0f, c.w - 40.0f, c.h - 96.0f};
    float content_h = (float)season->num_clubs * 48.0f + 16.0f;

    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    for (int i = 0; i < season->num_clubs; i++) {
        const SeasonStandingRow* r = &rows[i];
        float ry = vp.y + (float)i * 48.0f - state->scroll.scroll_y;
        if (ry + 44.0f < vp.y || ry > vp.y + vp.h) continue;

        int is_user = (r->club_index == season->user_club);
        UiRect row_rect = {vp.x + 4.0f, ry, vp.w - 28.0f, 42.0f};
        if (is_user) {
            render_draw_rect_2d(row_rect.x, row_rect.y, row_rect.w, row_rect.h, 0.99f, 0.97f, 0.78f, 0.92f);
            ui_draw_border_2d(row_rect, 2.0f, 0.10f, 0.22f, 0.06f, 0.60f);
        } else if ((i & 1) == 0) {
            render_draw_rect_2d(row_rect.x, row_rect.y, row_rect.w, row_rect.h, 0.90f, 0.96f, 0.78f, 0.45f);
        }

        char buf[32];
        snprintf(buf, sizeof(buf), "%d.", i + 1);
        draw_text_2d(buf, col_rank, ry + 7.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);

        ui_draw_kit_swatch((UiRect){col_club - 38.0f, ry + 7.0f, 24.0f, 28.0f}, &season->clubs[r->club_index].kit);
        draw_text_2d_fit(
            season->clubs[r->club_index].name, col_club, ry + 7.0f, 500.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT
        );

        snprintf(buf, sizeof(buf), "%d", r->played);
        draw_text_2d(buf, col_o, ry + 7.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->wins);
        draw_text_2d(buf, col_v, ry + 7.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->losses);
        draw_text_2d(buf, col_h, ry + 7.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->wins_3p);
        draw_text_2d(buf, col_3p, ry + 7.0f, ui_text_unchecked(24.0f), TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->wins_2p);
        draw_text_2d(buf, col_2p, ry + 7.0f, ui_text_unchecked(24.0f), TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->losses_1p);
        draw_text_2d(buf, col_1p, ry + 7.0f, ui_text_unchecked(24.0f), TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->losses_0p);
        draw_text_2d(buf, col_0p, ry + 7.0f, ui_text_unchecked(24.0f), TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d-%d", r->runs_for, r->runs_against);
        draw_text_2d(buf, col_j, ry + 7.0f, ui_text_unchecked(24.0f), TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->points);
        draw_text_2d(buf, col_p, ry + 6.0f, ui_text_unchecked(28.0f), TEXT_ALIGN_CENTER);

        // Crisp playoff cutoff line right below the last qualifying spot.
        if (i + 1 == season->config.playoff_teams && i + 1 < season->num_clubs) {
            render_draw_rect_2d(vp.x + 8.0f, ry + 44.0f, vp.w - 36.0f, 3.0f, 0.14f, 0.44f, 0.16f, 0.80f);
        }
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, content_h, 16.0f, &state->scroll, pointer);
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

static void
draw_hub_schedule(const SeasonHubState* state, const Season* season, const PointerState* pointer, Language lang)
{
    UiRect c = hub_card_rect();
    if (season->config.regular_format == SEASON_REGULAR_NONE || season->num_regular_rounds <= 0) {
        // Playoffs-only schedule: list today's active series cleanly.
        draw_text_2d(
            season_playoff_step_name(season->playoff_round_step, season->series[SEASON_SERIES_BRONZE].active, lang),
            c.x + c.w * 0.5f, c.y + 30.0f, ui_text_unchecked(38.0f), TEXT_ALIGN_CENTER
        );
        SeasonScheduledSlot slots[SEASON_MAX_DAY_MATCHES];
        int count = season_get_todays_matches(season, slots, SEASON_MAX_DAY_MATCHES);
        for (int i = 0; i < count; i++) {
            UiRect row = {c.x + 120.0f, c.y + 116.0f + (float)i * 116.0f, c.w - 240.0f, 96.0f};
            int is_user = (slots[i].club_a == season->user_club || slots[i].club_b == season->user_club);
            render_draw_rect_2d(
                row.x, row.y, row.w, row.h, is_user ? 0.99f : 0.93f, is_user ? 0.97f : 0.97f, is_user ? 0.78f : 0.85f,
                0.92f
            );
            ui_draw_border_2d(row, 2.0f, 0.08f, 0.12f, 0.05f, 0.55f);

            ui_draw_kit_swatch(
                (UiRect){row.x + 28.0f, row.y + 24.0f, 32.0f, 48.0f}, &season->clubs[slots[i].club_a].kit
            );
            draw_text_2d_fit(
                season->clubs[slots[i].club_a].name, row.x + 76.0f, row.y + 30.0f, 440.0f, ui_text_unchecked(32.0f),
                TEXT_ALIGN_LEFT
            );

            char mid[48];
            snprintf(mid, sizeof(mid), "%d - %d", slots[i].wins_a, slots[i].wins_b);
            draw_text_2d(mid, row.x + row.w * 0.5f, row.y + 28.0f, ui_text_unchecked(34.0f), TEXT_ALIGN_CENTER);

            ui_draw_kit_swatch(
                (UiRect){row.x + row.w - 60.0f, row.y + 24.0f, 32.0f, 48.0f}, &season->clubs[slots[i].club_b].kit
            );
            const char* bname = season->clubs[slots[i].club_b].name;
            float bw = get_text_width_2d(bname, (unsigned int)strlen(bname), ui_text_unchecked(32.0f));
            if (bw > 440.0f) bw = 440.0f;
            draw_text_2d_fit(
                bname, row.x + row.w - 76.0f - bw, row.y + 30.0f, 440.0f, ui_text_unchecked(32.0f), TEXT_ALIGN_LEFT
            );
        }
        return;
    }

    int rnd = state->round_view;
    if (rnd < 0) rnd = 0;
    if (rnd >= season->num_regular_rounds) rnd = season->num_regular_rounds - 1;

    ui_draw_button(
        hub_sched_prev_rect(), i18n_get(lang, STR_UI_PREV), ui_text_unchecked(26.0f), UI_BTN_SUBTLE,
        state->focus == HUB_FOCUS_ROUND_PREV, rnd > 0, pointer
    );
    ui_draw_button(
        hub_sched_next_rect(), i18n_get(lang, STR_UI_NEXT), ui_text_unchecked(26.0f), UI_BTN_SUBTLE,
        state->focus == HUB_FOCUS_ROUND_NEXT, rnd + 1 < season->num_regular_rounds, pointer
    );

    char title[64];
    snprintf(title, sizeof(title), i18n_get(lang, STR_SEASON_ROUND_FMT), rnd + 1, season->num_regular_rounds);
    draw_text_2d(title, c.x + c.w * 0.5f, c.y + 16.0f, ui_text_unchecked(36.0f), TEXT_ALIGN_CENTER);
    draw_text_2d(
        i18n_get(lang, STR_SEASON_SCORE_LEGEND), c.x + c.w * 0.5f, c.y + 57.0f, ui_text_unchecked(22.0f),
        TEXT_ALIGN_CENTER
    );
    render_draw_rect_2d(c.x + 24.0f, c.y + 88.0f, c.w - 48.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

    int base = rnd * season->games_per_round;
    int drawn = 0;
    for (int g = 0; g < season->games_per_round && drawn < 8; g++) {
        const SeasonMatch* m = &season->regular_matches[base + g];
        if (m->club_a < 0 || m->club_b < 0) continue;

        float ry = c.y + 112.0f + (float)drawn * 92.0f;
        UiRect row = {c.x + 60.0f, ry, c.w - 120.0f, 78.0f};
        int is_user = (m->club_a == season->user_club || m->club_b == season->user_club);
        render_draw_rect_2d(
            row.x, row.y, row.w, row.h, is_user ? 0.99f : 0.93f, is_user ? 0.97f : 0.97f, is_user ? 0.78f : 0.85f, 0.90f
        );
        ui_draw_border_2d(row, is_user ? 2.5f : 1.5f, 0.08f, 0.12f, 0.05f, is_user ? 0.75f : 0.40f);

        ui_draw_kit_swatch((UiRect){row.x + 24.0f, row.y + 18.0f, 28.0f, 42.0f}, &season->clubs[m->club_a].kit);
        draw_text_2d_fit(
            season->clubs[m->club_a].name, row.x + 68.0f, row.y + 23.0f, 420.0f, ui_text_unchecked(30.0f),
            TEXT_ALIGN_LEFT
        );

        char score[64];
        format_match_scoreline(m, score, sizeof(score));
        draw_text_2d_fit(
            score, row.x + row.w * 0.5f, row.y + 24.0f, 520.0f, ui_text_unchecked(28.0f), TEXT_ALIGN_CENTER
        );

        ui_draw_kit_swatch((UiRect){row.x + row.w - 52.0f, row.y + 18.0f, 28.0f, 42.0f}, &season->clubs[m->club_b].kit);
        const char* bname = season->clubs[m->club_b].name;
        unsigned int blen = (unsigned int)strlen(bname);
        float bf = font_atlas_fit_size(get_font_atlas(), bname, blen, 420.0f, 30.0f, 18.0f);
        float bw = get_text_width_2d(bname, blen, ui_text_unchecked(bf));
        draw_text_2d_fit(
            bname, row.x + row.w - 68.0f - bw, row.y + 23.0f, 420.0f, ui_text_unchecked(30.0f), TEXT_ALIGN_LEFT
        );

        drawn++;
    }
}

static void draw_series_card(
    UiRect r, const Season* season, const char* header, int club_a, int club_b, int seed_a, int seed_b, int wins_a,
    int wins_b, int winner_club
)
{
    int user_in = (club_a == season->user_club || club_b == season->user_club);
    render_draw_rect_2d(
        r.x, r.y, r.w, r.h, user_in ? 0.99f : 0.94f, user_in ? 0.97f : 0.98f, user_in ? 0.80f : 0.86f, 0.94f
    );
    ui_draw_border_2d(r, user_in ? 2.5f : 1.5f, 0.08f, 0.12f, 0.05f, user_in ? 0.80f : 0.45f);

    if (header && header[0] != '\0') {
        draw_text_2d_fit(header, r.x + 14.0f, r.y + 6.0f, r.w - 28.0f, ui_text_unchecked(20.0f), TEXT_ALIGN_LEFT);
    }

    int clubs[2] = {club_a, club_b};
    int seeds[2] = {seed_a, seed_b};
    int wins[2] = {wins_a, wins_b};
    float row_y0 = r.y + (header ? 32.0f : 14.0f);
    float row_h = (r.h - (header ? 38.0f : 22.0f)) * 0.5f;

    for (int side = 0; side < 2; side++) {
        float y = row_y0 + (float)side * row_h;
        int c = clubs[side];
        if (side == 1) {
            render_draw_rect_2d(r.x + 12.0f, y - 2.0f, r.w - 24.0f, 1.5f, 0.08f, 0.12f, 0.05f, 0.16f);
        }
        int is_win = (winner_club >= 0 && winner_club == c);
        if (is_win) {
            render_draw_rect_2d(r.x + 4.0f, y + 1.0f, r.w - 8.0f, row_h - 4.0f, 0.78f, 0.93f, 0.56f, 0.55f);
        }

        if (c >= 0 && c < season->num_clubs) {
            float x = r.x + 14.0f;
            if (seeds[side] > 0) {
                char sb[16];
                snprintf(sb, sizeof(sb), "#%d", seeds[side]);
                draw_text_2d(sb, x, y + (row_h - 22.0f) * 0.5f, ui_text_unchecked(22.0f), TEXT_ALIGN_LEFT);
                x += 38.0f;
            }
            ui_draw_kit_swatch((UiRect){x, y + (row_h - 24.0f) * 0.5f, 20.0f, 24.0f}, &season->clubs[c].kit);
            x += 28.0f;
            draw_text_2d_fit(
                season->clubs[c].name, x, y + (row_h - 24.0f) * 0.5f, r.w - (x - r.x) - 52.0f, ui_text_unchecked(24.0f),
                TEXT_ALIGN_LEFT
            );

            char wb[8];
            snprintf(wb, sizeof(wb), "%d", wins[side]);
            draw_text_2d(
                wb, r.x + r.w - 26.0f, y + (row_h - 26.0f) * 0.5f, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER
            );
        } else {
            draw_text_2d("-", r.x + 20.0f, y + (row_h - 24.0f) * 0.5f, ui_text_unchecked(24.0f), TEXT_ALIGN_LEFT);
        }
    }
}

static void draw_hub_playoffs(const Season* season, Language lang)
{
    UiRect c = hub_card_rect();
    const int n = season->config.playoff_teams;

    if (season->phase == SEASON_PHASE_REGULAR) {
        draw_text_2d_fit(
            i18n_get(lang, STR_SEASON_PLAYOFFS_PENDING), c.x + c.w * 0.5f, c.y + 18.0f, c.w - 80.0f,
            ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER
        );
    } else if (season->config.regular_format != SEASON_REGULAR_NONE && n == 8) {
        draw_text_2d_fit(
            i18n_get(lang, STR_SEASON_RESEED_NOTE), c.x + c.w * 0.5f, c.y + 18.0f, c.w - 80.0f,
            ui_text_unchecked(24.0f), TEXT_ALIGN_CENTER
        );
    }

    if (n == 8) {
        const float col_w = 480.0f;
        const float col0_x = c.x + 56.0f;
        const float col1_x = c.x + 636.0f;
        const float col2_x = c.x + 1216.0f;
        const float card_h = 116.0f;

        draw_text_2d(
            i18n_get(lang, STR_SEASON_PHASE_QF), col0_x + col_w * 0.5f, c.y + 56.0f, ui_text_unchecked(28.0f),
            TEXT_ALIGN_CENTER
        );
        draw_text_2d(
            i18n_get(lang, STR_SEASON_PHASE_SF), col1_x + col_w * 0.5f, c.y + 56.0f, ui_text_unchecked(28.0f),
            TEXT_ALIGN_CENTER
        );
        draw_text_2d(
            i18n_get(lang, STR_SEASON_PHASE_FINAL), col2_x + col_w * 0.5f, c.y + 56.0f, ui_text_unchecked(28.0f),
            TEXT_ALIGN_CENTER
        );

        for (int i = 0; i < 4; i++) {
            UiRect r = {col0_x, c.y + 104.0f + (float)i * 144.0f, col_w, card_h};
            const PlayoffSeries* s = &season->series[SEASON_SERIES_QF0 + i];
            draw_series_card(
                r, season, NULL, s->club_a, s->club_b, s->seed_a, s->seed_b, s->wins_a, s->wins_b, s->winner_club
            );
        }

        UiRect sf0 = {col1_x, c.y + 176.0f, col_w, card_h};
        UiRect sf1 = {col1_x, c.y + 464.0f, col_w, card_h};
        const PlayoffSeries* s0 = &season->series[SEASON_SERIES_SF0];
        const PlayoffSeries* s1 = &season->series[SEASON_SERIES_SF1];
        draw_series_card(
            sf0, season, NULL, s0->club_a, s0->club_b, s0->seed_a, s0->seed_b, s0->wins_a, s0->wins_b, s0->winner_club
        );
        draw_series_card(
            sf1, season, NULL, s1->club_a, s1->club_b, s1->seed_a, s1->seed_b, s1->wins_a, s1->wins_b, s1->winner_club
        );

        UiRect fin = {col2_x, c.y + 236.0f, col_w, 134.0f};
        UiRect brz = {col2_x, c.y + 464.0f, col_w, 134.0f};
        const PlayoffSeries* sf = &season->series[SEASON_SERIES_FINAL];
        const PlayoffSeries* sb = &season->series[SEASON_SERIES_BRONZE];
        draw_series_card(
            fin, season, i18n_get(lang, STR_SEASON_PHASE_FINAL), sf->club_a, sf->club_b, sf->seed_a, sf->seed_b,
            sf->wins_a, sf->wins_b, sf->winner_club
        );
        draw_series_card(
            brz, season, i18n_get(lang, STR_SEASON_PHASE_BRONZE), sb->club_a, sb->club_b, sb->seed_a, sb->seed_b,
            sb->wins_a, sb->wins_b, sb->winner_club
        );

        // Clean connecting lines SF -> Final
        ui_draw_line_2d(
            col1_x + col_w, sf0.y + sf0.h * 0.5f, col2_x, fin.y + fin.h * 0.35f, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
        );
        ui_draw_line_2d(
            col1_x + col_w, sf1.y + sf1.h * 0.5f, col2_x, fin.y + fin.h * 0.65f, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
        );
    } else if (n == 4) {
        const float col_w = 560.0f;
        const float col0_x = c.x + 216.0f;
        const float col1_x = c.x + 976.0f;

        draw_text_2d(
            i18n_get(lang, STR_SEASON_PHASE_SF), col0_x + col_w * 0.5f, c.y + 66.0f, ui_text_unchecked(32.0f),
            TEXT_ALIGN_CENTER
        );
        draw_text_2d(
            i18n_get(lang, STR_SEASON_PHASE_FINALS_DAY), col1_x + col_w * 0.5f, c.y + 66.0f, ui_text_unchecked(32.0f),
            TEXT_ALIGN_CENTER
        );

        UiRect sf0 = {col0_x, c.y + 152.0f, col_w, 140.0f};
        UiRect sf1 = {col0_x, c.y + 422.0f, col_w, 140.0f};
        const PlayoffSeries* s0 = &season->series[SEASON_SERIES_SF0];
        const PlayoffSeries* s1 = &season->series[SEASON_SERIES_SF1];
        draw_series_card(
            sf0, season, NULL, s0->club_a, s0->club_b, s0->seed_a, s0->seed_b, s0->wins_a, s0->wins_b, s0->winner_club
        );
        draw_series_card(
            sf1, season, NULL, s1->club_a, s1->club_b, s1->seed_a, s1->seed_b, s1->wins_a, s1->wins_b, s1->winner_club
        );

        UiRect fin = {col1_x, c.y + 152.0f, col_w, 152.0f};
        UiRect brz = {col1_x, c.y + 422.0f, col_w, 152.0f};
        const PlayoffSeries* sf = &season->series[SEASON_SERIES_FINAL];
        const PlayoffSeries* sb = &season->series[SEASON_SERIES_BRONZE];
        draw_series_card(
            fin, season, i18n_get(lang, STR_SEASON_PHASE_FINAL), sf->club_a, sf->club_b, sf->seed_a, sf->seed_b,
            sf->wins_a, sf->wins_b, sf->winner_club
        );
        draw_series_card(
            brz, season, i18n_get(lang, STR_SEASON_PHASE_BRONZE), sb->club_a, sb->club_b, sb->seed_a, sb->seed_b,
            sb->wins_a, sb->wins_b, sb->winner_club
        );

        ui_draw_line_2d(
            col0_x + col_w, sf0.y + sf0.h * 0.5f, col1_x, fin.y + fin.h * 0.4f, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
        );
        ui_draw_line_2d(
            col0_x + col_w, sf1.y + sf1.h * 0.5f, col1_x, fin.y + fin.h * 0.6f, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
        );
    } else {
        // 2-club Final
        UiRect fin = {c.x + (c.w - 680.0f) * 0.5f, c.y + 220.0f, 680.0f, 190.0f};
        const PlayoffSeries* sf = &season->series[SEASON_SERIES_FINAL];
        draw_series_card(
            fin, season, i18n_get(lang, STR_SEASON_PHASE_FINAL), sf->club_a, sf->club_b, sf->seed_a, sf->seed_b,
            sf->wins_a, sf->wins_b, sf->winner_club
        );
    }
}

static void draw_hub_stats(
    const SeasonHubState* state, const Season* season, const ScreenGeometry* screen, const PointerState* pointer,
    Language lang
)
{
    UiRect c = hub_card_rect();
    ui_draw_button(
        hub_stats_toggle_rect(0), i18n_get(lang, STR_SEASON_STATS_BATTERS), ui_text_unchecked(25.0f),
        (state->stats_mode == 0) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->focus == HUB_FOCUS_STATS_BATTERS, 1, pointer
    );
    ui_draw_button(
        hub_stats_toggle_rect(1), i18n_get(lang, STR_SEASON_STATS_RUNNERS), ui_text_unchecked(25.0f),
        (state->stats_mode == 1) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->focus == HUB_FOCUS_STATS_RUNNERS, 1, pointer
    );

    SeasonLeaderboardEntry entries[20];
    int count = (state->stats_mode == 0) ? season_get_top_batters(season, entries, 20)
                                         : season_get_top_runners(season, entries, 20);
    if (count == 0) {
        draw_text_2d(
            i18n_get(lang, STR_SEASON_NO_STATS_YET), c.x + c.w * 0.5f, c.y + 320.0f, ui_text_unchecked(34.0f),
            TEXT_ALIGN_CENTER
        );
        return;
    }

    const float hy = c.y + 92.0f;
    draw_text_2d("#", c.x + 44.0f, hy, ui_text_unchecked(25.0f), TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(lang, STR_COL_NAME), c.x + 120.0f, hy, ui_text_unchecked(25.0f), TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(lang, STR_CLUBS_TITLE), c.x + 680.0f, hy, ui_text_unchecked(25.0f), TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(lang, STR_SEASON_COL_O), c.x + 1220.0f, hy, ui_text_unchecked(25.0f), TEXT_ALIGN_CENTER);
    if (state->stats_mode == 0) {
        draw_text_2d(i18n_get(lang, STR_SEASON_COL_KL), c.x + 1420.0f, hy, ui_text_unchecked(25.0f), TEXT_ALIGN_CENTER);
        draw_text_2d(
            i18n_get(lang, STR_SEASON_COL_YHT), c.x + 1610.0f, hy, ui_text_unchecked(25.0f), TEXT_ALIGN_CENTER
        );
    } else {
        draw_text_2d(
            i18n_get(lang, STR_SEASON_COL_TUODUT), c.x + 1540.0f, hy, ui_text_unchecked(25.0f), TEXT_ALIGN_CENTER
        );
    }
    render_draw_rect_2d(c.x + 24.0f, c.y + 128.0f, c.w - 48.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

    UiRect vp = {c.x + 20.0f, c.y + 138.0f, c.w - 40.0f, c.h - 156.0f};
    float content_h = (float)count * 46.0f + 16.0f;

    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    for (int i = 0; i < count; i++) {
        const SeasonLeaderboardEntry* e = &entries[i];
        float ry = vp.y + (float)i * 46.0f - state->scroll.scroll_y;
        if (ry + 42.0f < vp.y || ry > vp.y + vp.h) continue;

        int is_user = (e->club_index == season->user_club);
        if (is_user) {
            render_draw_rect_2d(vp.x + 4.0f, ry, vp.w - 28.0f, 40.0f, 0.99f, 0.97f, 0.78f, 0.90f);
        } else if ((i & 1) == 0) {
            render_draw_rect_2d(vp.x + 4.0f, ry, vp.w - 28.0f, 40.0f, 0.90f, 0.96f, 0.78f, 0.45f);
        }

        char buf[32];
        snprintf(buf, sizeof(buf), "%d.", i + 1);
        draw_text_2d(buf, c.x + 44.0f, ry + 6.0f, ui_text_unchecked(25.0f), TEXT_ALIGN_LEFT);

        const TeamData* club = &season->clubs[e->club_index];
        const char* pname = (e->player_index < club->num_players) ? club->players[e->player_index].name : "?";
        draw_text_2d_fit(pname, c.x + 120.0f, ry + 6.0f, 520.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);

        ui_draw_kit_swatch((UiRect){c.x + 642.0f, ry + 7.0f, 22.0f, 26.0f}, &club->kit);
        draw_text_2d_fit(club->name, c.x + 680.0f, ry + 6.0f, 460.0f, ui_text_unchecked(25.0f), TEXT_ALIGN_LEFT);

        snprintf(buf, sizeof(buf), "%d", e->matches);
        draw_text_2d(buf, c.x + 1220.0f, ry + 6.0f, ui_text_unchecked(25.0f), TEXT_ALIGN_CENTER);

        if (state->stats_mode == 0) {
            snprintf(buf, sizeof(buf), "%d+%d", e->kunnarit, e->lyodyt);
            draw_text_2d(buf, c.x + 1420.0f, ry + 6.0f, ui_text_unchecked(25.0f), TEXT_ALIGN_CENTER);
            snprintf(buf, sizeof(buf), "%d", e->kunnarit + e->lyodyt);
            draw_text_2d(buf, c.x + 1610.0f, ry + 5.0f, ui_text_unchecked(27.0f), TEXT_ALIGN_CENTER);
        } else {
            snprintf(buf, sizeof(buf), "%d", e->tuodut);
            draw_text_2d(buf, c.x + 1540.0f, ry + 5.0f, ui_text_unchecked(27.0f), TEXT_ALIGN_CENTER);
        }
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, content_h, 16.0f, &state->scroll, pointer);
}

static void draw_hub_settings(const Season* season, Language lang)
{
    static const StringId series_names[] = {STR_SEASON_BO1, STR_SEASON_BO3, STR_SEASON_BO5};
    const SeasonConfig* cfg = &season->config;
    const int regular = cfg->regular_format != SEASON_REGULAR_NONE;
    char matches[16], clubs[16], qualifiers[16], innings[16];
    snprintf(matches, sizeof(matches), "%d", season_regular_games_per_club(cfg->regular_format, season->num_clubs));
    snprintf(clubs, sizeof(clubs), "%d", season->num_clubs);
    snprintf(qualifiers, sizeof(qualifiers), "%d", cfg->playoff_teams);
    snprintf(innings, sizeof(innings), "%d", cfg->innings_per_period);
    const struct {
        StringId label;
        const char* value;
    } rows[] = {
        {STR_SEASON_FORMAT_LABEL, i18n_get(lang, regular ? STR_SEASON_FMT_FULL : STR_SEASON_FMT_PLAYOFFS)},
        {STR_SEASON_CLUBS_LABEL, clubs},
        {STR_SEASON_ROUNDS_LABEL, regular ? season_regular_format_label(cfg->regular_format, lang) : NULL},
        {STR_SEASON_MATCHES_PER_CLUB, regular ? matches : NULL},
        {STR_SEASON_PLAYOFF_CLUBS_LABEL, regular ? qualifiers : NULL},
        {STR_SEASON_SERIES_LABEL, i18n_get(lang, series_names[cfg->wins_to_advance - 1])},
        {STR_INNINGS_PER_PERIOD, innings},
    };
    const UiRect card = hub_card_rect();
    const float x = card.x + 212.0f;
    const float width = card.w - 424.0f;
    float y = card.y + 76.0f;
    for (size_t i = 0; i < sizeof(rows) / sizeof(*rows); i++) {
        if (!rows[i].value) continue;
        draw_text_2d(i18n_get(lang, rows[i].label), x, y, ui_text_unchecked(34.0f), TEXT_ALIGN_LEFT);
        draw_text_2d(rows[i].value, x + width * 0.53f, y, ui_text_unchecked(34.0f), TEXT_ALIGN_LEFT);
        render_draw_rect_2d(x, y + 56.0f, width, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);
        y += 86.0f;
    }
}

void draw_season_hub(
    const SeasonHubState* state, const Season* season, const PointerState* pointer, const ScreenGeometry* screen,
    Language lang
)
{
    const int has_reg = season->config.regular_format != SEASON_REGULAR_NONE;
    UiTabStripSpec tabs = hub_tab_spec(has_reg);
    static const StringId tab_names[SEASON_HUB_TAB_COUNT] = {
        [SEASON_HUB_TAB_STANDINGS] = STR_SEASON_TAB_STANDINGS, [SEASON_HUB_TAB_SCHEDULE] = STR_SEASON_TAB_SCHEDULE,
        [SEASON_HUB_TAB_PLAYOFFS] = STR_SEASON_TAB_PLAYOFFS,   [SEASON_HUB_TAB_STATS] = STR_SEASON_TAB_STATS,
        [SEASON_HUB_TAB_SETTINGS] = STR_SEASON_TAB_SETTINGS,
    };
    const char* labels[SEASON_HUB_TAB_COUNT];
    for (int i = 0; i < tabs.count; i++)
        labels[i] = i18n_get(lang, tab_names[hub_visible_tab_to_enum(has_reg, i)]);
    ui_draw_tab_strip(
        &tabs, labels, hub_enum_to_visible_tab(has_reg, state->tab), ui_text_unchecked(27.0f),
        state->focus == HUB_FOCUS_TABS, pointer
    );

    ui_draw_panel(hub_card_rect());
    switch (state->tab) {
    case SEASON_HUB_TAB_STANDINGS:
        draw_hub_standings(state, season, screen, pointer, lang);
        break;
    case SEASON_HUB_TAB_SCHEDULE:
        draw_hub_schedule(state, season, pointer, lang);
        break;
    case SEASON_HUB_TAB_PLAYOFFS:
        draw_hub_playoffs(season, lang);
        break;
    case SEASON_HUB_TAB_SETTINGS:
        draw_hub_settings(season, lang);
        break;
    case SEASON_HUB_TAB_STATS:
    default:
        draw_hub_stats(state, season, screen, pointer, lang);
        break;
    }
    if (state->focus == HUB_FOCUS_BODY) {
        ui_draw_focus_ring(hub_body_viewport());
    }
    const int main_focused = (state->focus == HUB_FOCUS_MAIN);

    // Bottom Action Dock
    UiRect dock = hub_dock_rect();
    ui_draw_panel(dock);
    const UiRect save_btn = hub_save_btn_rect();
    const int autosave_failed = (season_save_status(season) == WRITE_FAILED);
    ui_draw_button(
        save_btn, i18n_get(lang, autosave_failed ? STR_CLUBS_RETRY_SAVE : STR_SEASON_KEEP_COPY),
        ui_text_unchecked(28.0f), UI_BTN_SUBTLE, state->focus == HUB_FOCUS_SAVE, state->copy_status != WRITE_PENDING,
        pointer
    );
    // A failure is said until a save succeeds, whichever save it was: the season's own, or a copy the player asked for.
    const int save_failed = state->copy_status == WRITE_FAILED || autosave_failed;
    if (state->copy_flash > 0 || save_failed) {
        StringId msg = save_failed                           ? STR_SAVE_FAILED
                       : state->copy_status == WRITE_PENDING ? STR_SAVING
                                                             : STR_CONTROLS_SAVED;
        draw_text_2d_fit(
            i18n_get(lang, msg), save_btn.x + save_btn.w * 0.5f, dock.y + dock.h + 14.0f, save_btn.w + 80.0f,
            ui_text_unchecked(24.0f), TEXT_ALIGN_CENTER
        );
    }

    if (season_is_finished(season)) {
        char champ_buf[96];
        const char* cname = (season->gold_club >= 0 && season->gold_club < season->num_clubs)
                                ? season->clubs[season->gold_club].name
                                : "";
        snprintf(champ_buf, sizeof(champ_buf), i18n_get(lang, STR_SEASON_FINISHED_BANNER_FMT), cname);
        if (season->gold_club >= 0 && season->gold_club < season->num_clubs) {
            ui_draw_kit_swatch(
                (UiRect){dock.x + 32.0f, dock.y + 36.0f, 36.0f, 54.0f}, &season->clubs[season->gold_club].kit
            );
        }
        draw_text_2d_fit(champ_buf, dock.x + 88.0f, dock.y + 40.0f, 940.0f, ui_text_unchecked(40.0f), TEXT_ALIGN_LEFT);
        ui_draw_button(
            hub_cta_btn_rect(), i18n_get(lang, STR_SEASON_CEREMONY_BTN), ui_text_unchecked(32.0f), UI_BTN_PRIMARY,
            main_focused, 1, pointer
        );
        return;
    }

    SeasonScheduledSlot user_slot;
    if (season_find_user_match_today(season, &user_slot)) {
        char meta[96];
        if (!user_slot.is_playoff) {
            snprintf(
                meta, sizeof(meta), i18n_get(lang, STR_SEASON_ROUND_FMT), season->current_round + 1,
                season->num_regular_rounds
            );
        } else {
            const char* stage_lbl =
                (user_slot.index == SEASON_SERIES_BRONZE) ? i18n_get(lang, STR_SEASON_PHASE_BRONZE)
                : (user_slot.index == SEASON_SERIES_FINAL)
                    ? i18n_get(lang, STR_SEASON_PHASE_FINAL)
                    : season_playoff_step_name(
                          season->playoff_round_step, season->series[SEASON_SERIES_BRONZE].active, lang
                      );
            snprintf(meta, sizeof(meta), "%s  ·  %d - %d", stage_lbl, user_slot.wins_a, user_slot.wins_b);
        }
        draw_text_2d(meta, dock.x + 32.0f, dock.y + 18.0f, ui_text_unchecked(24.0f), TEXT_ALIGN_LEFT);

        ui_draw_kit_swatch(
            (UiRect){dock.x + 32.0f, dock.y + 56.0f, 30.0f, 44.0f}, &season->clubs[user_slot.club_a].kit
        );
        const char* name_a = season->clubs[user_slot.club_a].name;
        const char* name_b = season->clubs[user_slot.club_b].name;
        char matchup_a[96];
        snprintf(matchup_a, sizeof(matchup_a), "%s   vs", name_a);
        float w_a = get_text_width_2d(matchup_a, (unsigned int)strlen(matchup_a), ui_text_unchecked(36.0f));
        if (w_a > 420.0f) w_a = 420.0f;
        draw_text_2d_fit(matchup_a, dock.x + 78.0f, dock.y + 58.0f, 420.0f, ui_text_unchecked(36.0f), TEXT_ALIGN_LEFT);
        float swatch_b_x = dock.x + 78.0f + w_a + 24.0f;
        ui_draw_kit_swatch((UiRect){swatch_b_x, dock.y + 56.0f, 30.0f, 44.0f}, &season->clubs[user_slot.club_b].kit);
        draw_text_2d_fit(name_b, swatch_b_x + 44.0f, dock.y + 58.0f, 420.0f, ui_text_unchecked(36.0f), TEXT_ALIGN_LEFT);

        ui_draw_button(
            hub_cta_btn_rect(), i18n_get(lang, STR_SEASON_PLAY_MATCH), ui_text_unchecked(34.0f), UI_BTN_PRIMARY,
            main_focused, 1, pointer
        );
    } else {
        const char* msg = (season->phase == SEASON_PHASE_REGULAR) ? i18n_get(lang, STR_SEASON_BYE_DAY)
                                                                  : i18n_get(lang, STR_SEASON_ELIMINATED_DAY);
        draw_text_2d_fit(msg, dock.x + 36.0f, dock.y + 44.0f, 990.0f, ui_text_unchecked(34.0f), TEXT_ALIGN_LEFT);
        ui_draw_button(
            hub_cta_btn_rect(), i18n_get(lang, STR_SEASON_SIM_ROUND), ui_text_unchecked(32.0f), UI_BTN_PRIMARY,
            main_focused, 1, pointer
        );
    }
}
