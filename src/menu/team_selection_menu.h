#ifndef TEAM_SELECTION_MENU_H
#define TEAM_SELECTION_MENU_H

#include "input_router.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "resource_manager.h"
#include "team_data.h"

// Initialize or reset the 2-screen Quick Match / Home-Run Contest setup state.
void init_team_selection_state(TeamSelectionState* state, int numTeams, QuickMatchKind matchKind);

// Update the active setup stage (Matchup & Rules, or Side Select). Returns next MenuStage.
MenuStage update_team_selection_menu(
    TeamSelectionState* state, const KeyStates* keyStates, const PointerState* pointer, InputRouter* inputRouter,
    GameSetup* gameSetup, unsigned int* rng_seed
);

// Draw the active setup stage (const over state and router).
void draw_team_selection_menu(
    const TeamSelectionState* state, const TeamData* teamData, const PointerState* pointer,
    const InputRouter* inputRouter, const RenderState* rs, ResourceManager* rm
);

#endif // TEAM_SELECTION_MENU_H
