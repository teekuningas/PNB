#include "season_champions_menu.h"

#include <stdio.h>
#include <string.h>
#include "hall_of_fame.h"
#include "i18n.h"
#include "log.h"
#include "menu_helpers.h"
#include "platform.h"
#include "ui_draw.h"
#include "ui_layout.h"

#define CHAMPIONS_MOST_W 1360.0f
#define CHAMPIONS_WIDE_CARD 860.0f
#define CHAMPIONS_ROW_GAP 12.0f

SeasonChampionsLayout season_champions_layout(int count, const UiFrame* ui)
{
    const UiMetrics* m = &ui->metrics;
    const UiScaffoldNeeds needs = {.most_w = CHAMPIONS_MOST_W};
    SeasonChampionsLayout layout = {.at = ui_scaffold(ui, &needs), .row_gap = CHAMPIONS_ROW_GAP};
    layout.viewport = layout.at.body;

    const float heading_h = ui_text(m, UI_TEXT_HEADING).units;
    const float label_h = ui_text(m, UI_TEXT_LABEL).units;
    const float cap_h = ui_text(m, UI_TEXT_CAPTION).units;

    for (int pass = 0; pass < 2; pass++) {
        const float sb = (pass == 1) ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
        const float avail_w = layout.viewport.w - sb;
        layout.wide_card = (avail_w >= CHAMPIONS_WIDE_CARD) ? 1 : 0;
        if (layout.wide_card) {
            float h = 2.0f * label_h + 52.0f;
            if (h < 112.0f) h = 112.0f;
            layout.row_h = h;
        } else {
            float h = cap_h + heading_h + label_h + cap_h + 72.0f;
            if (h < 184.0f) h = 184.0f;
            layout.row_h = h;
        }
        layout.content_h = (count > 0) ? ((float)count * (layout.row_h + layout.row_gap) - layout.row_gap) : 0.0f;
        layout.has_scrollbar = (ui_scroll_max_offset(layout.content_h, layout.viewport.h) > 0.0f) ? 1 : 0;
        if (pass == 0 && !layout.has_scrollbar) break;
    }
    return layout;
}

UiRect season_champions_row_rect(const SeasonChampionsLayout* layout, float scroll_y, int shown)
{
    const float sb = layout->has_scrollbar ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
    return (UiRect){
        layout->viewport.x,
        layout->viewport.y - scroll_y + (float)shown * (layout->row_h + layout->row_gap),
        layout->viewport.w - sb,
        layout->row_h,
    };
}

void enter_season_champions(SeasonChampionsState* state)
{
    memset(state, 0, sizeof(*state));
    char dir[PATH_MAX];
    state->load_failed =
        platform_get_profile_champions_dir(dir, sizeof(dir)) != 0 || hall_of_fame_load_dir(&state->hall, dir) != 0;
}

ScreenResult update_season_champions(
    SeasonChampionsState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui
)
{
    const SeasonChampionsLayout layout = season_champions_layout(state->hall.count, ui);
    ui_scroll_pane_update(&state->scroll, layout.viewport, layout.content_h, UI_SCROLLBAR_WIDTH, pointer);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    (void)ui_scroll_pane_step(
        &state->scroll, layout.viewport.h, layout.content_h, ui_nav_dir(&nav), layout.row_h + layout.row_gap
    );
    return SCREEN_STAY;
}

static void
draw_champions_row(const HallOfFameEntry* e, int season_number, UiRect row, int wide, const UiMetrics* m, Language lang)
{
    ui_draw_row_bg(row, NULL, 0, 0, 0, 0, 0);
    const UiRect inner = ui_inset(row, 18.0f);
    const UiTextSize heading_sz = ui_text(m, UI_TEXT_HEADING);
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);
    char line[192];

    if (wide) {
        const UiCut left = ui_cut_left(inner, 180.0f, 16.0f);
        const UiCut mid = ui_cut_left(left.rest, left.rest.w * 0.46f, 20.0f);

        snprintf(line, sizeof(line), i18n_get(lang, STR_HALL_SEASON_FMT), season_number);
        ui_draw_words_left(line, left.strip.x, left.strip.y + left.strip.h * 0.30f, left.strip.w, label_sz, 0);
        if (e->user_club) {
            ui_draw_words_left(
                i18n_get(lang, STR_HALL_OWN_CLUB), left.strip.x, left.strip.y + left.strip.h * 0.74f, left.strip.w,
                cap_sz, 0
            );
        }

        const float star_r = 16.0f;
        const float mid_cy = mid.strip.y + mid.strip.h * 0.50f;
        ui_draw_star_2d(mid.strip.x + star_r, mid_cy, star_r);
        ui_draw_words_left(
            e->club_name, mid.strip.x + 2.0f * star_r + 12.0f, mid_cy, mid.strip.w - 2.0f * star_r - 12.0f, heading_sz,
            0
        );

        snprintf(
            line, sizeof(line), i18n_get(lang, STR_HALL_FINAL_FMT), e->final_wins, e->final_losses, e->runner_up_name
        );
        ui_draw_words_left(line, mid.rest.x, mid.rest.y + mid.rest.h * 0.30f, mid.rest.w, label_sz, 0);
        if (e->best_player[0] != '\0') {
            snprintf(
                line, sizeof(line), i18n_get(lang, STR_HALL_BEST_FMT), e->best_player, e->best_kunnarit, e->best_lyodyt,
                e->best_tuodut
            );
            ui_draw_words_left(line, mid.rest.x, mid.rest.y + mid.rest.h * 0.74f, mid.rest.w, cap_sz, 0);
        }
        return;
    }

    // Narrow card: four stacked lines spaced from their own heights so none crowd the next.
    const float gap = 8.0f;
    const float y0 = inner.y + 0.5f * cap_sz.units;
    const float y1 = inner.y + cap_sz.units + gap + 0.5f * heading_sz.units;
    const float y2 = inner.y + cap_sz.units + heading_sz.units + 2.0f * gap + 0.5f * label_sz.units;
    const float y3 = inner.y + cap_sz.units + heading_sz.units + label_sz.units + 3.0f * gap + 0.5f * cap_sz.units;

    snprintf(line, sizeof(line), i18n_get(lang, STR_HALL_SEASON_FMT), season_number);
    if (e->user_club) {
        const UiCut tag = ui_cut_left(inner, inner.w * 0.55f, 12.0f);
        ui_draw_words_left(line, tag.strip.x, y0, tag.strip.w, cap_sz, 0);
        ui_draw_words_left(i18n_get(lang, STR_HALL_OWN_CLUB), tag.rest.x, y0, tag.rest.w, cap_sz, 0);
    } else {
        ui_draw_words_left(line, inner.x, y0, inner.w, cap_sz, 0);
    }

    const float star_r = 14.0f;
    ui_draw_star_2d(inner.x + star_r, y1, star_r);
    ui_draw_words_left(
        e->club_name, inner.x + 2.0f * star_r + 10.0f, y1, inner.w - 2.0f * star_r - 10.0f, heading_sz, 0
    );

    snprintf(line, sizeof(line), i18n_get(lang, STR_HALL_FINAL_FMT), e->final_wins, e->final_losses, e->runner_up_name);
    ui_draw_words_left(line, inner.x, y2, inner.w, label_sz, 0);
    if (e->best_player[0] != '\0') {
        snprintf(
            line, sizeof(line), i18n_get(lang, STR_HALL_BEST_FMT), e->best_player, e->best_kunnarit, e->best_lyodyt,
            e->best_tuodut
        );
        ui_draw_words_left(line, inner.x, y3, inner.w, cap_sz, 0);
    }
}

void draw_season_champions(
    const SeasonChampionsState* state, const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen,
    Language lang
)
{
    const UiMetrics* m = &ui->metrics;
    const SeasonChampionsLayout layout = season_champions_layout(state->hall.count, ui);
    ui_draw_heading(layout.at.heading, i18n_get(lang, STR_SEASON_CHAMPIONS), NULL, m);

    const UiRect vp = layout.viewport;
    if (state->load_failed || state->hall.count <= 0) {
        const UiTextSize body = ui_text(m, UI_TEXT_BODY);
        const UiRect card = ui_rest(vp, 220.0f);
        ui_draw_panel(card);
        const UiRect inner = ui_inset(card, 32.0f);
        draw_text_block_2d(
            i18n_get(lang, state->load_failed ? STR_HALL_LOAD_FAILED : STR_HALL_EMPTY), inner.x, inner.y + 18.0f,
            inner.w, body, body.units * 1.4f
        );
        return;
    }

    render_set_scissor_2d(screen, vp.x - 4.0f, vp.y - 4.0f, vp.w + 8.0f, vp.h + 8.0f);
    for (int shown = 0; shown < state->hall.count; shown++) {
        // Newest first: the last row recorded leads the page.
        const int index = state->hall.count - 1 - shown;
        const UiRect row = season_champions_row_rect(&layout, state->scroll.scroll_y, shown);
        if (row.y + row.h < vp.y || row.y > vp.y + vp.h) continue;
        draw_champions_row(&state->hall.entries[index], index + 1, row, layout.wide_card, m, lang);
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout.content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);
}

void season_champions_enshrine(const Season* season)
{
    char dir[PATH_MAX];
    if (season == NULL || platform_get_profile_champions_dir(dir, sizeof(dir)) != 0) return;
    HallOfFameEntry entry;
    if (!hall_of_fame_entry_from_season(season, &entry)) return;
    if (hall_of_fame_save_entry_to_dir(&entry, dir) == WRITE_FAILED) {
        pnb_log(LOG_WARN, "Failed to save Hall of Fame entry for season %s", entry.season_id);
    }
}
