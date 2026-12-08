#ifndef CUP_MENU_H
#define CUP_MENU_H

#include "menu_types.h"
#include "render.h"
#include "key_states.h"
#include "pointer_state.h"
#include "session.h"
#include "team_data.h"
#include "cup.h"
#include "resource_manager.h"

typedef struct {
    // Data needed to start a game
    int team1;
    int team2;
    TeamControlMode team1_control;
    TeamControlMode team2_control;
    int innings;
} CupMenuOutput;

void init_cup_menu(CupMenuState* cupMenuState, const StateInfo* stateInfo);

// Shows the ongoing-cup menu with the cursor on its first item: Next day, or Schedule once the cup is won.
void open_cup_ongoing_menu(CupMenuState* cupMenuState, const Cup* cup);

MenuStage update_cup_menu(
    CupMenuState* cupMenuState, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer,
    CupMenuOutput* output, unsigned int* rng_seed
);

void draw_cup_menu(
    const CupMenuState* cupMenuState, const Cup* cup, const TeamData* team_data, int num_teams,
    const PointerState* pointer, const RenderState* rs, ResourceManager* rm
);

#endif /* CUP_MENU_H */
