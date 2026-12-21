#ifndef CLUBS_MENU_H
#define CLUBS_MENU_H

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "raw_input.h"
#include "render.h"
#include "resource_manager.h"
#include "team_data.h"

void init_clubs_menu(ClubsMenuState* state, int num_teams);
int clubs_menu_is_capturing(const ClubsMenuState* state);

// The club list chooses the club its workspace edits.
ScreenResult update_clubs_menu(
    ClubsMenuState* state, TeamCatalog* catalog, const KeyStates* keyStates, const PointerState* pointer,
    const RawInputState* raw
);

void draw_clubs_menu(
    const ClubsMenuState* state, const TeamData* teams, int num_teams, const PointerState* pointer,
    const ScreenGeometry* screen, Language lang, ResourceManager* rm
);

#endif /* CLUBS_MENU_H */
