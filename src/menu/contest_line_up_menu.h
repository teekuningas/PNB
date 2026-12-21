#ifndef CONTEST_LINE_UP_MENU_H
#define CONTEST_LINE_UP_MENU_H

#include "i18n.h"
#include "menu_types.h"
#include "resource_manager.h"
#include "key_states.h"
#include "pointer_state.h"
#include "team_data.h"
#include "game_setup.h"
#include "match_labels.h"
#include "render.h"

#define CONTEST_LINE_UP_FOCUS_CONTINUE (PLAYERS_IN_TEAM + JOKER_COUNT)
#define CONTEST_LINE_UP_FOCUS_COUNT (CONTEST_LINE_UP_FOCUS_CONTINUE + 1)

// Sets the screen up for one team's home-run contest line-up: the line-up the setup holds for it when that one
// is complete, else the suggestion (the strongest hitters bat, the fastest of the rest run).
void enter_contest_line_up(ContestLineUpState* state, int team, const GameSetup* setup, const TeamData* rosters);
// Leaves the line-up in the setup, whichever way the screen is left.
void finish_contest_line_up(const ContestLineUpState* state, GameSetup* setup);
// The team's own pad drives the screen: choosing a player frees his slot or fills the first free one.
ScreenResult
update_contest_line_up_menu(ContestLineUpState* state, const KeyStates* keyStates, const PointerState* pointer);
void draw_contest_line_up_menu(
    const ContestLineUpState* state, const MatchTeams* teams, const PointerState* pointer, const ScreenGeometry* screen,
    Language lang, ResourceManager* rm
);

#endif // CONTEST_LINE_UP_MENU_H