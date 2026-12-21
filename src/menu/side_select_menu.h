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
#include "ui_scaffold.h"

// One device's row: its arrows and, between them, the pill that slides toward the team it plays.
typedef struct {
    UiRect row;
    UiRect left;
    UiRect right;
    UiRect pill;
} SideDeviceRow;

// Team 1's card is at the left and Team 2's at the right, with the devices between them, or beneath where three do not
// fit side by side: a device slides toward the card of the team it plays either way.
typedef struct {
    UiScaffold at;
    UiRect card[2];
    UiRect lane;
    UiRect lane_heading;
    SideDeviceRow device[INPUT_SRC_COUNT]; // by its place among the devices present
} SideSelectLayout;
SideSelectLayout side_select_layout(const SideSelectState* state, const InputRouter* router, const UiFrame* ui);

void enter_side_select(SideSelectState* state, SideSelectSide fixed_side);
// Leaves who plays each team in the setup, and routes the seated devices to the match's pads.
void finish_side_select(const SideSelectState* state, InputRouter* router, GameSetup* setup);
ScreenResult update_side_select_menu(
    SideSelectState* state, const PointerState* pointer, const InputRouter* router, const UiFrame* ui
);
void draw_side_select_menu(
    const SideSelectState* state, const GameSetup* setup, const MatchTeams* teams, const PointerState* pointer,
    const InputRouter* inputRouter, const KeyBindings* bindings, const UiFrame* ui, const ScreenGeometry* screen,
    Language lang, ResourceManager* rm
);

#endif /* SIDE_SELECT_MENU_H */
