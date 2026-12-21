#include "team_scout.h"

#include <stdio.h>
#include "season.h"
#include "ui_draw.h"

#define SCOUT_LINE 36.0f
#define SCOUT_ACROSS_LEAST 600.0f
#define SCOUT_ITEMS 4

static int scout_columns(float w)
{
    return w >= SCOUT_ACROSS_LEAST ? 2 : 1;
}

float team_scout_height(float w)
{
    return ui_grid_height(SCOUT_ITEMS, scout_columns(w), SCOUT_LINE, 0.0f);
}

static void draw_scout_rating(UiRect r, StringId label, float value, int is_power, UiTextSize size, Language lang)
{
    const UiCut named = ui_cut_left(r, 84.0f, 8.0f);
    ui_draw_words_left(i18n_get(lang, label), named.strip.x, r.y + 0.5f * r.h, named.strip.w, size, 0);
    ui_draw_rating(named.rest, value, 1, is_power, size, 0);
}

static void
draw_scout_player(UiRect r, StringId format, const PlayerData* player, int value, UiTextSize size, Language lang)
{
    char line[96];
    snprintf(line, sizeof(line), i18n_get(lang, format), player->name, value);
    ui_draw_words_left(line, r.x, r.y + 0.5f * r.h, r.w, size, 0);
}

void draw_team_scout(UiRect r, const TeamData* team, const UiMetrics* metrics, Language lang)
{
    if (!team || !team->players || team->num_players <= 0 || r.h <= 0.0f) return;
    const int cols = scout_columns(r.w);
    const int ratings_rows = (2 + cols - 1) / cols;
    const float ratings_h = ui_grid_height(ratings_rows, 1, SCOUT_LINE, 0.0f);
    if (r.h + 1.0f < ratings_h) return;
    const int show_leaders = r.h + 1.0f >= team_scout_height(r.w);

    float avg_speed = 0.0f;
    float avg_power = 0.0f;
    season_team_stat_averages(team, &avg_speed, &avg_power);
    const PlayerData* fastest = &team->players[0];
    const PlayerData* strongest = &team->players[0];
    for (int i = 1; i < team->num_players; i++) {
        if (team->players[i].speed > fastest->speed) fastest = &team->players[i];
        if (team->players[i].power > strongest->power) strongest = &team->players[i];
    }

    const UiTextSize size = ui_text(metrics, UI_TEXT_CAPTION);
    UiRect item[SCOUT_ITEMS];
    for (int i = 0; i < SCOUT_ITEMS; i++)
        item[i] = ui_grid_cell(r, cols, SCOUT_LINE, 24.0f, 0.0f, i);
    draw_scout_rating(item[0], STR_COL_SPEED, avg_speed, 0, size, lang);
    draw_scout_rating(item[1], STR_COL_POWER, avg_power, 1, size, lang);
    if (show_leaders) {
        draw_scout_player(item[2], STR_UI_SCOUT_FASTEST_FMT, fastest, fastest->speed, size, lang);
        draw_scout_player(item[3], STR_UI_SCOUT_STRONGEST_FMT, strongest, strongest->power, size, lang);
    }
}
