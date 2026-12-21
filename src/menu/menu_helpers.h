#ifndef MENU_HELPERS_H
#define MENU_HELPERS_H

#include "font.h"
#include "i18n.h"
#include "menu_types.h"
#include "session.h"
#include "game_setup.h"
#include "resource_manager.h"
#include "rules_pure/match_phase.h"

void launch_game_from_menu(StateInfo* stateInfo, const GameSetup* gameSetup, unsigned int* rng_seed);
void reset_menu_for_new_game(MenuData* menuData, StateInfo* stateInfo);
// The match being set up plays the catalog's clubs (a quick match, a contest).
void match_rosters_from_catalog(StateInfo* stateInfo);
// A season fixture's match is being set up: it plays the season's snapshot, and its result goes to `slot`.
void begin_season_fixture(StateInfo* stateInfo, const SeasonScheduledSlot* slot);
// The season fixture under way, as the slot its season scheduled.
SeasonScheduledSlot season_fixture_slot(const SeasonFixture* fixture);
const char* season_regular_format_label(SeasonRegularFormat format, Language lang);

// The menus' meadow-lime ground, over the whole picture (caller must call begin_2d_render first).
void draw_menu_layout_2d(ResourceManager* rm, const ScreenGeometry* screen);

// --- 2D Text Rendering Framework ---

typedef enum { TEXT_ALIGN_LEFT, TEXT_ALIGN_CENTER } TextAlign;

void draw_text_2d(const char* text, float x, float y, UiTextSize size, TextAlign align);
void draw_text_2d_fit(const char* text, float x, float y, float max_width, UiTextSize size, TextAlign align);
void draw_text_block_2d(const char* text, float x, float y, float width, UiTextSize size, float line_spacing);

// Draws one centered "phase   a - b" line per match phase, from `first` up to and including `last`, `line_h` apart from
// the top of `area`. `phase_runs` is indexed by MatchPhaseKind (the contest row is the total over its rounds).
void draw_phase_score_lines(
    const int phase_runs[4][2], MatchPhaseKind first, MatchPhaseKind last, UiRect area, float line_h, UiTextSize size,
    Language lang
);

// The same phases as one centered row, "phase  a - b" after "phase  a - b", for a card that must stay low.
void draw_phase_score_row(
    const int phase_runs[4][2], MatchPhaseKind first, MatchPhaseKind last, UiRect area, UiTextSize size, Language lang
);

#endif /* MENU_HELPERS_H */
