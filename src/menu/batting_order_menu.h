#ifndef BATTING_ORDER_MENU_H
#define BATTING_ORDER_MENU_H

#include "menu_types.h"
#include "match_labels.h"
#include "key_states.h"
#include "pointer_state.h"
#include "session.h"
#include "team_data.h"
#include "resource_manager.h"
#include "render.h"

void init_batting_order_state(
    BattingOrderState* state, int team_index, TeamControlMode player_control, const StateInfo* stateInfo,
    const int* initial_order
);
MenuStage update_batting_order_menu(
    BattingOrderState* state, const KeyStates* keyStates, const PointerState* pointer, MenuStage currentStage,
    MenuMode menuMode, int is_season_match, GameSetup* gameSetup
);
void draw_batting_order_menu(
    const BattingOrderState* state, MenuStage currentStage, const MatchTeams* teams, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
);

#endif /* BATTING_ORDER_MENU_H */
