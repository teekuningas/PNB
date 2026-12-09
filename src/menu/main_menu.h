#ifndef MAIN_MENU_H
#define MAIN_MENU_H

#include "input_router.h"
#include "key_states.h"
#include "pointer_state.h"
#include "session.h"
#include "menu_types.h"
#include "team_data.h"
#include "cup.h"
#include "tick_outputs.h"
#include "resource_manager.h"
#include "render.h"

int init_main_menu(MenuData* menuData, MenuInfo* menuInfo, ResourceManager* rm);
void update_main_menu(
    StateInfo* stateInfo, MenuData* menuData, MenuInfo* menuInfo, KeyStates* keyStates, PointerState* pointer,
    InputRouter* inputRouter, unsigned int* rng_seed
);
void draw_main_menu(
    const MenuData* menuData, const TeamData* team_data, int num_teams, const Cup* cup,
    const GameConclusion* conclusion, const PointerState* pointer, const InputRouter* inputRouter, ResourceManager* rm,
    const RenderState* rs
);
int clean_main_menu(void);

#endif /* MAIN_MENU_H */
