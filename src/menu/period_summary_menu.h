#ifndef PERIOD_SUMMARY_MENU_H
#define PERIOD_SUMMARY_MENU_H

#include "key_states.h"
#include "rules_state.h"
#include "team_data.h"
#include "render.h"
#include "resource_manager.h"
#include "menu_types.h"

void init_period_summary_state(PeriodSummaryState* state, MenuMode entry_mode, const Scoreboard* scoreboard);

// Any human pad can dismiss the summary screen with KEY_2, advancing to batting-order
// or homerun-contest selection.
MenuStage update_period_summary_menu(const PeriodSummaryState* state, const KeyStates* keyStates);

void draw_period_summary_menu(
    const PeriodSummaryState* state, const TeamData* teamData, int num_teams, const RenderState* rs, ResourceManager* rm
);

#endif /* PERIOD_SUMMARY_MENU_H */
