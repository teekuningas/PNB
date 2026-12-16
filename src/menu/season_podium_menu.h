#ifndef SEASON_PODIUM_MENU_H
#define SEASON_PODIUM_MENU_H

// The finished season's champions' ceremony, out on the field: the champions' twelve in their voittorinki round the
// trophy on home plate, the whole ground on its feet, the credits rolling when the champions are the user's club.
// It reads only the Season, so the Hub's main action opens it again for as long as the season stays finished.

#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "resource_manager.h"
#include "season.h"
#include "stadium.h"
#include "team_data.h"

void enter_season_podium(SeasonPodiumState* state);
ScreenResult update_season_podium(SeasonPodiumState* state, const KeyStates* keyStates, const PointerState* pointer);
void draw_season_podium(
    const SeasonPodiumState* state, const Season* season, Stadium* stadium, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
);

#endif /* SEASON_PODIUM_MENU_H */
