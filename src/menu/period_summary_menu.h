#ifndef PERIOD_SUMMARY_MENU_H
#define PERIOD_SUMMARY_MENU_H

#include "key_states.h"
#include "pointer_state.h"
#include "rules_state.h"
#include "team_data.h"
#include "render.h"
#include "resource_manager.h"
#include "menu_types.h"

void init_period_summary_state(PeriodSummaryState* state, MenuMode entry_mode, const Scoreboard* scoreboard);

// Any human pad or pointer click can dismiss the summary screen, advancing to batting-order
// or homerun-contest selection.
MenuStage
update_period_summary_menu(const PeriodSummaryState* state, const KeyStates* keyStates, const PointerState* pointer);

void draw_period_summary_menu(
    const PeriodSummaryState* state, const TeamData* teamData, int num_teams, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
);

#endif /* PERIOD_SUMMARY_MENU_H */
