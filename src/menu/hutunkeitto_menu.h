#ifndef HUTUNKEITTO_MENU_H
#define HUTUNKEITTO_MENU_H

#include "menu_types.h"
#include "key_states.h"
#include "pointer_state.h"
#include "team_data.h"
#include "match_labels.h"
#include "resource_manager.h"
#include "render.h"

void init_hutunkeitto_state(HutunkeittoState* state);
// §11: before a super inning the opening toss's winner chooses again, without a new toss.
void init_hutunkeitto_winner_choice(HutunkeittoState* state, int winner_slot);

MenuStage update_hutunkeitto_menu(
    HutunkeittoState* state, const KeyStates* keyStates, const PointerState* pointer, TeamControlMode team1_control,
    TeamControlMode team2_control, GameSetup* gameSetup, unsigned int* rng_seed
);

void draw_hutunkeitto_menu(
    const HutunkeittoState* state, const MatchTeams* teams, TeamControlMode team1_control,
    TeamControlMode team2_control, const PointerState* pointer, const RenderState* rs, ResourceManager* rm
);

#endif /* HUTUNKEITTO_MENU_H */
