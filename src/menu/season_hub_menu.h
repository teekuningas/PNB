#ifndef SEASON_HUB_MENU_H
#define SEASON_HUB_MENU_H

// The season under way: standings, schedule, playoffs, stats and settings on tabs, Keep a copy, and the day's match.

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "season.h"
#include "team_data.h"
#include "ui_scaffold.h"

typedef enum {
    SEASON_HUB_SAVE, // Keep a copy of the active season under a new identity
    SEASON_HUB_PLAY, // the day's action: play the match, simulate the day, or open the champions' ceremony
} SeasonHubItem;

typedef struct {
    UiScaffold at;
    UiTabStripSpec tabs;
    UiRect banner;
    UiRect panel;
    UiRect header;
    UiRect viewport;
    UiRect sched_prev;
    UiRect sched_next;
    UiRect sched_title;
    UiRect sched_legend;
    UiRect stats_batters;
    UiRect stats_runners;
    UiRect save;
    UiRect save_status;
    float content_h;
    float row_h;
    float row_gap;
    int banner_wide;
    int bracket_wide;
    int sched_wide;
    int has_scrollbar;
} SeasonHubLayout;

SeasonHubLayout season_hub_layout(const SeasonHubState* state, const Season* season, const UiFrame* ui, Language lang);

void enter_season_hub(SeasonHubState* state, const Season* season);
// SCREEN_DONE when Save or the day's action is chosen; season_hub_chosen says which.
ScreenResult update_season_hub(
    SeasonHubState* state, const Season* season, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui, Language lang
);
SeasonHubItem season_hub_chosen(const SeasonHubState* state);
// After a simulated day: the schedule shows the new round, or the playoffs once they begin.
void season_hub_show_day(SeasonHubState* state, const Season* season);
// Quarterfinals, Semifinals, or Final (with Bronze when that series exists).
const char* season_playoff_step_name(int step, int has_bronze, Language lang);
void draw_season_hub(
    const SeasonHubState* state, const Season* season, const PointerState* pointer, const UiFrame* ui,
    const ScreenGeometry* screen, Language lang
);

#endif /* SEASON_HUB_MENU_H */
