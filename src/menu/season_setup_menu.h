#ifndef SEASON_SETUP_MENU_H
#define SEASON_SETUP_MENU_H

// A new season: your club from a list, a preset, and the rules it sets, each changeable on the spot.

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "season.h"
#include "team_data.h"

void enter_season_setup(SeasonSetupState* state, int num_clubs);
// SCREEN_DONE on Start.
ScreenResult
update_season_setup(SeasonSetupState* state, int num_clubs, const KeyStates* keyStates, const PointerState* pointer);
// A catalog with more eligible clubs than places asks which clubs play.
int season_setup_needs_pick(const SeasonSetupState* state, int num_clubs);
// Creates the season the settings describe, from every club or from the `picked` ones (NULL: every club), into
// `*season_ref`. Returns 1 when it was created.
int launch_new_season(
    const SeasonSetupState* state, const unsigned char* picked, Season** season_ref, const TeamCatalog* catalog,
    unsigned int* rng_seed
);
void draw_season_setup(
    const SeasonSetupState* state, const TeamData* catalog, int catalog_count, const PointerState* pointer,
    const ScreenGeometry* screen, Language lang
);

#endif /* SEASON_SETUP_MENU_H */
