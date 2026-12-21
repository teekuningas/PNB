#ifndef HUTUNKEITTO_MENU_H
#define HUTUNKEITTO_MENU_H

#include "i18n.h"
#include "menu_types.h"
#include "key_states.h"
#include "pointer_state.h"
#include "team_data.h"
#include "match_labels.h"
#include "resource_manager.h"
#include "stadium.h"
#include "render.h"

// Sets the toss up: a new toss of the bat, or (§11, before a super inning) the opening toss's winner choosing
// again, without a new toss.
void enter_hutunkeitto(HutunkeittoState* state, int toss, const GameSetup* setup);
// Leaves the winner and the side that bats first in the setup.
void finish_hutunkeitto(const HutunkeittoState* state, GameSetup* setup);
// The captains' own pads grip the bat and the winner's chooses; the toss is a minigame with its own controls.
ScreenResult update_hutunkeitto_menu(
    HutunkeittoState* state, const KeyStates* keyStates, const PointerState* pointer, const GameSetup* setup,
    unsigned int* rng_seed
);
void draw_hutunkeitto_menu(
    const HutunkeittoState* state, const MatchTeams* teams, TeamControlMode team1_control,
    TeamControlMode team2_control, int is_season_fixture, Stadium* stadium, float backdrop_seconds,
    const PointerState* pointer, const ScreenGeometry* screen, Language lang, ResourceManager* rm
);

#endif /* HUTUNKEITTO_MENU_H */
