#ifndef SEASON_CEREMONY_MENU_H
#define SEASON_CEREMONY_MENU_H

// The finished season's champions' ceremony, out on the field: the champions' twelve in their voittorinki round the
// trophy on home plate, their part of the ground on its feet, the credits rolling when they are the user's club.
// It reads only the Season, so the Hub's main action opens it again for as long as the season stays finished.

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "resource_manager.h"
#include "season.h"
#include "stadium.h"
#include "team_data.h"

void enter_season_ceremony(SeasonCeremonyState* state);
ScreenResult update_season_ceremony(
    SeasonCeremonyState* state, const Season* season, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui
);
// Drawn at `alpha`, the fraction of a tick since the last one, so the reel and the credits move at frame rate.
void draw_season_ceremony(
    const SeasonCeremonyState* state, const Season* season, Stadium* stadium, double alpha, const PointerState* pointer,
    const UiFrame* ui, const ScreenGeometry* screen, Language lang, ResourceManager* rm
);

#endif /* SEASON_CEREMONY_MENU_H */
