#include "game_over_menu.h"
#include <stdio.h>
#include "render.h"
#include "tick_outputs.h"
#include "i18n.h"
#include "match_labels.h"
#include "menu_helpers.h"
#include "display.h"
#include "key_states.h"
#include "team_data.h"
#include "input.h"
#include "ui_draw.h"
#include "ui_layout.h"

static UiRect game_over_continue_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 440.0f) * 0.5f, 790.0f, 440.0f, 72.0f};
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
    snprintf(out, out_size, i18n_get_for(lang, STR_GAME_OVER_TEAM_WINS_FMT), label);
}

MenuStage
update_game_over_menu(const GameConclusion* conclusion, const KeyStates* keyStates, const PointerState* pointer)
{
    if (any_human_released(keyStates, KEY_2) || ui_button_interact(game_over_continue_rect(), pointer, 1).clicked) {
        if (conclusion->is_cup_game) {
            return MENU_STAGE_CUP;
        }
        return MENU_STAGE_FRONT;
    }

    return MENU_STAGE_GAME_OVER;
}

void draw_game_over_menu(
    const GameConclusion* conclusion, const TeamData* teamData, int num_teams, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    char buffer[160];
    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float max_line_w = VIRTUAL_WIDTH - 240.0f;

    ui_draw_panel((UiRect){260.0f, 120.0f, 1400.0f, 620.0f});

    game_over_format_headline(conclusion, teamData, num_teams, i18n_get_language(), buffer, sizeof(buffer));
    draw_text_2d_fit(buffer, center_x, 168.0f, max_line_w, 64.0f, TEXT_ALIGN_CENTER);

    const Language lang = i18n_get_language();
    const MatchTeams teams = {teamData, num_teams, {conclusion->team_ids[0], conclusion->team_ids[1]}};
    char label0[96];
    char label1[96];
    format_team_label(&teams, 0, lang, label0, sizeof(label0));
    format_team_label(&teams, 1, lang, label1, sizeof(label1));
    snprintf(buffer, sizeof(buffer), i18n_get(STR_GAME_OVER_MATCHUP_FMT), label0, label1);
    draw_text_2d_fit(buffer, center_x, 286.0f, max_line_w, 42.0f, TEXT_ALIGN_CENTER);

    render_draw_rect_2d(420.0f, 356.0f, 1080.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.22f);

    const int phase_runs[4][2] = {
        {conclusion->period0_runs[0], conclusion->period0_runs[1]},
        {conclusion->period1_runs[0], conclusion->period1_runs[1]},
        {conclusion->period2_runs[0], conclusion->period2_runs[1]},
        {conclusion->period3_runs[0], conclusion->period3_runs[1]},
    };
    // A normal match always plays both periods; a standalone contest only plays contest rounds.
    MatchPhaseKind first = conclusion->standalone_contest ? MATCH_PHASE_HOMERUN_CONTEST : MATCH_PHASE_FIRST_PERIOD;
    MatchPhaseKind last = match_phase_of(conclusion->final_period, 0, 0).kind;
    if (last < first) last = first;
    if (!conclusion->standalone_contest && last < MATCH_PHASE_SECOND_PERIOD) last = MATCH_PHASE_SECOND_PERIOD;
    draw_phase_score_lines(phase_runs, first, last, 396.0f, 68.0f);

    ui_draw_button(game_over_continue_rect(), i18n_get(STR_CONTINUE), 42.0f, UI_BTN_PRIMARY, 1, 1, pointer);
    draw_continue_key_hint_2d(VIRTUAL_HEIGHT * 0.91f);
}
