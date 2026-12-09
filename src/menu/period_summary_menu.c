#include "period_summary_menu.h"
#include <stdio.h>
#include "display.h"
#include "i18n.h"
#include "input.h"
#include "match_labels.h"
#include "menu_helpers.h"
#include "render.h"
#include "ui_draw.h"
#include "ui_layout.h"

static UiRect period_summary_continue_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 440.0f) * 0.5f, 790.0f, 440.0f, 72.0f};
}

void init_period_summary_state(PeriodSummaryState* state, MenuMode entry_mode, const Scoreboard* scoreboard)
{
    state->entry_mode = entry_mode;
    state->period = scoreboard->period;
    state->standalone_contest = (scoreboard->mode == GAME_MODE_HOMERUN_CONTEST) ? 1 : 0;
    for (int i = 0; i < 2; i++) {
        state->team_ids[i] = scoreboard->teams[i].value - 1;
        state->period0_runs[i] = scoreboard->teams[i].period0_runs;
        state->period1_runs[i] = scoreboard->teams[i].period1_runs;
        state->period2_runs[i] = scoreboard->teams[i].period2_runs;
        state->period3_runs[i] = scoreboard->teams[i].period3_runs;
    }
}

MenuStage
update_period_summary_menu(const PeriodSummaryState* state, const KeyStates* keyStates, const PointerState* pointer)
{
    if (any_human_released(keyStates, KEY_2) ||
        ui_button_interact(period_summary_continue_rect(), pointer, 1).clicked) {
        if (state->entry_mode == MENU_ENTRY_HOMERUN_CONTEST) {
            return MENU_STAGE_HOMERUN_CONTEST_1;
        }
        return MENU_STAGE_BATTING_ORDER_1;
    }

    return MENU_STAGE_PERIOD_SUMMARY;
}

// The phase that has just been completed, whose score is the last line on the summary.
static MatchPhaseKind period_summary_last_completed(const PeriodSummaryState* state)
{
    switch (state->entry_mode) {
    case MENU_ENTRY_SUPER_INNING:
        return MATCH_PHASE_SECOND_PERIOD;
    case MENU_ENTRY_HOMERUN_CONTEST:
        // Before the first round the super inning was last; before a later round, the contest so far.
        return (match_phase_of(state->period, 0, 0).contest_round > 1) ? MATCH_PHASE_HOMERUN_CONTEST
                                                                       : MATCH_PHASE_SUPER_INNING;
    default:
        return MATCH_PHASE_FIRST_PERIOD;
    }
}

static void period_summary_title(const PeriodSummaryState* state, char* out, size_t out_size)
{
    switch (state->entry_mode) {
    case MENU_ENTRY_INTER_PERIOD:
        snprintf(out, out_size, "%s", i18n_get(STR_PERIOD_SUMMARY_P1_TITLE));
        return;
    case MENU_ENTRY_SUPER_INNING:
        snprintf(out, out_size, "%s", i18n_get(STR_PERIOD_SUMMARY_SUPER_TITLE));
        return;
    case MENU_ENTRY_HOMERUN_CONTEST: {
        int round = match_phase_of(state->period, 0, 0).contest_round;
        if (round > 1) {
            snprintf(out, out_size, i18n_get(STR_PERIOD_SUMMARY_CONTEST_ROUND_TITLE_FMT), round);
        } else {
            snprintf(out, out_size, "%s", i18n_get(STR_PERIOD_SUMMARY_CONTEST_TITLE));
        }
        return;
    }
    default:
        out[0] = '\0';
        return;
    }
}

void draw_period_summary_menu(
    const PeriodSummaryState* state, const TeamData* teamData, int num_teams, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    char buffer[160];
    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float max_line_w = VIRTUAL_WIDTH - 240.0f;
    const Language lang = i18n_get_language();

    ui_draw_panel((UiRect){260.0f, 130.0f, 1400.0f, 610.0f});

    period_summary_title(state, buffer, sizeof(buffer));
    draw_text_2d_fit(buffer, center_x, 180.0f, max_line_w, 60.0f, TEXT_ALIGN_CENTER);

    const MatchTeams teams = {teamData, num_teams, {state->team_ids[0], state->team_ids[1]}};
    char label0[96];
    char label1[96];
    format_team_label(&teams, 0, lang, label0, sizeof(label0));
    format_team_label(&teams, 1, lang, label1, sizeof(label1));
    snprintf(buffer, sizeof(buffer), i18n_get(STR_GAME_OVER_MATCHUP_FMT), label0, label1);
    draw_text_2d_fit(buffer, center_x, 296.0f, max_line_w, 42.0f, TEXT_ALIGN_CENTER);

    render_draw_rect_2d(420.0f, 366.0f, 1080.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.22f);

    const int phase_runs[4][2] = {
        {state->period0_runs[0], state->period0_runs[1]},
        {state->period1_runs[0], state->period1_runs[1]},
        {state->period2_runs[0], state->period2_runs[1]},
        {state->period3_runs[0], state->period3_runs[1]},
    };
    const MatchPhaseKind first = state->standalone_contest ? MATCH_PHASE_HOMERUN_CONTEST : MATCH_PHASE_FIRST_PERIOD;
    draw_phase_score_lines(phase_runs, first, period_summary_last_completed(state), 406.0f, 68.0f);

    ui_draw_button(period_summary_continue_rect(), i18n_get(STR_CONTINUE), 42.0f, UI_BTN_PRIMARY, 1, 1, pointer);
    draw_continue_key_hint_2d(VIRTUAL_HEIGHT * 0.91f);
}
