#ifndef HOMERUN_CONTEST_MENU_H
#define HOMERUN_CONTEST_MENU_H

#include "menu_types.h"
#include "resource_manager.h"
#include "key_states.h"
#include "pointer_state.h"
#include "team_data.h"
#include "match_labels.h"
#include "render.h"

// Initialize or reset a home-run contest state for one team
void init_homerun_contest_state(
    HomerunContestState* state, int team_index, TeamControlMode player_control, int choiceCount
);

// Update function for a home-run contest stage. Returns next MenuStage.
MenuStage update_homerun_contest_menu(
    HomerunContestState* state, const KeyStates* keyStates, const PointerState* pointer, MenuStage currentStage,
    GameSetup* gameSetup, const TeamData* teamData
);

// Draw function for a home-run contest stage
void draw_homerun_contest_menu(
    const HomerunContestState* state, int slot, const MatchTeams* teams, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
);

#endif // HOMERUN_CONTEST_MENU_H