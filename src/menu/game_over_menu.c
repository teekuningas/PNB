#include "game_over_menu.h"
#include <stdio.h>
#include "match_labels.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "render.h"
#include "tick_outputs.h"
#include "game_record.h"
#include "i18n.h"
#include "key_states.h"
#include "team_data.h"
#include "ui_layout.h"

static UiRect game_over_continue_rect(const UiFrame* ui)
{
    return ui_result_action_rect(ui, 888.0f / 1080.0f);
}

void game_over_format_headline(
    const GameConclusion* conclusion, const TeamData* teamData, int num_teams, Language lang, char* out, size_t out_size
)
{
    if (!out || out_size == 0) return;
    if (!conclusion) {
        out[0] = '\0';
        return;
    }

    int winner_slot = (conclusion->winner == 0 || conclusion->winner == 1) ? conclusion->winner : 0;
    const MatchTeams teams = {teamData, num_teams, {conclusion->team_ids[0], conclusion->team_ids[1]}};
    char label[96];
    format_team_label(&teams, winner_slot, lang, label, sizeof(label));
    snprintf(out, out_size, i18n_get(lang, STR_GAME_OVER_TEAM_WINS_FMT), label);
}

// One control, Continue: the router knows where the match was played from. Back reaches the router too, which
// has nowhere to go: a finished match cannot be unplayed.
ScreenResult update_game_over_menu(const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui)
{
    const UiFocusItem items[1] = {{game_over_continue_rect(ui), 1}};
    int focus = 0;
    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    return (ui_focus_chosen(items, 1, pointer, &nav, &focus) >= 0) ? SCREEN_DONE : SCREEN_STAY;
}

void draw_game_over_menu(
    const GameConclusion* conclusion, const TeamData* teamData, int num_teams, const PointerState* pointer,
    const UiFrame* ui, const ScreenGeometry* screen, Language lang
)
{
    int phase_runs[4][2];
    for (int phase = 0; phase < 4; phase++)
        for (int side = 0; side < 2; side++)
            phase_runs[phase][side] = game_record_completed_runs(&conclusion->record, phase, side);
    const MatchPhaseKind first =
        conclusion->standalone_contest ? MATCH_PHASE_HOMERUN_CONTEST : MATCH_PHASE_FIRST_PERIOD;
    const MatchPhaseKind last = match_phase_last_played(conclusion->final_period, conclusion->standalone_contest);

    begin_2d_render(screen);

    char buffer[160];
    const UiMetrics* m = &ui->metrics;
    // A low card along the top, as over the champions' ceremony, so the winners' ring stays in view beneath it: the
    // phases in one row where the card is broad, one under another where it is not.
    const float rows = (float)(last - first + 1);
    const int broad = ui_result_card_rect(ui, 30.0f, 0.0f).w >= 1000.0f;
    const UiRect card = ui_result_card_rect(ui, 30.0f, broad ? 268.0f : 214.0f + rows * 42.0f);
    const float center_x = card.x + 0.5f * card.w;
    const float max_line_w = card.w - 48.0f;
    ui_draw_translucent_panel(card);

    game_over_format_headline(conclusion, teamData, num_teams, lang, buffer, sizeof(buffer));
    draw_text_2d_fit(
        buffer, center_x, card.y + 20.0f, max_line_w, ui_text_size(m, UI_TEXT_TITLE, 64.0f), TEXT_ALIGN_CENTER
    );

    const MatchTeams teams = {teamData, num_teams, {conclusion->team_ids[0], conclusion->team_ids[1]}};
    char label0[96];
    char label1[96];
    format_team_label(&teams, 0, lang, label0, sizeof(label0));
    format_team_label(&teams, 1, lang, label1, sizeof(label1));
    snprintf(buffer, sizeof(buffer), i18n_get(lang, STR_GAME_OVER_MATCHUP_FMT), label0, label1);
    draw_text_2d_fit(
        buffer, center_x, card.y + 110.0f, max_line_w, ui_text_size(m, UI_TEXT_HEADING, 40.0f), TEXT_ALIGN_CENTER
    );

    render_draw_rect_2d(center_x - 0.386f * card.w, card.y + 174.0f, 0.772f * card.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.22f);

    const UiRect scores = {card.x + 24.0f, card.y + 196.0f, max_line_w, 0.0f};
    const UiTextSize score_text = ui_text_size(m, UI_TEXT_BODY, 36.0f);
    if (broad) {
        draw_phase_score_row(phase_runs, first, last, scores, score_text, lang);
    } else {
        draw_phase_score_lines(phase_runs, first, last, scores, 42.0f, score_text, lang);
    }

    ui_draw_button(
        game_over_continue_rect(ui), i18n_get(lang, STR_CONTINUE), ui_text_size(m, UI_TEXT_BODY, 42.0f), UI_BTN_PRIMARY,
        1, 1, pointer
    );
}
