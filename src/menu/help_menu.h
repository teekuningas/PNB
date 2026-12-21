#ifndef HELP_MENU_H
#define HELP_MENU_H

#include "i18n.h"
#include "menu_types.h"
#include "render.h"
#include "key_states.h"
#include "pointer_state.h"
#include "resource_manager.h"

#define HELP_PAGE_COUNT 6

void init_help_menu(HelpMenuState* state);
// Reading: Next (where focus opens) reads on, the tabs and the strafe pair turn pages, and the page scrolls.
ScreenResult
update_help_menu(HelpMenuState* state, const KeyStates* keyStates, const PointerState* pointer, Language lang);
// Returns 1 (and clears the flag) if the user activated "Copy diagnostics" on the About page.
int help_menu_take_diagnostics_request(HelpMenuState* state);
// Displays the diagnostics export outcome on the About page.
void help_menu_set_diagnostics_result(HelpMenuState* state, int ok, const char* exported_path);
void draw_help_menu(
    const HelpMenuState* state, const PointerState* pointer, const ScreenGeometry* screen, Language lang,
    ResourceManager* rm
);

#endif /* HELP_MENU_H */
