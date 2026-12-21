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
#include "ui_scaffold.h"

typedef struct {
    UiScaffold at;
    int wide; // 1: club list left and rules right; 0: presets as tabs, rules in body (or club list when picking)
    int picking_club;
    UiRect left_panel;
    UiRect club_head;
    UiScrollListSpec club_list;
    UiRect right_panel;
    UiTabStripSpec presets;
    UiRect rules_viewport;
    float rules_content_h;
    UiChoiceRow club_row;
    UiChoiceRow format;
    UiChoiceRow rounds;
    int rounds_first; // 0 when Shortened is offered, 1 when Once leads
    UiChoiceRow playoff_clubs;
    UiChoiceRow series;
    UiChoiceRow innings;
} SeasonSetupLayout;

SeasonSetupLayout season_setup_layout(const SeasonSetupState* state, int num_clubs, const UiFrame* ui, Language lang);

void enter_season_setup(SeasonSetupState* state, int num_clubs);
// SCREEN_DONE on Start.
ScreenResult update_season_setup(
    SeasonSetupState* state, int num_clubs, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui,
    Language lang
);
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
    const UiFrame* ui, const ScreenGeometry* screen, Language lang
);

#endif /* SEASON_SETUP_MENU_H */
