#ifndef FRONT_MENU_H
#define FRONT_MENU_H

#include "menu_types.h"
#include "key_states.h"
#include "pointer_state.h"
#include "resource_manager.h"
#include "render.h"

void init_front_menu_state(FrontMenuState* state);
MenuStage update_front_menu(FrontMenuState* state, const KeyStates* keyStates, const PointerState* pointer);

// Orthographic front menu rendering (background, figures, interactive buttons, text)
void draw_front_menu(
    const FrontMenuState* state, const PointerState* pointer, const RenderState* rs, ResourceManager* rm
);

#endif /* FRONT_MENU_H */
