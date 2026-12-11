#ifndef SEASON_PODIUM_MENU_H
#define SEASON_PODIUM_MENU_H

// The finished season: gold, silver and bronze, and the credits.

#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "season.h"
#include "team_data.h"

void enter_season_podium(SeasonPodiumState* state);
ScreenResult update_season_podium(SeasonPodiumState* state, const KeyStates* keyStates, const PointerState* pointer);
void draw_season_podium(const SeasonPodiumState* state, const Season* season, const PointerState* pointer);

#endif /* SEASON_PODIUM_MENU_H */
