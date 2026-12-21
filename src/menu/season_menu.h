#ifndef SEASON_MENU_H
#define SEASON_MENU_H

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "resource_manager.h"
#include "season.h"
#include "stadium.h"
#include "team_data.h"

// The season match the user plays today: the setup its flow starts from.
typedef struct {
    int clubs[2];
    TeamControlMode control[2];
    int innings;
    SeasonScheduledSlot slot; // which fixture this is, so its result is recorded where it belongs
} SeasonMatchLaunch;

// The Season area opens at its front door: Continue, New season, Load, Champions.
void init_season_menu(SeasonMenuState* state, const Season* season);
void open_season_hub(SeasonMenuState* state, const Season* season);
// Open the champions' ceremony of a finished season, and enshrine them in this machine's Hall of Fame as it opens.
void open_season_ceremony(SeasonMenuState* state, const Season* season);

// One tick of the page shown. SCREEN_DONE when the user's match of the day starts (`out_launch` says which);
// SCREEN_BACK when Back leaves the Season.
ScreenResult update_season_menu(
    SeasonMenuState* state, Season** season_ref, const TeamCatalog* catalog, const KeyStates* keyStates,
    const PointerState* pointer, const UiFrame* ui, Language lang, SeasonMatchLaunch* out_launch, unsigned int* rng_seed
);
// Back from the page shown, to the page it was opened from; SCREEN_BACK when it leaves the Season.
ScreenResult season_menu_back(SeasonMenuState* state);

void draw_season_menu(
    const SeasonMenuState* state, const Season* season, const TeamData* catalog, int catalog_count, Stadium* stadium,
    double alpha, const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen, Language lang,
    ResourceManager* rm
);

#endif /* SEASON_MENU_H */
