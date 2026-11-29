#ifndef HELP_MENU_H
#define HELP_MENU_H

#include "menu_types.h"
#include "render.h"
#include "key_states.h"
#include "resource_manager.h"

#define HELP_PAGE_COUNT 5

void init_help_menu(HelpMenuState* state);
MenuStage update_help_menu(HelpMenuState* state, const KeyStates* keyStates);
void draw_help_menu(const HelpMenuState* state, const RenderState* rs, ResourceManager* rm);

#endif /* HELP_MENU_H */
