#include "game_over_menu.h"
#include <stdio.h>
#include "match_labels.h"
#include "result_card.h"
#include "ui_draw.h"
#include "render.h"
#include "tick_outputs.h"
#include "game_record.h"
#include "i18n.h"
#include "key_states.h"
#include "team_data.h"
#include "ui_layout.h"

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
    const UiFocusItem items[1] = {{ui_way_on_rect(ui), 1}};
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
    char headline[160];
    game_over_format_headline(conclusion, teamData, num_teams, lang, headline, sizeof(headline));
    const MatchTeams teams = {teamData, num_teams, {conclusion->team_ids[0], conclusion->team_ids[1]}};
    ResultPhases phases = {
        .first = conclusion->standalone_contest ? MATCH_PHASE_HOMERUN_CONTEST : MATCH_PHASE_FIRST_PERIOD,
        .last = match_phase_last_played(conclusion->final_period, conclusion->standalone_contest),
    };
    for (int phase = 0; phase < 4; phase++)
        for (int side = 0; side < 2; side++)
            phases.phase_runs[phase][side] = game_record_completed_runs(&conclusion->record, phase, side);

    begin_2d_render(screen);
    draw_result_card(ui, headline, &teams, &phases, lang);
    ui_draw_button(
        ui_way_on_rect(ui), i18n_get(lang, STR_CONTINUE), ui_text(&ui->metrics, UI_TEXT_BODY), UI_BTN_PRIMARY, 1, 1,
        pointer
    );
}
