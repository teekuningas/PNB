#ifndef SEASON_SLOTS_MENU_H
#define SEASON_SLOTS_MENU_H

// The five save slots: save the season under way into one, or load one.

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "season.h"
#include "team_data.h"

// Reads what each slot holds.
void enter_season_slots(SeasonSlotsState* state);
// SCREEN_DONE once the season is saved, or a saved one is loaded into `*season_ref`.
ScreenResult update_season_slots(
    SeasonSlotsState* state, int is_save, Season** season_ref, const KeyStates* keyStates, const PointerState* pointer
);
void draw_season_slots(const SeasonSlotsState* state, int is_save, const PointerState* pointer, Language lang);

#endif /* SEASON_SLOTS_MENU_H */
