#include "season_champions_menu.h"

#include <stdio.h>
#include <string.h>
#include "display.h"
#include "hall_of_fame.h"
#include "i18n.h"
#include "menu_helpers.h"
#include "platform.h"
#include "ui_draw.h"
#include "ui_layout.h"

#define CHAMPIONS_ROW_HEIGHT 112.0f
#define CHAMPIONS_ROW_GAP 12.0f
#define CHAMPIONS_SCROLL_STEP 124.0f

static UiRect champions_viewport(void)
{
    return (UiRect){260.0f, 170.0f, 1400.0f, 860.0f};
}

static float champions_content_height(const SeasonChampionsState* state)
{
    if (state->hall.count <= 0) return 0.0f;
    return (float)state->hall.count * (CHAMPIONS_ROW_HEIGHT + CHAMPIONS_ROW_GAP) - CHAMPIONS_ROW_GAP;
}

void enter_season_champions(SeasonChampionsState* state)
{
    memset(state, 0, sizeof(*state));
    char path[PATH_MAX];
    state->load_failed =
        platform_get_hall_of_fame_path(path, sizeof(path)) != 0 || hall_of_fame_load(&state->hall, path) != 0;
}

ScreenResult
update_season_champions(SeasonChampionsState* state, const KeyStates* keyStates, const PointerState* pointer)
{
    const UiRect vp = champions_viewport();
    const float content_h = champions_content_height(state);
    ui_scroll_pane_update(&state->scroll, vp, content_h, 18.0f, pointer);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    (void)ui_scroll_pane_step(&state->scroll, vp.h, content_h, ui_nav_dir(&nav), CHAMPIONS_SCROLL_STEP);
    return SCREEN_STAY;
}

static void draw_champions_row(const HallOfFameEntry* e, int season_number, UiRect row, Language lang)
{
    ui_draw_row_bg(row, 0, 0, 0, 0, 0);
    char line[192];

    snprintf(line, sizeof(line), i18n_get(lang, STR_HALL_SEASON_FMT), season_number);
    draw_text_2d(line, row.x + 28.0f, row.y + 20.0f, ui_text_unchecked(28.0f), TEXT_ALIGN_LEFT);
    if (e->user_club) {
        draw_text_2d(
            i18n_get(lang, STR_HALL_OWN_CLUB), row.x + 28.0f, row.y + 64.0f, ui_text_unchecked(24.0f), TEXT_ALIGN_LEFT
        );
    }

    ui_draw_star_2d(row.x + 230.0f, row.y + 42.0f, 17.0f);
    draw_text_2d_fit(e->club_name, row.x + 264.0f, row.y + 20.0f, 520.0f, ui_text_unchecked(46.0f), TEXT_ALIGN_LEFT);

    snprintf(line, sizeof(line), i18n_get(lang, STR_HALL_FINAL_FMT), e->final_wins, e->final_losses, e->runner_up_name);
    draw_text_2d_fit(line, row.x + 820.0f, row.y + 16.0f, 560.0f, ui_text_unchecked(28.0f), TEXT_ALIGN_LEFT);
    if (e->best_player[0] != '\0') {
        snprintf(
            line, sizeof(line), i18n_get(lang, STR_HALL_BEST_FMT), e->best_player, e->best_kunnarit, e->best_lyodyt,
            e->best_tuodut
        );
        draw_text_2d_fit(line, row.x + 820.0f, row.y + 62.0f, 560.0f, ui_text_unchecked(28.0f), TEXT_ALIGN_LEFT);
    }
}

void draw_season_champions(
    const SeasonChampionsState* state, const PointerState* pointer, const ScreenGeometry* screen, Language lang
)
{
    draw_text_2d(
        i18n_get(lang, STR_SEASON_CHAMPIONS), VIRTUAL_WIDTH * 0.5f, 60.0f, ui_text_unchecked(68.0f), TEXT_ALIGN_CENTER
    );

    const UiRect vp = champions_viewport();
    if (state->load_failed || state->hall.count <= 0) {
        draw_text_block_2d(
            i18n_get(lang, state->load_failed ? STR_HALL_LOAD_FAILED : STR_HALL_EMPTY), vp.x + 200.0f, vp.y + 120.0f,
            vp.w - 400.0f, ui_text_unchecked(34.0f), 50.0f
        );
        return;
    }

    const float content_h = champions_content_height(state);
    const float scrollbar = (ui_scroll_max_offset(content_h, vp.h) > 0.0f) ? 30.0f : 0.0f;
    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    for (int shown = 0; shown < state->hall.count; shown++) {
        // Newest first: the last row recorded leads the page.
        const int index = state->hall.count - 1 - shown;
        const UiRect row = {
            vp.x, vp.y - state->scroll.scroll_y + (float)shown * (CHAMPIONS_ROW_HEIGHT + CHAMPIONS_ROW_GAP),
            vp.w - scrollbar, CHAMPIONS_ROW_HEIGHT
        };
        if (row.y + row.h < vp.y || row.y > vp.y + vp.h) continue;
        draw_champions_row(&state->hall.entries[index], index + 1, row, lang);
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, content_h, 18.0f, &state->scroll, pointer);
}

void season_champions_enshrine(const Season* season)
{
    char path[PATH_MAX];
    if (season == NULL || platform_get_hall_of_fame_path(path, sizeof(path)) != 0) return;
    HallOfFame hall;
    if (hall_of_fame_load(&hall, path) != 0) return; // never overwrite a Hall that could not be read
    if (!hall_of_fame_record(&hall, season)) return;
    if (platform_ensure_save_dir() != 0) return;
    if (hall_of_fame_save(&hall, path) == 0) platform_commit_file(path, path);
}
