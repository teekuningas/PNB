#include "result_card.h"

#include <stdio.h>
#include <string.h>
#include "font.h"
#include "render.h"
#include "text_layout.h"
#include "ui_draw.h"

#define CARD_PAD 18.0f
#define CARD_STEP 8.0f
#define CARD_PHASE_LINE 38.0f
#define CARD_PHASE_GAP 24.0f

static void phase_line(const ResultPhases* phases, int kind, Language lang, char* out, size_t size)
{
    snprintf(
        out, size, i18n_get(lang, STR_PHASE_SCORE_FMT), match_phase_name((MatchPhaseKind)kind, lang),
        phases->phase_runs[kind][0], phases->phase_runs[kind][1]
    );
}

// Side by side the phases keep the card low and what it reports on in view, so they stand so wherever each is read
// whole in its share of the breadth; else one under another.
static int phase_columns(const UiFrame* ui, const ResultPhases* phases, int count, Language lang)
{
    const UiTextSize body = ui_text(&ui->metrics, UI_TEXT_BODY);
    const UiTextSize least = ui_text_fitted(body, ui_text_least(body, 16.0f));
    const UiRect inner = ui_inset(ui_result_card_rect(ui, 0.0f), CARD_PAD);
    const float share = ui_grid_cell(inner, count, CARD_PHASE_LINE, CARD_PHASE_GAP, 0.0f, 0).w;
    for (int i = 0; i < count; i++) {
        char line[256];
        phase_line(phases, (int)phases->first + i, lang, line, sizeof(line));
        if (get_text_width_2d(line, (unsigned int)strlen(line), least) > share) return 1;
    }
    return count;
}

ResultCardLayout result_card_layout(const UiFrame* ui, const ResultPhases* phases, Language lang)
{
    const float title = ui_text(&ui->metrics, UI_TEXT_TITLE).units;
    const float heading = ui_text(&ui->metrics, UI_TEXT_HEADING).units;
    const int count = (int)phases->last - (int)phases->first + 1;
    const int columns = phase_columns(ui, phases, count, lang);
    const float phases_h = CARD_PHASE_LINE * (float)(count / columns);
    ResultCardLayout at = {
        .card = ui_result_card_rect(ui, 2.0f * CARD_PAD + title + CARD_STEP + heading + 2.0f * CARD_STEP + phases_h),
    };
    const UiCut top = ui_cut_top(ui_inset(at.card, CARD_PAD), title, CARD_STEP);
    const UiCut matchup = ui_cut_top(top.rest, heading, 2.0f * CARD_STEP);
    at.headline = top.strip;
    at.matchup = matchup.strip;
    at.phase_size = ui_text(&ui->metrics, UI_TEXT_BODY);
    for (int i = 0; i < count; i++) {
        at.phase[i] = ui_grid_cell(matchup.rest, columns, CARD_PHASE_LINE, CARD_PHASE_GAP, 0.0f, i);
        char line[256];
        phase_line(phases, (int)phases->first + i, lang, line, sizeof(line));
        at.phase_size = ui_words_size(line, at.phase[i].w, at.phase_size);
    }
    return at;
}

static void draw_line(UiRect r, const char* text, UiTextSize size)
{
    ui_draw_words_fitted(text, r.x + 0.5f * r.w, r.y + 0.5f * r.h, r.w, size, 0.0f, 0.0f, 0.0f, 1.0f);
}

void draw_result_card(
    const UiFrame* ui, const char* headline, const MatchTeams* teams, const ResultPhases* phases, Language lang
)
{
    const ResultCardLayout at = result_card_layout(ui, phases, lang);
    ui_draw_translucent_panel(at.card);
    draw_line(at.headline, headline, ui_text(&ui->metrics, UI_TEXT_TITLE));

    char names[2][96];
    char line[256];
    for (int side = 0; side < 2; side++)
        format_team_label(teams, side, lang, names[side], sizeof(names[side]));
    snprintf(line, sizeof(line), i18n_get(lang, STR_GAME_OVER_MATCHUP_FMT), names[0], names[1]);
    draw_line(at.matchup, line, ui_text(&ui->metrics, UI_TEXT_HEADING));

    const UiRect runs = at.matchup;
    render_draw_rect_2d(
        runs.x + 0.1f * runs.w, runs.y + runs.h + CARD_STEP, 0.8f * runs.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.22f
    );
    for (int i = 0; i <= (int)phases->last - (int)phases->first; i++) {
        phase_line(phases, (int)phases->first + i, lang, line, sizeof(line));
        draw_line(at.phase[i], line, at.phase_size);
    }
}
