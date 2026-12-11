#ifndef CLUBS_MENU_H
#define CLUBS_MENU_H

#include "input_profile.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "raw_input.h"
#include "render.h"
#include "resource_manager.h"
#include "team_data.h"

void init_clubs_menu(ClubsMenuState* state, int num_teams);
int clubs_menu_is_capturing(const ClubsMenuState* state);

// The club list chooses the club its workspace edits. `pad_device` is the device whose Action 1 opens a name
// field this tick, which decides how the name is typed (ui_keyboard_wanted).
ScreenResult update_clubs_menu(
    ClubsMenuState* state, TeamCatalog* catalog, const KeyStates* keyStates, const PointerState* pointer,
    const RawInputState* raw, InputDeviceKind pad_device
);

void draw_clubs_menu(
    const ClubsMenuState* state, const TeamData* teams, int num_teams, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
);

#endif /* CLUBS_MENU_H */
