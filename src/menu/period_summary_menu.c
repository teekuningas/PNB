#include "period_summary_menu.h"
#include "game_record.h"
#include <stdio.h>
#include "match_labels.h"
#include "menu_helpers.h"
#include "referee.h"
#include "ui_draw.h"
#include "i18n.h"
#include "render.h"
#include "ui_layout.h"

UiRect period_summary_action_rect(const UiFrame* ui)
{
    return ui_result_action_rect(ui, 790.0f / 1080.0f);
}

void enter_period_summary(PeriodSummaryState* state, MatchFlow flow, const GameRulesState* rules)
{
    const Scoreboard* scoreboard = &rules->scoreboard;
    state->flow = flow;
    state->last_period = rules->record.phase_count > 0 ? rules->record.phases[rules->record.phase_count - 1].period : 0;
    state->standalone_contest = (scoreboard->mode == GAME_MODE_HOMERUN_CONTEST) ? 1 : 0;
    for (int i = 0; i < 2; i++) {
        state->team_ids[i] = scoreboard->teams[i].value - 1;
        for (int phase = MATCH_PHASE_FIRST_PERIOD; phase <= MATCH_PHASE_HOMERUN_CONTEST; phase++) {
            state->phase_runs[phase][i] = game_record_completed_runs(&rules->record, phase, i);
        }
    }
}

bool period_summary_during_break(PeriodSummaryState* state, const GameRulesState* rules)
{
    const Scoreboard* scoreboard = &rules->scoreboard;
    MatchFlow flow;
    switch (referee_predict_period_transition(scoreboard, &rules->record, NULL)) {
    case PERIOD_TRANSITION_INTER_PERIOD:
        flow = MATCH_FLOW_BETWEEN_PERIODS;
        break;
    case PERIOD_TRANSITION_SUPER_INNING:
        flow = MATCH_FLOW_SUPER_INNING;
        break;
    case PERIOD_TRANSITION_HOMERUN_CONTEST:
        flow = MATCH_FLOW_CONTEST_ROUND;
        break;
    default:
        return false;
    }

    enter_period_summary(state, flow, rules);
    // The result is decided; the referee closes this phase when the walk ends.
    const MatchPhaseKind phase = match_phase_of(scoreboard->period, 0, 0).kind;
    for (int side = 0; side < 2; side++) {
        state->phase_runs[phase][side] += game_record_current_runs(&rules->record, scoreboard, side);
    }
    return true;
}

// One control, Continue. Back reaches the router, which has nowhere to go: the period cannot be unplayed.
ScreenResult update_period_summary_menu(const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui)
{
    const UiFocusItem items[1] = {{period_summary_action_rect(ui), 1}};
    int focus = 0;
    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    return (ui_focus_chosen(items, 1, pointer, &nav, &focus) >= 0) ? SCREEN_DONE : SCREEN_STAY;
}

static void period_summary_title(const PeriodSummaryState* state, Language lang, char* out, size_t out_size)
{
    switch (state->flow) {
    case MATCH_FLOW_BETWEEN_PERIODS:
        snprintf(out, out_size, "%s", i18n_get(lang, STR_PERIOD_SUMMARY_P1_TITLE));
        return;
    case MATCH_FLOW_SUPER_INNING:
        snprintf(out, out_size, "%s", i18n_get(lang, STR_PERIOD_SUMMARY_SUPER_TITLE));
        return;
    case MATCH_FLOW_CONTEST_ROUND: {
        const int round = match_phase_of(state->last_period, 0, 0).contest_round;
        if (round > 0) {
            snprintf(out, out_size, i18n_get(lang, STR_PERIOD_SUMMARY_CONTEST_ROUND_TITLE_FMT), round + 1);
        } else {
            snprintf(out, out_size, "%s", i18n_get(lang, STR_PERIOD_SUMMARY_CONTEST_TITLE));
        }
        return;
    }
    default:
        out[0] = '\0';
        return;
    }
}

void draw_period_summary_menu(
    const PeriodSummaryState* state, const TeamData* team_data, int num_teams, StringId action,
    const PointerState* pointer, const UiFrame* ui, Language lang
)
{
    const MatchPhaseKind last = match_phase_of(state->last_period, 0, 0).kind;
    char buffer[160];
    const MatchPhaseKind first = state->standalone_contest ? MATCH_PHASE_HOMERUN_CONTEST : MATCH_PHASE_FIRST_PERIOD;
    const float rows = (float)(last - first + 1);
    const UiMetrics* m = &ui->metrics;
    const UiRect card = ui_result_card_rect(ui, 32.0f, 174.0f + rows * 42.0f);
    const float center_x = card.x + 0.5f * card.w;
    const float max_line_w = card.w - 48.0f;
    ui_draw_translucent_panel(card);

    period_summary_title(state, lang, buffer, sizeof(buffer));
    draw_text_2d_fit(
        buffer, center_x, card.y + 17.0f, max_line_w, ui_text_size(m, UI_TEXT_TITLE, 60.0f), TEXT_ALIGN_CENTER
    );

    const MatchTeams teams = {team_data, num_teams, {state->team_ids[0], state->team_ids[1]}};
    char label0[96];
    char label1[96];
    format_team_label(&teams, 0, lang, label0, sizeof(label0));
    format_team_label(&teams, 1, lang, label1, sizeof(label1));
    snprintf(buffer, sizeof(buffer), i18n_get(lang, STR_GAME_OVER_MATCHUP_FMT), label0, label1);
    draw_text_2d_fit(
        buffer, center_x, card.y + 87.0f, max_line_w, ui_text_size(m, UI_TEXT_HEADING, 42.0f), TEXT_ALIGN_CENTER
    );

    render_draw_rect_2d(center_x - 0.386f * card.w, card.y + 142.0f, 0.772f * card.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.22f);

    const UiRect lines = {card.x + 24.0f, card.y + 154.0f, max_line_w, rows * 42.0f};
    draw_phase_score_lines(state->phase_runs, first, last, lines, 42.0f, ui_text_size(m, UI_TEXT_BODY, 40.0f), lang);

    if (action != STR_COUNT) {
        ui_draw_button(
            period_summary_action_rect(ui), i18n_get(lang, action), ui_text_size(m, UI_TEXT_BODY, 42.0f),
            UI_BTN_PRIMARY, 1, 1, pointer
        );
    }
}
