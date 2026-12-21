#ifndef MAIN_MENU_H
#define MAIN_MENU_H

#include "i18n.h"
#include "input_router.h"
#include "key_config.h"
#include "key_states.h"
#include "pointer_state.h"
#include "raw_input.h"
#include "session.h"
#include "menu_types.h"
#include "team_data.h"
#include "season.h"
#include "tick_outputs.h"
#include "stadium.h"
#include "resource_manager.h"
#include "render.h"
#include "ui_layout.h"

int init_main_menu(MenuData* menuData, MenuInfo* menuInfo, ResourceManager* rm);
// `ui` is the frame the screens lay out in, the one draw_main_menu is given for the same screen.
void update_main_menu(
    StateInfo* stateInfo, MenuData* menuData, MenuInfo* menuInfo, KeyStates* keyStates, PointerState* pointer,
    const UiFrame* ui, InputRouter* inputRouter, const RawInputState* rawInput, KeyBindings* key_bindings,
    Language* lang, unsigned int* rng_seed
);
void draw_main_menu(
    const MenuData* menuData, const TeamCatalog* catalog, const TeamData* team_data, int num_teams,
    const Season* season, const GameConclusion* conclusion, int season_fixture_active, Stadium* stadium,
    float backdrop_seconds, double alpha, const PointerState* pointer, const InputRouter* inputRouter,
    const KeyBindings* key_bindings, Language lang, ResourceManager* rm, const UiFrame* ui, const ScreenGeometry* screen
);
// Whether a menu screen wants lobby menu music (0 on calm on-field ceremonial stages).
int menu_stage_wants_music(const MenuData* menuData);
// Whether the screen shown has somewhere to go back to: the router draws the back button exactly then.
int menu_screen_has_back(const MenuData* menuData);
int clean_main_menu(void);

#endif /* MAIN_MENU_H */
