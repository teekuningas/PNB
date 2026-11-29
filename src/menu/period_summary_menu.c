#include "period_summary_menu.h"
#include <stdio.h>
#include "display.h"
#include "i18n.h"
#include "input.h"
#include "menu_helpers.h"
#include "render.h"

void init_period_summary_state(PeriodSummaryState* state, MenuMode entry_mode, const Scoreboard* scoreboard)
{
    state->entry_mode = entry_mode;
    state->period = scoreboard->period;
    for (int i = 0; i < 2; i++) {
        state->team_ids[i] = scoreboard->teams[i].value - 1;
        state->period0_runs[i] = scoreboard->teams[i].period0_runs;
        state->period1_runs[i] = scoreboard->teams[i].period1_runs;
        state->period2_runs[i] = scoreboard->teams[i].period2_runs;
        state->period3_runs[i] = scoreboard->teams[i].period3_runs;
    }
}

MenuStage update_period_summary_menu(const PeriodSummaryState* state, const KeyStates* keyStates)
{
    if (any_human_released(keyStates, KEY_2)) {
        if (state->entry_mode == MENU_ENTRY_HOMERUN_CONTEST) {
            return MENU_STAGE_HOMERUN_CONTEST_1;
        }
        return MENU_STAGE_BATTING_ORDER_1;
    }

    return MENU_STAGE_PERIOD_SUMMARY;
}

static const char* period_summary_title(const PeriodSummaryState* state)
{
    switch (state->entry_mode) {
    case MENU_ENTRY_INTER_PERIOD:
        return i18n_get(STR_PERIOD_SUMMARY_P1_TITLE);
    case MENU_ENTRY_SUPER_INNING:
        return i18n_get(STR_PERIOD_SUMMARY_SUPER_TITLE);
    case MENU_ENTRY_HOMERUN_CONTEST:
        return i18n_get(state->period > 4 ? STR_PERIOD_SUMMARY_CONTEST_EXTRA_TITLE : STR_PERIOD_SUMMARY_CONTEST_TITLE);
    default:
        return "";
    }
}

static void format_period_situation(
    const PeriodSummaryState* state, const TeamData* teamData, int num_teams, char* out, size_t out_size
)
{
    if (state->entry_mode == MENU_ENTRY_INTER_PERIOD) {
        if (state->period0_runs[0] != state->period0_runs[1]) {
            int leader_slot = (state->period0_runs[0] > state->period0_runs[1]) ? 0 : 1;
            int leader_id = state->team_ids[leader_slot];
            const char* leader_name = (leader_id >= 0 && leader_id < num_teams) ? teamData[leader_id].name : "";
            snprintf(out, out_size, i18n_get(STR_PERIOD_SUMMARY_LEADS_FMT), leader_name);
        } else {
            snprintf(out, out_size, "%s", i18n_get(STR_PERIOD_SUMMARY_P1_TIED));
        }
    } else if (state->entry_mode == MENU_ENTRY_SUPER_INNING) {
        snprintf(out, out_size, "%s", i18n_get(STR_PERIOD_SUMMARY_SUPER_SITUATION));
    } else if (state->entry_mode == MENU_ENTRY_HOMERUN_CONTEST) {
        snprintf(
            out, out_size, "%s",
            i18n_get(
                state->period > 4 ? STR_PERIOD_SUMMARY_CONTEST_EXTRA_SITUATION : STR_PERIOD_SUMMARY_CONTEST_SITUATION
            )
        );
    } else {
        out[0] = '\0';
    }
}

void draw_period_summary_menu(
    const PeriodSummaryState* state, const TeamData* teamData, int num_teams, const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    char buffer[160];
    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float max_line_w = VIRTUAL_WIDTH - 120.0f;

    draw_text_2d_fit(period_summary_title(state), center_x, 150.0f, max_line_w, 60.0f, TEXT_ALIGN_CENTER);

    format_period_situation(state, teamData, num_teams, buffer, sizeof(buffer));
    if (buffer[0] != '\0') {
        draw_text_2d_fit(buffer, center_x, 245.0f, max_line_w, 42.0f, TEXT_ALIGN_CENTER);
    }

    int t0 = state->team_ids[0];
    int t1 = state->team_ids[1];
    if (t0 >= 0 && t0 < num_teams && t1 >= 0 && t1 < num_teams) {
        snprintf(buffer, sizeof(buffer), i18n_get(STR_GAME_OVER_MATCHUP_FMT), teamData[t0].name, teamData[t1].name);
        draw_text_2d_fit(buffer, center_x, 340.0f, max_line_w, 38.0f, TEXT_ALIGN_CENTER);
    }

    snprintf(buffer, sizeof(buffer), i18n_get(STR_PERIOD_1_FMT), state->period0_runs[0], state->period0_runs[1]);
    draw_text_2d(buffer, center_x, 420.0f, 40.0f, TEXT_ALIGN_CENTER);

    if (state->entry_mode == MENU_ENTRY_SUPER_INNING || state->entry_mode == MENU_ENTRY_HOMERUN_CONTEST) {
        snprintf(buffer, sizeof(buffer), i18n_get(STR_PERIOD_2_FMT), state->period1_runs[0], state->period1_runs[1]);
        draw_text_2d(buffer, center_x, 480.0f, 40.0f, TEXT_ALIGN_CENTER);
    }

    if (state->entry_mode == MENU_ENTRY_HOMERUN_CONTEST) {
        snprintf(
            buffer, sizeof(buffer), i18n_get(STR_SUPER_INNING_FMT), state->period2_runs[0], state->period2_runs[1]
        );
        draw_text_2d(buffer, center_x, 540.0f, 40.0f, TEXT_ALIGN_CENTER);

        if (state->period > 4) {
            snprintf(
                buffer, sizeof(buffer), i18n_get(STR_HOMERUN_CONTEST_FMT), state->period3_runs[0],
                state->period3_runs[1]
            );
            draw_text_2d(buffer, center_x, 600.0f, 40.0f, TEXT_ALIGN_CENTER);
        }
    }

    draw_text_2d(i18n_get(STR_GAME_OVER_CONTINUE_HINT), center_x, VIRTUAL_HEIGHT * 0.90f, 26.0f, TEXT_ALIGN_CENTER);
}
