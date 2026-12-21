#ifndef PERIOD_SUMMARY_MENU_H
#define PERIOD_SUMMARY_MENU_H

#include "key_states.h"
#include "pointer_state.h"
#include "rules_state.h"
#include "team_data.h"
#include "i18n.h"
#include "menu_types.h"

// The summary shown before `flow`'s line-ups: the score so far, from the scoreboard.
void enter_period_summary(PeriodSummaryState* state, MatchFlow flow, const GameRulesState* rules);
bool period_summary_during_break(PeriodSummaryState* state, const GameRulesState* rules);

// Any human pad, or the pointer, continues to the line-ups.
ScreenResult update_period_summary_menu(const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui);
UiRect period_summary_action_rect(const UiFrame* ui);

void draw_period_summary_menu(
    const PeriodSummaryState* state, const TeamData* team_data, int num_teams, StringId action,
    const PointerState* pointer, const UiFrame* ui, Language lang
);

#endif /* PERIOD_SUMMARY_MENU_H */
