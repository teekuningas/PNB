#ifndef SIDE_SELECT_MENU_H
#define SIDE_SELECT_MENU_H

// Side Select: every connected device (keyboard halves, gamepads, the touch pad) slides itself onto Team 1 or
// Team 2, or stays in the middle and leaves the team to the AI. Each device reads its own UiNav, so two players
// seat themselves at once; the seated devices then drive the match's pads.

#include "game_setup.h"
#include "i18n.h"
#include "input_router.h"
#include "key_config.h"
#include "match_labels.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "resource_manager.h"

void enter_side_select(SideSelectState* state, SideSelectSide fixed_side);
// Leaves who plays each team in the setup, and routes the seated devices to the match's pads.
void finish_side_select(const SideSelectState* state, InputRouter* router, GameSetup* setup);
ScreenResult update_side_select_menu(SideSelectState* state, const PointerState* pointer, const InputRouter* router);
void draw_side_select_menu(
    const SideSelectState* state, const GameSetup* setup, const MatchTeams* teams, const PointerState* pointer,
    const InputRouter* inputRouter, const KeyBindings* bindings, const ScreenGeometry* screen, Language lang,
    ResourceManager* rm
);

#endif /* SIDE_SELECT_MENU_H */
