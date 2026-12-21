#ifndef SEASON_ENTRY_MENU_H
#define SEASON_ENTRY_MENU_H

// The Season's front door: Continue the season under way, start a New one, Load one, or see the Champions.

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "season.h"
#include "ui_scaffold.h"
#include "team_data.h"

typedef enum {
    SEASON_ENTRY_CONTINUE = 0, // only while a season is under way
    SEASON_ENTRY_NEW = 1,
    SEASON_ENTRY_LOAD = 2,
    SEASON_ENTRY_CHAMPIONS = 3,
    SEASON_ENTRY_COUNT = 4,
} SeasonEntryItem;

// One column of choices under the title. Continue shows only while a season is under way.
typedef struct {
    UiScaffold at;
    UiRect item[SEASON_ENTRY_COUNT]; // Continue's is empty without a season
} SeasonEntryLayout;
SeasonEntryLayout season_entry_layout(const Season* season, const UiFrame* ui);

void enter_season_entry(SeasonEntryState* state, const Season* season);
// SCREEN_DONE when an item is chosen; its focus says which.
ScreenResult update_season_entry(
    SeasonEntryState* state, const Season* season, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui
);
void draw_season_entry(
    const SeasonEntryState* state, const Season* season, const PointerState* pointer, const UiFrame* ui, Language lang
);

#endif /* SEASON_ENTRY_MENU_H */
