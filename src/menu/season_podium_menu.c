#include "season_podium_menu.h"

#include <stdio.h>
#include "display.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "i18n.h"
#include "render.h"
#include "ui_layout.h"

static UiRect podium_continue_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 420.0f) * 0.5f, 888.0f, 420.0f, 68.0f};
}

void enter_season_podium(SeasonPodiumState* state)
{
    state->credits_x = (float)VIRTUAL_WIDTH;
}

// One control, Continue, back to the season; Back goes there too.
ScreenResult update_season_podium(SeasonPodiumState* state, const KeyStates* keyStates, const PointerState* pointer)
{
    state->credits_x -= 4.0f;
    if (state->credits_x < -4200.0f) state->credits_x = (float)VIRTUAL_WIDTH;

    const UiFocusItem items[1] = {{podium_continue_rect(), 1}};
    int focus = 0;
    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    return (ui_focus_chosen(items, 1, pointer, &nav, &focus) >= 0) ? SCREEN_DONE : SCREEN_STAY;
}

void draw_season_podium(const SeasonPodiumState* state, const Season* season, const PointerState* pointer)
{
    draw_text_2d(i18n_get(STR_SEASON_PODIUM_TITLE), VIRTUAL_WIDTH * 0.5f, 64.0f, 72.0f, TEXT_ALIGN_CENTER);

    // Gold / Silver / Bronze podium cards
    const int medal_clubs[3] = {season->silver_club, season->gold_club, season->bronze_club};
    const StringId medal_titles[3] = {STR_SEASON_SILVER, STR_SEASON_GOLD, STR_SEASON_BRONZE};
    const float medal_y[3] = {246.0f, 186.0f, 276.0f};
    const float medal_h[3] = {294.0f, 354.0f, 264.0f};
    const float medal_rgb[3][3] = {{0.76f, 0.79f, 0.82f}, {0.95f, 0.78f, 0.20f}, {0.80f, 0.52f, 0.28f}};

    for (int i = 0; i < 3; i++) {
        if (medal_clubs[i] < 0 || medal_clubs[i] >= season->num_clubs) continue;
        UiRect r = {160.0f + (float)i * 548.0f, medal_y[i], 504.0f, medal_h[i]};
        ui_draw_panel(r);
        render_draw_rect_2d(
            r.x + 4.0f, r.y + 4.0f, r.w - 8.0f, 52.0f, medal_rgb[i][0], medal_rgb[i][1], medal_rgb[i][2], 0.92f
        );
        draw_text_2d(i18n_get(medal_titles[i]), r.x + r.w * 0.5f, r.y + 14.0f, 32.0f, TEXT_ALIGN_CENTER);

        const TeamData* club = &season->clubs[medal_clubs[i]];
        ui_draw_kit_swatch((UiRect){r.x + r.w * 0.5f - 32.0f, r.y + 84.0f, 64.0f, 84.0f}, &club->kit);
        draw_text_2d_fit(club->name, r.x + r.w * 0.5f, r.y + 190.0f, r.w - 48.0f, 40.0f, TEXT_ALIGN_CENTER);
    }

    // Season individual awards (Lyöjäkuningas & Etenijäkuningas)
    SeasonLeaderboardEntry top_bat[1];
    SeasonLeaderboardEntry top_run[1];
    int has_bat = season_get_top_batters(season, top_bat, 1);
    int has_run = season_get_top_runners(season, top_run, 1);

    UiRect aw_l = {160.0f, 578.0f, 780.0f, 168.0f};
    UiRect aw_r = {980.0f, 578.0f, 780.0f, 168.0f};
    ui_draw_panel(aw_l);
    ui_draw_panel(aw_r);

    draw_text_2d(i18n_get(STR_SEASON_AWARD_BATTER), aw_l.x + 28.0f, aw_l.y + 20.0f, 30.0f, TEXT_ALIGN_LEFT);
    if (has_bat) {
        const TeamData* c = &season->clubs[top_bat[0].club_index];
        char line[96];
        snprintf(
            line, sizeof(line), "%s (%s)  ·  %d+%d = %d", c->players[top_bat[0].player_index].name, c->name,
            top_bat[0].kunnarit, top_bat[0].tavalliset, top_bat[0].kunnarit + top_bat[0].tavalliset
        );
        ui_draw_kit_swatch((UiRect){aw_l.x + 28.0f, aw_l.y + 78.0f, 32.0f, 48.0f}, &c->kit);
        draw_text_2d_fit(line, aw_l.x + 76.0f, aw_l.y + 84.0f, aw_l.w - 104.0f, 34.0f, TEXT_ALIGN_LEFT);
    }

    draw_text_2d(i18n_get(STR_SEASON_AWARD_RUNNER), aw_r.x + 28.0f, aw_r.y + 20.0f, 30.0f, TEXT_ALIGN_LEFT);
    if (has_run) {
        const TeamData* c = &season->clubs[top_run[0].club_index];
        char line[96];
        snprintf(
            line, sizeof(line), "%s (%s)  ·  %d", c->players[top_run[0].player_index].name, c->name, top_run[0].tuodut
        );
        ui_draw_kit_swatch((UiRect){aw_r.x + 28.0f, aw_r.y + 78.0f, 32.0f, 48.0f}, &c->kit);
        draw_text_2d_fit(line, aw_r.x + 76.0f, aw_r.y + 84.0f, aw_r.w - 104.0f, 34.0f, TEXT_ALIGN_LEFT);
    }

    // Classic scrolling credits ribbon when the user won Gold!
    if (season->gold_club == season->user_club) {
        draw_text_2d(i18n_get(STR_SEASON_CREDITS), state->credits_x, 792.0f, 34.0f, TEXT_ALIGN_LEFT);
    }

    ui_draw_button(podium_continue_rect(), i18n_get(STR_CONTINUE), 36.0f, UI_BTN_PRIMARY, 1, 1, pointer);
}
