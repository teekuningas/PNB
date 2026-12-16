#include "season_podium_menu.h"

#include <stdio.h>
#include "display.h"
#include "field_layout.h"
#include "i18n.h"
#include "menu_helpers.h"
#include "player_renderer.h"
#include "render.h"
#include "ui_draw.h"
#include "ui_layout.h"

#define CEREMONY_TICK_SECONDS 0.02f

static UiRect podium_continue_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 420.0f) * 0.5f, 888.0f, 420.0f, 68.0f};
}

void enter_season_podium(SeasonPodiumState* state)
{
    state->seconds = 0.0f;
    state->credits_x = (float)VIRTUAL_WIDTH;
}

// One control, Continue, back to the season; Back goes there too.
ScreenResult update_season_podium(SeasonPodiumState* state, const KeyStates* keyStates, const PointerState* pointer)
{
    state->seconds += CEREMONY_TICK_SECONDS;
    state->credits_x -= 4.0f;
    if (state->credits_x < -4200.0f) state->credits_x = (float)VIRTUAL_WIDTH;

    const UiFocusItem items[1] = {{podium_continue_rect(), 1}};
    int focus = 0;
    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    return (ui_focus_chosen(items, 1, pointer, &nav, &focus) >= 0) ? SCREEN_DONE : SCREEN_STAY;
}

// The final series the champions won, in games: what the scoreboard shows over the ceremony.
static void final_series_wins(const Season* season, int* champion_wins, int* runner_up_wins)
{
    *champion_wins = 0;
    *runner_up_wins = 0;
    for (int i = 0; i < SEASON_MAX_PLAYOFF_SERIES; i++) {
        const PlayoffSeries* s = &season->series[i];
        if (!s->active || s->winner_club != season->gold_club || s->loser_club != season->silver_club) continue;
        *champion_wins = (s->club_a == season->gold_club) ? s->wins_a : s->wins_b;
        *runner_up_wins = (s->club_a == season->gold_club) ? s->wins_b : s->wins_a;
    }
}

static void draw_ceremony_3d(const Season* season, Stadium* stadium)
{
    stadium_draw_trophy(stadium, 0.0f, 0.0f);
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const Vector3D at = field_voittorinki_offset(slot);
        const RenderTexture kit = player_renderer_get_team_texture(
            season->clubs, season->num_clubs, season->gold_club, season->silver_club, 0, slot >= PLAYERS_IN_TEAM
        );
        player_renderer_draw_standing(kit, at.x, at.z, -at.x, -at.z);
    }
}

void draw_season_podium(
    const SeasonPodiumState* state, const Season* season, Stadium* stadium, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
)
{
    const int has_champion = (season->gold_club >= 0 && season->gold_club < season->num_clubs);

    // The whole ground on its feet, for whoever the champions are.
    CrowdMood mood;
    crowd_mood_init(&mood);
    mood.clock_seconds = state->seconds;
    mood.excitement = 1.0f;
    mood.cheer_bias = 0.0f;
    int champion_wins = 0;
    int runner_up_wins = 0;
    final_series_wins(season, &champion_wins, &runner_up_wins);
    StadiumBackdropParams backdrop = {
        .sky_time = state->seconds,
        .scoreboard = stadium_scoreboard_for_matchup(
            season->clubs, season->num_clubs, season->gold_club, season->silver_club, champion_wins, runner_up_wins,
            i18n_get_language()
        ),
        .mood = mood,
    };
    stadium_layout_ceremony_view(state->seconds, &backdrop.eye, &backdrop.target);
    const int has_stadium = has_champion && stadium_draw_backdrop(stadium, &backdrop, rs);
    if (has_stadium) {
        draw_ceremony_3d(season, stadium);
    }

    begin_2d_render(rs);
    if (!has_stadium) {
        draw_menu_layout_2d(rm);
    }

    const float center_x = (float)VIRTUAL_WIDTH * 0.5f;
    const UiRect title_card = {center_x - 520.0f, 30.0f, 1040.0f, 214.0f};
    ui_draw_translucent_panel(title_card);
    draw_text_2d(i18n_get(STR_SEASON_PODIUM_TITLE), center_x, 52.0f, 40.0f, TEXT_ALIGN_CENTER);
    if (has_champion) {
        const TeamData* champion = &season->clubs[season->gold_club];
        draw_text_2d_fit(champion->name, center_x, 100.0f, title_card.w - 80.0f, 76.0f, TEXT_ALIGN_CENTER);
    }

    // Silver and bronze, quietly, beneath the champions' name: whichever this season awarded.
    char medals[192] = "";
    const int has_silver = (season->silver_club >= 0 && season->silver_club < season->num_clubs);
    const int has_bronze = (season->bronze_club >= 0 && season->bronze_club < season->num_clubs);
    if (has_silver && has_bronze) {
        snprintf(
            medals, sizeof(medals), "%s  %s      %s  %s", i18n_get(STR_SEASON_SILVER),
            season->clubs[season->silver_club].name, i18n_get(STR_SEASON_BRONZE),
            season->clubs[season->bronze_club].name
        );
    } else if (has_silver) {
        snprintf(
            medals, sizeof(medals), "%s  %s", i18n_get(STR_SEASON_SILVER), season->clubs[season->silver_club].name
        );
    }
    draw_text_2d_fit(medals, center_x, 196.0f, title_card.w - 80.0f, 28.0f, TEXT_ALIGN_CENTER);

    // The credits roll beneath the ceremony when the champions are the user's own club.
    if (has_champion && season->gold_club == season->user_club) {
        ui_draw_translucent_panel((UiRect){0.0f, 792.0f, (float)VIRTUAL_WIDTH, 64.0f});
        draw_text_2d(i18n_get(STR_SEASON_CREDITS), state->credits_x, 804.0f, 34.0f, TEXT_ALIGN_LEFT);
    }

    ui_draw_button(podium_continue_rect(), i18n_get(STR_CONTINUE), 36.0f, UI_BTN_PRIMARY, 1, 1, pointer);
}
