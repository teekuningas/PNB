#ifndef MATCHUP_MENU_H
#define MATCHUP_MENU_H

// Matchup: the first screen of a quick match or a home-run contest. Two lists choose the clubs, Random draws
// them, a row of pills sets the length (innings per period, or pairs per contest round), and Side Select goes on.

#include "game_setup.h"
#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "resource_manager.h"
#include "team_data.h"

// Sets the screen up from the match being set up: its clubs, its length, and whether it is a contest.
void enter_matchup(MatchupState* state, const GameSetup* setup, int num_clubs);
// Leaves the clubs and the length in the setup.
void finish_matchup(const MatchupState* state, GameSetup* setup);
// Every human pad drives the screen. A team's list keeps Up and Down; choosing it moves on to the next list.
ScreenResult update_matchup_menu(
    MatchupState* state, const KeyStates* keyStates, const PointerState* pointer, unsigned int* rng_seed
);
void draw_matchup_menu(
    const MatchupState* state, const TeamData* teamData, const PointerState* pointer, const ScreenGeometry* screen,
    Language lang, ResourceManager* rm
);

#endif /* MATCHUP_MENU_H */
