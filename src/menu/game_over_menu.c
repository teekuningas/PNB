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
    int winner_team_id = conclusion->team_ids[winner_slot];
    int is_mirror = (conclusion->team_ids[0] == conclusion->team_ids[1]);

    if (teamData != NULL && winner_team_id >= 0 && winner_team_id < num_teams &&
        teamData[winner_team_id].name != NULL) {
        if (is_mirror) {
            snprintf(
                out, out_size, i18n_get_for(lang, STR_GAME_OVER_MIRROR_WINS_FMT), teamData[winner_team_id].name,
                winner_slot + 1
            );
        } else {
            snprintf(out, out_size, i18n_get_for(lang, STR_GAME_OVER_TEAM_WINS_FMT), teamData[winner_team_id].name);
        }
    } else {
        snprintf(out, out_size, i18n_get_for(lang, STR_GAME_OVER_FALLBACK_WINS_FMT), winner_slot + 1);
    }
}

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

    char buffer[160];
    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float max_line_w = VIRTUAL_WIDTH - 120.0f;

    game_over_format_headline(conclusion, teamData, num_teams, i18n_get_language(), buffer, sizeof(buffer));
    draw_text_2d_fit(buffer, center_x, 165.0f, max_line_w, 64.0f, TEXT_ALIGN_CENTER);

    int t0 = conclusion->team_ids[0];
    int t1 = conclusion->team_ids[1];
    if (t0 >= 0 && t0 < num_teams && t1 >= 0 && t1 < num_teams) {
        snprintf(buffer, sizeof(buffer), i18n_get(STR_GAME_OVER_MATCHUP_FMT), teamData[t0].name, teamData[t1].name);
        draw_text_2d_fit(buffer, center_x, 285.0f, max_line_w, 40.0f, TEXT_ALIGN_CENTER);
    }

    snprintf(
        buffer, sizeof(buffer), i18n_get(STR_PERIOD_1_FMT), conclusion->period0_runs[0], conclusion->period0_runs[1]
    );
    draw_text_2d(buffer, center_x, 385.0f, 40.0f, TEXT_ALIGN_CENTER);

    snprintf(
        buffer, sizeof(buffer), i18n_get(STR_PERIOD_2_FMT), conclusion->period1_runs[0], conclusion->period1_runs[1]
    );
    draw_text_2d(buffer, center_x, 450.0f, 40.0f, TEXT_ALIGN_CENTER);

    // Super inning: show if anyone scored OR if homerun contest was played (implies super inning happened)
    if (conclusion->period2_runs[0] > 0 || conclusion->period2_runs[1] > 0 || conclusion->period3_runs[0] > 0 ||
        conclusion->period3_runs[1] > 0) {
        snprintf(
            buffer, sizeof(buffer), i18n_get(STR_SUPER_INNING_FMT), conclusion->period2_runs[0],
            conclusion->period2_runs[1]
        );
        draw_text_2d(buffer, center_x, 515.0f, 40.0f, TEXT_ALIGN_CENTER);
    }

    // Homerun contest: show if anyone scored
    if (conclusion->period3_runs[0] > 0 || conclusion->period3_runs[1] > 0) {
        snprintf(
            buffer, sizeof(buffer), i18n_get(STR_HOMERUN_CONTEST_FMT), conclusion->period3_runs[0],
            conclusion->period3_runs[1]
        );
        draw_text_2d(buffer, center_x, 580.0f, 40.0f, TEXT_ALIGN_CENTER);
    }

    draw_continue_key_hint_2d(VIRTUAL_HEIGHT * 0.90f);
}
