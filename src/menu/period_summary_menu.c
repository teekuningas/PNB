#include "period_summary_menu.h"
#include "camera_reels.h"
#include "game_record.h"
#include <math.h>
#include <stdio.h>
#include "display.h"
#include "match_labels.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "i18n.h"
#include "render.h"
#include "ui_layout.h"

static UiRect period_summary_continue_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 440.0f) * 0.5f, 790.0f, 440.0f, 72.0f};
}

void enter_period_summary(PeriodSummaryState* state, MatchFlow flow, const GameRulesState* rules)
{
    const Scoreboard* scoreboard = &rules->scoreboard;
    state->flow = flow;
    state->period = scoreboard->period;
    state->standalone_contest = (scoreboard->mode == GAME_MODE_HOMERUN_CONTEST) ? 1 : 0;
    for (int i = 0; i < 2; i++) {
        state->team_ids[i] = scoreboard->teams[i].value - 1;
        state->period0_runs[i] = game_record_completed_runs(&rules->record, 0, i);
        state->period1_runs[i] = game_record_completed_runs(&rules->record, 1, i);
        state->period2_runs[i] = game_record_completed_runs(&rules->record, 2, i);
        state->period3_runs[i] = game_record_completed_runs(&rules->record, 3, i);
    }
}

// One control, Continue. Back reaches the router, which has nowhere to go: the period cannot be unplayed.
ScreenResult update_period_summary_menu(const KeyStates* keyStates, const PointerState* pointer)
{
    const UiFocusItem items[1] = {{period_summary_continue_rect(), 1}};
    int focus = 0;
    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    return (ui_focus_chosen(items, 1, pointer, &nav, &focus) >= 0) ? SCREEN_DONE : SCREEN_STAY;
}

// The phase that has just been completed, whose score is the last line on the summary.
static MatchPhaseKind period_summary_last_completed(const PeriodSummaryState* state)
{
    switch (state->flow) {
    case MATCH_FLOW_SUPER_INNING:
        return MATCH_PHASE_SECOND_PERIOD;
    case MATCH_FLOW_CONTEST_ROUND:
        // Before the first round the super inning was last; before a later round, the contest so far.
        return (match_phase_of(state->period, 0, 0).contest_round > 1) ? MATCH_PHASE_HOMERUN_CONTEST
                                                                       : MATCH_PHASE_SUPER_INNING;
    default:
        return MATCH_PHASE_FIRST_PERIOD;
    }
}

static void period_summary_title(const PeriodSummaryState* state, char* out, size_t out_size)
{
    switch (state->flow) {
    case MATCH_FLOW_BETWEEN_PERIODS:
        snprintf(out, out_size, "%s", i18n_get(STR_PERIOD_SUMMARY_P1_TITLE));
        return;
    case MATCH_FLOW_SUPER_INNING:
        snprintf(out, out_size, "%s", i18n_get(STR_PERIOD_SUMMARY_SUPER_TITLE));
        return;
    case MATCH_FLOW_CONTEST_ROUND: {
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
    const PeriodSummaryState* state, const TeamData* teamData, int num_teams, Stadium* stadium, float backdrop_seconds,
    const PointerState* pointer, const RenderState* rs, ResourceManager* rm
)
{
    const MatchPhaseKind last = period_summary_last_completed(state);
    const int phase_runs[4][2] = {
        {state->period0_runs[0], state->period0_runs[1]},
        {state->period1_runs[0], state->period1_runs[1]},
        {state->period2_runs[0], state->period2_runs[1]},
        {state->period3_runs[0], state->period3_runs[1]},
    };
    const int last_idx = (last >= MATCH_PHASE_FIRST_PERIOD && last <= MATCH_PHASE_HOMERUN_CONTEST) ? (int)last : 0;

    CrowdMood mood;
    crowd_mood_init(&mood);
    mood.clock_seconds = backdrop_seconds;
    const CameraPose view = camera_reel_pose(&CAMERA_REEL_PERIOD_CARD, backdrop_seconds);
    const StadiumBackdropParams backdrop = {
        .eye = view.eye,
        .target = view.target,
        .sky_time = backdrop_seconds,
        .scoreboard = stadium_scoreboard_for_matchup(
            teamData, num_teams, state->team_ids[0], state->team_ids[1], phase_runs[last_idx][0],
            phase_runs[last_idx][1], i18n_get_language()
        ),
        .mood = mood,
    };
    const int has_stadium = stadium_draw_backdrop(stadium, &backdrop, rs);

    begin_2d_render(rs);
    if (!has_stadium) {
        draw_menu_layout_2d(rm);
    }

    char buffer[160];
    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float max_line_w = VIRTUAL_WIDTH - 240.0f;
    const Language lang = i18n_get_language();

    const UiRect card = {260.0f, 130.0f, 1400.0f, 610.0f};
    if (has_stadium) {
        ui_draw_translucent_panel(card);
    } else {
        ui_draw_panel(card);
    }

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

    const MatchPhaseKind first = state->standalone_contest ? MATCH_PHASE_HOMERUN_CONTEST : MATCH_PHASE_FIRST_PERIOD;
    draw_phase_score_lines(phase_runs, first, last, 406.0f, 68.0f);

    ui_draw_button(period_summary_continue_rect(), i18n_get(STR_CONTINUE), 42.0f, UI_BTN_PRIMARY, 1, 1, pointer);
}
