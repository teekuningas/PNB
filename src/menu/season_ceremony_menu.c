#include "season_ceremony_menu.h"
#include "camera_reels.h"
#include "game_record.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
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
#define CREDITS_RIBBON_HEIGHT 52.0f
#define CREDITS_PIXELS_PER_SECOND 200.0f

// The credits roll beneath the ceremony when the champions are the user's own club.
static int credits_roll(const Season* season)
{
    return season->gold_club >= 0 && season->gold_club < season->num_clubs && season->gold_club == season->user_club;
}

// The way on, in its own corner, above the credits while they roll.
static UiRect ceremony_way_on_rect(const Season* season, const UiFrame* ui)
{
    UiRect way_on = ui_way_on_rect(ui);
    if (credits_roll(season)) way_on.y -= CREDITS_RIBBON_HEIGHT;
    return way_on;
}

void enter_season_ceremony(SeasonCeremonyState* state)
{
    *state = (SeasonCeremonyState){0};
    crowd_mood_init(&state->crowd);
}

// Keep the deciding fixture's home/away sides, even when the series used another order.
static const SeasonMatch* deciding_final_game(const Season* season)
{
    const PlayoffSeries* final = &season->series[SEASON_SERIES_FINAL];
    if (!final->active || final->num_games <= 0 || final->num_games > SEASON_MAX_SERIES_GAMES) return NULL;
    const SeasonMatch* game = &final->games[final->num_games - 1];
    return game->played && (game->winner == 0 || game->winner == 1) ? game : NULL;
}

// One control, Continue, back to the season; Back goes there too.
ScreenResult update_season_ceremony(
    SeasonCeremonyState* state, const Season* season, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui
)
{
    state->ticks++;
    const SeasonMatch* game = deciding_final_game(season);
    if (game != NULL) {
        const CrowdMoodInput in = {
            .winner_bias = game->winner == 0 ? 1.0f : -1.0f,
            .celebration_ticks = state->celebration_start_tick + state->ticks,
        };
        crowd_mood_after_tick(&state->crowd, &in);
    }

    const UiFocusItem items[1] = {{ceremony_way_on_rect(season, ui), 1}};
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

// The champions in their voittorinki round the trophy on home plate, and the runners-up in their own dugout.
static void draw_ceremony_3d(const Season* season, const SeasonMatch* game, Stadium* stadium, int ticks)
{
    const int home = game->club_a;
    const int away = game->club_b;
    const int champions_side = game->winner;

    stadium_draw_trophy(stadium, 0.0f, 0.0f, STADIUM_TROPHY_ARRIVAL_SECONDS);
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const RecordPlayerRole role = game_record_final_role(&game->record, champions_side, slot);
        const Vector3D at = field_voittorinki_offset(slot);
        const RenderTexture kit = player_renderer_get_team_texture(
            season->clubs, season->num_clubs, home, away, champions_side, role == RECORD_ROLE_JOKER
        );
        const BodyDress dress = role == RECORD_ROLE_FIELDING ? BODY_DRESS_GLOVE : BODY_DRESS_BARE;
        player_renderer_draw_celebrating(
            kit, dress, team_player_id(champions_side, slot), ticks, at.x, at.z, -at.x, -at.z
        );
    }

    const int has_runners_up = (season->silver_club >= 0 && season->silver_club < season->num_clubs);
    if (!has_runners_up || (champions_side == 0 ? away : home) != season->silver_club) return;
    const int runners_up_side = 1 - champions_side;
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const RecordPlayerRole role = game_record_final_role(&game->record, runners_up_side, slot);
        const RenderTexture kit = player_renderer_get_team_texture(
            season->clubs, season->num_clubs, home, away, runners_up_side, role == RECORD_ROLE_JOKER
        );
        const BodyDress dress = role == RECORD_ROLE_FIELDING ? BODY_DRESS_GLOVE : BODY_DRESS_BARE;
        player_renderer_draw_in_dugout(kit, dress, runners_up_side, slot);
    }
}

// The credits roll right to left along the very bottom of the screen, from the ceremony's clock at the moment drawn,
// so they move as smoothly as the screen can show; each pass begins once the last has left.
static void draw_credits_ribbon(float seconds, const UiFrame* ui, Language lang)
{
    const char* credits = i18n_get(lang, STR_SEASON_CREDITS);
    const UiTextSize size = ui_text(&ui->metrics, UI_TEXT_LABEL);
    const float width = get_text_width_2d(credits, (unsigned int)strlen(credits), size);
    const UiRect all = ui->rect;
    const float pass = all.w + width;
    const float x = all.x + all.w - fmodf(seconds * CREDITS_PIXELS_PER_SECOND, pass);
    const float y = ui->safe.y + ui->safe.h - CREDITS_RIBBON_HEIGHT;
    ui_draw_translucent_panel((UiRect){all.x, y, all.w, all.y + all.h - y});
    draw_text_2d(credits, x, y + 0.5f * (CREDITS_RIBBON_HEIGHT - size.units), size, TEXT_ALIGN_LEFT);
}

// Champions of Finland, their name large, and silver and bronze quietly beneath: whichever this season awarded.
static void draw_champions_card(const Season* season, const UiFrame* ui, Language lang)
{
    const UiTextSize heading = ui_text(&ui->metrics, UI_TEXT_HEADING);
    const UiTextSize title = ui_text(&ui->metrics, UI_TEXT_TITLE);
    const UiTextSize caption = ui_text(&ui->metrics, UI_TEXT_CAPTION);
    const float pad = 18.0f;
    const float step = 8.0f;
    const UiRect card = ui_result_card_rect(ui, 2.0f * pad + heading.units + title.units + caption.units + 2.0f * step);
    ui_draw_translucent_panel(card);

    char medals[192] = "";
    const int has_silver = (season->silver_club >= 0 && season->silver_club < season->num_clubs);
    const int has_bronze = (season->bronze_club >= 0 && season->bronze_club < season->num_clubs);
    if (has_silver && has_bronze) {
        snprintf(
            medals, sizeof(medals), "%s  %s      %s  %s", i18n_get(lang, STR_SEASON_SILVER),
            season->clubs[season->silver_club].name, i18n_get(lang, STR_SEASON_BRONZE),
            season->clubs[season->bronze_club].name
        );
    } else if (has_silver) {
        snprintf(
            medals, sizeof(medals), "%s  %s", i18n_get(lang, STR_SEASON_SILVER), season->clubs[season->silver_club].name
        );
    }
    const int has_champion = (season->gold_club >= 0 && season->gold_club < season->num_clubs);
    const char* lines[3] = {
        i18n_get(lang, STR_SEASON_CEREMONY_TITLE), has_champion ? season->clubs[season->gold_club].name : "", medals
    };
    const UiTextSize sizes[3] = {heading, title, caption};
    UiRect rest = ui_inset(card, pad);
    for (int i = 0; i < 3; i++) {
        const UiCut line = ui_cut_top(rest, sizes[i].units, step);
        ui_draw_words_fitted(
            lines[i], line.strip.x + 0.5f * line.strip.w, line.strip.y + 0.5f * line.strip.h, line.strip.w, sizes[i],
            0.0f, 0.0f, 0.0f, 1.0f
        );
        rest = line.rest;
    }
}

void draw_season_ceremony(
    const SeasonCeremonyState* state, const Season* season, Stadium* stadium, double alpha, const PointerState* pointer,
    const UiFrame* ui, const ScreenGeometry* screen, Language lang, ResourceManager* rm
)
{
    const int has_champion = (season->gold_club >= 0 && season->gold_club < season->num_clubs);
    const float seconds = ((float)state->ticks + (float)alpha) * CEREMONY_TICK_SECONDS;
    const SeasonMatch* game = deciding_final_game(season);

    int champion_wins = 0;
    int runner_up_wins = 0;
    final_series_wins(season, &champion_wins, &runner_up_wins);
    StadiumBackdropParams backdrop = {
        .sky_time = seconds,
        .scoreboard = stadium_scoreboard_for_matchup(
            season->clubs, season->num_clubs, game != NULL ? game->club_a : season->gold_club,
            game != NULL ? game->club_b : season->silver_club,
            game != NULL && game->winner == 1 ? runner_up_wins : champion_wins,
            game != NULL && game->winner == 1 ? champion_wins : runner_up_wins, lang
        ),
        .mood = state->crowd,
    };
    const CameraPose view = camera_reel_pose(&CAMERA_REEL_CEREMONY, seconds);
    backdrop.eye = view.eye;
    backdrop.target = view.target;
    const int has_stadium = has_champion && game != NULL && stadium_draw_backdrop(stadium, &backdrop, screen);
    if (has_stadium) {
        draw_ceremony_3d(season, game, stadium, state->celebration_start_tick + state->ticks);
    }

    begin_2d_render(screen);
    if (!has_stadium) {
        draw_menu_layout_2d(rm, screen);
    }

    draw_champions_card(season, ui, lang);
    if (credits_roll(season)) draw_credits_ribbon(seconds, ui, lang);
    ui_draw_button(
        ceremony_way_on_rect(season, ui), i18n_get(lang, STR_CONTINUE), ui_text(&ui->metrics, UI_TEXT_BODY),
        UI_BTN_PRIMARY, 1, 1, pointer
    );
}
