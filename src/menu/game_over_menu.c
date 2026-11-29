#include "game_over_menu.h"
#include <stdio.h>
#include "render.h"
#include "tick_outputs.h"
#include "i18n.h"
#include "menu_helpers.h"
#include "display.h"
#include "key_states.h"
#include "team_data.h"
#include "input.h"

MenuStage update_game_over_menu(const GameConclusion* conclusion, const KeyStates* keyStates)
{
    if (any_human_released(keyStates, KEY_2)) {
        if (conclusion->is_cup_game) {
            return MENU_STAGE_CUP;
        }
        return MENU_STAGE_FRONT;
    }

    return MENU_STAGE_GAME_OVER;
}

void draw_game_over_menu(
    const GameConclusion* conclusion, const TeamData* teamData, int num_teams, const RenderState* rs,
    ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    char buffer[128];
    const float center_x = VIRTUAL_WIDTH / 2.0f;

    snprintf(buffer, sizeof(buffer), i18n_get(STR_GAME_OVER_VICTORY_FMT), conclusion->winner + 1);
    draw_text_2d(buffer, center_x, 150.0f, 60.0f, TEXT_ALIGN_CENTER);

    int winner_slot = (conclusion->winner == 0 || conclusion->winner == 1) ? conclusion->winner : 0;
    int winner_team_id = conclusion->team_ids[winner_slot];
    if (winner_team_id >= 0 && winner_team_id < num_teams) {
        snprintf(buffer, sizeof(buffer), i18n_get(STR_GAME_OVER_CONGRATS_FMT), teamData[winner_team_id].name);
        draw_text_2d(buffer, center_x, 245.0f, 50.0f, TEXT_ALIGN_CENTER);
    }

    int t0 = conclusion->team_ids[0];
    int t1 = conclusion->team_ids[1];
    if (t0 >= 0 && t0 < num_teams && t1 >= 0 && t1 < num_teams) {
        snprintf(buffer, sizeof(buffer), i18n_get(STR_GAME_OVER_MATCHUP_FMT), teamData[t0].name, teamData[t1].name);
        draw_text_2d(buffer, center_x, 340.0f, 38.0f, TEXT_ALIGN_CENTER);
    }

    snprintf(
        buffer, sizeof(buffer), i18n_get(STR_PERIOD_1_FMT), conclusion->period0_runs[0], conclusion->period0_runs[1]
    );
    draw_text_2d(buffer, center_x, 420.0f, 40.0f, TEXT_ALIGN_CENTER);

    snprintf(
        buffer, sizeof(buffer), i18n_get(STR_PERIOD_2_FMT), conclusion->period1_runs[0], conclusion->period1_runs[1]
    );
    draw_text_2d(buffer, center_x, 480.0f, 40.0f, TEXT_ALIGN_CENTER);

    // Super inning: show if anyone scored OR if homerun contest was played (implies super inning happened)
    if (conclusion->period2_runs[0] > 0 || conclusion->period2_runs[1] > 0 || conclusion->period3_runs[0] > 0 ||
        conclusion->period3_runs[1] > 0) {
        snprintf(
            buffer, sizeof(buffer), i18n_get(STR_SUPER_INNING_FMT), conclusion->period2_runs[0],
            conclusion->period2_runs[1]
        );
        draw_text_2d(buffer, center_x, 540.0f, 40.0f, TEXT_ALIGN_CENTER);
    }

    // Homerun contest: show if anyone scored
    if (conclusion->period3_runs[0] > 0 || conclusion->period3_runs[1] > 0) {
        snprintf(
            buffer, sizeof(buffer), i18n_get(STR_HOMERUN_CONTEST_FMT), conclusion->period3_runs[0],
            conclusion->period3_runs[1]
        );
        draw_text_2d(buffer, center_x, 600.0f, 40.0f, TEXT_ALIGN_CENTER);
    }

    draw_text_2d(i18n_get(STR_GAME_OVER_CONTINUE_HINT), center_x, VIRTUAL_HEIGHT * 0.90f, 26.0f, TEXT_ALIGN_CENTER);
}
