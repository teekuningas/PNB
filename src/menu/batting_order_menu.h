#ifndef BATTING_ORDER_MENU_H
#define BATTING_ORDER_MENU_H

#include "i18n.h"
#include "menu_types.h"
#include "match_labels.h"
#include "key_states.h"
#include "pointer_state.h"
#include "game_setup.h"
#include "team_data.h"
#include "resource_manager.h"
#include "render.h"

#define BATTING_ORDER_FOCUS_CONTINUE (PLAYERS_IN_TEAM + JOKER_COUNT)
#define BATTING_ORDER_FOCUS_COUNT (BATTING_ORDER_FOCUS_CONTINUE + 1)

// Sets the screen up for one team of the match being set up: its players from `rosters`, and the order the
// setup holds for it (the order played so far, or the roster's own order).
void enter_batting_order(BattingOrderState* state, int team, const GameSetup* setup, const TeamData* rosters);
// Leaves the order in the setup, whichever way the screen is left.
void finish_batting_order(const BattingOrderState* state, GameSetup* setup);
// The team's own pad drives the screen; the pointer chooses rows and Continue.
ScreenResult
update_batting_order_menu(BattingOrderState* state, const KeyStates* keyStates, const PointerState* pointer);
void draw_batting_order_menu(
    const BattingOrderState* state, const MatchTeams* teams, const PointerState* pointer, const ScreenGeometry* screen,
    Language lang, ResourceManager* rm
);

#endif /* BATTING_ORDER_MENU_H */
