#ifndef PERIOD_SUMMARY_MENU_H
#define PERIOD_SUMMARY_MENU_H

#include "key_states.h"
#include "pointer_state.h"
#include "rules_state.h"
#include "team_data.h"
#include "render.h"
#include "resource_manager.h"
#include "stadium.h"
#include "menu_types.h"

// The summary shown before `flow`'s line-ups: the score so far, from the scoreboard.
void enter_period_summary(PeriodSummaryState* state, MatchFlow flow, const Scoreboard* scoreboard);

// Any human pad, or the pointer, continues to the line-ups.
ScreenResult update_period_summary_menu(const KeyStates* keyStates, const PointerState* pointer);

void draw_period_summary_menu(
    const PeriodSummaryState* state, const TeamData* teamData, int num_teams, Stadium* stadium, float backdrop_seconds,
    const PointerState* pointer, const RenderState* rs, ResourceManager* rm
);

#endif /* PERIOD_SUMMARY_MENU_H */
