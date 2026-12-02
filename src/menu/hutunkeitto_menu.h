#ifndef HUTUNKEITTO_MENU_H
#define HUTUNKEITTO_MENU_H

#include "menu_types.h"
#include "key_states.h"
#include "team_data.h"
#include "resource_manager.h"
#include "render.h"

void init_hutunkeitto_state(HutunkeittoState* state);

MenuStage update_hutunkeitto_menu(
    HutunkeittoState* state, const KeyStates* keyStates, int team1_control, int team2_control, GameSetup* gameSetup,
    unsigned int* rng_seed
);

void draw_hutunkeitto_menu(
    const HutunkeittoState* state, const RenderState* rs, ResourceManager* rm, const TeamData* team_data, int team1_idx,
    int team2_idx, TeamControlMode team1_control, TeamControlMode team2_control
);

#endif /* HUTUNKEITTO_MENU_H */
