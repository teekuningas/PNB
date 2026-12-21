#ifndef SEASON_SLOTS_MENU_H
#define SEASON_SLOTS_MENU_H

// Saved Seasons list (profile/seasons/): most recent first, Load or Delete any saved Season.

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "season.h"

// Scans profile/seasons/ and sorts saved seasons most-recent-first.
void enter_season_slots(SeasonSlotsState* state);
// SCREEN_DONE once a saved season is loaded into `*season_ref`.
ScreenResult update_season_slots(
    SeasonSlotsState* state, Season** season_ref, const KeyStates* keyStates, const PointerState* pointer
);
void draw_season_slots(
    const SeasonSlotsState* state, const PointerState* pointer, const ScreenGeometry* screen, Language lang
);

#endif /* SEASON_SLOTS_MENU_H */
