#ifndef CONTROLS_MENU_H
#define CONTROLS_MENU_H

#include "i18n.h"
#include "input_router.h"
#include "key_config.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "raw_input.h"
#include "render.h"
#include "resource_manager.h"

void init_controls_menu(ControlsMenuState* state);
int controls_menu_is_capturing(const ControlsMenuState* state);

// Three tabs over the same five roles. Choosing a keyboard row listens for the key that rebinds it.
ScreenResult update_controls_menu(
    ControlsMenuState* state, KeyBindings* bindings, const KeyStates* keyStates, const PointerState* pointer,
    const RawInputState* raw
);

void draw_controls_menu(
    const ControlsMenuState* state, const InputRouter* router, const KeyBindings* bindings, const PointerState* pointer,
    const ScreenGeometry* screen, Language lang, ResourceManager* rm
);

#endif /* CONTROLS_MENU_H */
