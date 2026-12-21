#ifndef SEASON_PICK_MENU_H
#define SEASON_PICK_MENU_H

// A field with more eligible clubs than places: your club, and the clubs that join it.

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "season.h"
#include "team_data.h"

// Opens with a random field drawn around your club.
void enter_season_pick(
    SeasonPickState* state, const SeasonSetupState* setup, int catalog_count, unsigned int* rng_seed
);
// SCREEN_DONE on Start with a full field.
ScreenResult update_season_pick(
    SeasonPickState* state, const SeasonSetupState* setup, int catalog_count, const KeyStates* keyStates,
    const PointerState* pointer, unsigned int* rng_seed
);
void draw_season_pick(
    const SeasonPickState* state, const SeasonSetupState* setup, const TeamData* catalog, int catalog_count,
    const PointerState* pointer, const ScreenGeometry* screen, Language lang
);

#endif /* SEASON_PICK_MENU_H */
