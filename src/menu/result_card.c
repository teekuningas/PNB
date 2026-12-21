#include "result_card.h"

#include <stdio.h>
#include <string.h>
#include "render.h"
#include "ui_draw.h"

#define CARD_PAD 18.0f
#define CARD_STEP 8.0f
#define CARD_PHASE_LINE 38.0f
// A card this broad shows its phases side by side, so it stays low and what it reports on stays in view beneath it.
#define CARD_ACROSS_LEAST 1000.0f

static void phase_line(const ResultPhases* phases, int kind, Language lang, char* out, size_t size)
{
    snprintf(
        out, size, i18n_get(lang, STR_PHASE_SCORE_FMT), match_phase_name((MatchPhaseKind)kind, lang),
        phases->phase_runs[kind][0], phases->phase_runs[kind][1]
    );
}

static void draw_line(UiRect r, const char* text, UiTextSize size)
{
    ui_draw_words_fitted(text, r.x + 0.5f * r.w, r.y + 0.5f * r.h, r.w, size, 0.0f, 0.0f, 0.0f, 1.0f);
}

void draw_result_card(
    const UiFrame* ui, const char* headline, const MatchTeams* teams, const ResultPhases* phases, Language lang
)
{
    const UiTextSize title = ui_text(&ui->metrics, UI_TEXT_TITLE);
    const UiTextSize heading = ui_text(&ui->metrics, UI_TEXT_HEADING);
    const UiTextSize body = ui_text(&ui->metrics, UI_TEXT_BODY);
    const int count = (int)phases->last - (int)phases->first + 1;
    const int across = ui_result_card_rect(ui, 0.0f).w >= CARD_ACROSS_LEAST;
    const float phases_h = CARD_PHASE_LINE * (float)(across ? 1 : count);
    const float h = 2.0f * CARD_PAD + title.units + CARD_STEP + heading.units + 2.0f * CARD_STEP + phases_h;
    const UiRect card = ui_result_card_rect(ui, h);
    ui_draw_translucent_panel(card);

    const UiCut top = ui_cut_top(ui_inset(card, CARD_PAD), title.units, CARD_STEP);
    draw_line(top.strip, headline, title);

    char names[2][96];
    char line[256];
    for (int side = 0; side < 2; side++)
        format_team_label(teams, side, lang, names[side], sizeof(names[side]));
    snprintf(line, sizeof(line), i18n_get(lang, STR_GAME_OVER_MATCHUP_FMT), names[0], names[1]);
    const UiCut matchup = ui_cut_top(top.rest, heading.units, 2.0f * CARD_STEP);
    draw_line(matchup.strip, line, heading);

    const UiRect runs = matchup.rest;
    render_draw_rect_2d(runs.x + 0.1f * runs.w, runs.y - CARD_STEP, 0.8f * runs.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.22f);
    for (int i = 0; i < count; i++) {
        phase_line(phases, (int)phases->first + i, lang, line, sizeof(line));
        draw_line(ui_grid_cell(runs, across ? count : 1, CARD_PHASE_LINE, 24.0f, 0.0f, i), line, body);
    }
}
