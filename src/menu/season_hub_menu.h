#ifndef SEASON_HUB_MENU_H
#define SEASON_HUB_MENU_H

// The season under way: standings, schedule, playoffs and stats on tabs, Save, and the day's match.

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "season.h"
#include "team_data.h"

typedef enum {
    SEASON_HUB_SAVE, // Keep a copy of the active season under a new identity
    SEASON_HUB_PLAY, // the day's action: play the match, simulate the day, or open the champions' ceremony
} SeasonHubItem;

void enter_season_hub(SeasonHubState* state, const Season* season);
// SCREEN_DONE when Save or the day's action is chosen; season_hub_chosen says which.
ScreenResult
update_season_hub(SeasonHubState* state, const Season* season, const KeyStates* keyStates, const PointerState* pointer);
SeasonHubItem season_hub_chosen(const SeasonHubState* state);
// After a simulated day: the schedule shows the new round, or the playoffs once they begin.
void season_hub_show_day(SeasonHubState* state, const Season* season);
// Quarterfinals, Semifinals, or Final (with Bronze when that series exists).
const char* season_playoff_step_name(int step, int has_bronze, Language lang);
void draw_season_hub(
    const SeasonHubState* state, const Season* season, const PointerState* pointer, const ScreenGeometry* screen,
    Language lang
);

#endif /* SEASON_HUB_MENU_H */
