#include "season_ceremony_menu.h"
#include "camera_reels.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "mat4.h"
#include "field_layout.h"
#include "i18n.h"
#include "menu_helpers.h"
#include "player_renderer.h"
#include "render.h"
#include "ui_draw.h"
#include "ui_layout.h"

#define CEREMONY_TICK_SECONDS 0.02f
#define CREDITS_SIZE 34.0f
#define CREDITS_RIBBON_HEIGHT 64.0f
#define CREDITS_PIXELS_PER_SECOND 200.0f

static UiRect ceremony_continue_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 420.0f) * 0.5f, 888.0f, 420.0f, 68.0f};
}

void enter_season_ceremony(SeasonCeremonyState* state)
{
    state->ticks = 0;
}

// One control, Continue, back to the season; Back goes there too.
ScreenResult update_season_ceremony(SeasonCeremonyState* state, const KeyStates* keyStates, const PointerState* pointer)
{
    state->ticks++;

    const UiFocusItem items[1] = {{ceremony_continue_rect(), 1}};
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

// The final's deciding game: the ceremony keeps its sides, so each club wears the kit it won or lost in and the
// runners-up stand in the dugout they walked to as it ended.
static const SeasonMatch* deciding_final_game(const Season* season)
{
    const PlayoffSeries* final = &season->series[SEASON_SERIES_FINAL];
    if (!final->active || final->num_games <= 0 || final->num_games > SEASON_MAX_SERIES_GAMES) return NULL;
    return &final->games[final->num_games - 1];
}

// The champions in their voittorinki round the trophy on home plate, and the runners-up in their own dugout.
static void draw_ceremony_3d(const Season* season, Stadium* stadium, int ticks)
{
    const SeasonMatch* game = deciding_final_game(season);
    const int home = (game != NULL) ? game->club_a : season->gold_club;
    const int away = (game != NULL) ? game->club_b : season->silver_club;
    const int champions_side = (home == season->gold_club) ? 0 : 1;

    stadium_draw_trophy(stadium, 0.0f, 0.0f, STADIUM_TROPHY_ARRIVAL_SECONDS);
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const int joker = slot >= PLAYERS_IN_TEAM;
        const Vector3D at = field_voittorinki_offset(slot);
        const RenderTexture kit =
            player_renderer_get_team_texture(season->clubs, season->num_clubs, home, away, champions_side, joker);
        player_renderer_draw_celebrating(kit, slot, ticks, at.x, at.z, -at.x, -at.z);
    }

    const int has_runners_up = (season->silver_club >= 0 && season->silver_club < season->num_clubs);
    if (!has_runners_up || (champions_side == 0 ? away : home) != season->silver_club) return;
    const int runners_up_side = 1 - champions_side;
    const float bench_x = (runners_up_side == 0) ? -ARENA_BENCH_X : ARENA_BENCH_X;
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const Vector3D offset = field_dugout_offset(slot);
        const float x = bench_x + offset.x;
        const float z = ARENA_BENCH_Z + offset.z;
        const RenderTexture kit = player_renderer_get_team_texture(
            season->clubs, season->num_clubs, home, away, runners_up_side, slot >= PLAYERS_IN_TEAM
        );
        player_renderer_draw_standing(kit, x, z, -x, -z);
    }
}

// The credits roll right to left along the very bottom of the screen, from the ceremony's clock at the moment drawn,
// so they move as smoothly as the screen can show; each pass begins once the last has left.
static void draw_credits_ribbon(float seconds, const RenderState* rs)
{
    const float aspect =
        render_clamp_aspect(rs->framebuffer_width, rs->framebuffer_height, MIN_ASPECT_RATIO, PERSPECTIVE_ASPECT_RATIO);
    float top_y = 0.0f;
    float bottom_y = (float)VIRTUAL_HEIGHT;
    render_compute_2d_bounds((float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, aspect, &top_y, &bottom_y);

    const char* credits = i18n_get(STR_SEASON_CREDITS);
    const float width = get_text_width_2d(credits, (unsigned int)strlen(credits), CREDITS_SIZE);
    const float pass = (float)VIRTUAL_WIDTH + width;
    const float x = (float)VIRTUAL_WIDTH - fmodf(seconds * CREDITS_PIXELS_PER_SECOND, pass);
    const float y = bottom_y - CREDITS_RIBBON_HEIGHT;
    ui_draw_translucent_panel((UiRect){0.0f, y, (float)VIRTUAL_WIDTH, CREDITS_RIBBON_HEIGHT});
    draw_text_2d(credits, x, y + 12.0f, CREDITS_SIZE, TEXT_ALIGN_LEFT);
}

void draw_season_ceremony(
    const SeasonCeremonyState* state, const Season* season, Stadium* stadium, double alpha, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
)
{
    const int has_champion = (season->gold_club >= 0 && season->gold_club < season->num_clubs);
    const float seconds = ((float)state->ticks + (float)alpha) * CEREMONY_TICK_SECONDS;

    // The whole ground on its feet, cheering whoever the champions are, round after round as the soundscape claps.
    CrowdMood mood;
    crowd_mood_init(&mood);
    mood.clock_seconds = seconds;
    mood.applause = crowd_applause_of_celebration(state->ticks, 0.0f);
    int champion_wins = 0;
    int runner_up_wins = 0;
    final_series_wins(season, &champion_wins, &runner_up_wins);
    StadiumBackdropParams backdrop = {
        .sky_time = seconds,
        .scoreboard = stadium_scoreboard_for_matchup(
            season->clubs, season->num_clubs, season->gold_club, season->silver_club, champion_wins, runner_up_wins,
            i18n_get_language()
        ),
        .mood = mood,
    };
    const CameraPose view = camera_reel_pose(&CAMERA_REEL_CEREMONY, seconds);
    backdrop.eye = view.eye;
    backdrop.target = view.target;
    const int has_stadium = has_champion && stadium_draw_backdrop(stadium, &backdrop, rs);
    if (has_stadium) {
        draw_ceremony_3d(season, stadium, state->ticks);
    }

    begin_2d_render(rs);
    if (!has_stadium) {
        draw_menu_layout_2d(rm);
    }

    const float center_x = (float)VIRTUAL_WIDTH * 0.5f;
    const UiRect title_card = {center_x - 520.0f, 30.0f, 1040.0f, 214.0f};
    ui_draw_translucent_panel(title_card);
    draw_text_2d(i18n_get(STR_SEASON_CEREMONY_TITLE), center_x, 52.0f, 40.0f, TEXT_ALIGN_CENTER);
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
        draw_credits_ribbon(seconds, rs);
    }

    ui_draw_button(ceremony_continue_rect(), i18n_get(STR_CONTINUE), 36.0f, UI_BTN_PRIMARY, 1, 1, pointer);
}
