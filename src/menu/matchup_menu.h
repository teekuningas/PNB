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
#include "ui_scaffold.h"

#define MATCHUP_RULES_MAX 3

// The focus table: Team 1's list and Team 2's, Random, one per rule option, and Side Select.
enum {
    MATCHUP_FOCUS_LIST = 0,
    MATCHUP_FOCUS_RANDOM = 2,
    MATCHUP_FOCUS_RULE = 3,
    MATCHUP_FOCUS_NEXT = MATCHUP_FOCUS_RULE + MATCHUP_RULES_MAX,
    MATCHUP_FOCUS_COUNT
};

// Team 1 is always left of Team 2, however narrow the screen, so Left and Right mean the same on every device.
typedef struct {
    UiScaffold at;
    UiRect panel[2];
    UiRect head[2]; // whose list it is, and the club chosen
    UiScrollListSpec list[2];
    UiRect scout[2]; // empty where the list needs the height
    UiRect rule_label;
    UiRect rule[MATCHUP_RULES_MAX];
    UiRect random;
} MatchupLayout;
MatchupLayout matchup_layout(const MatchupState* state, const UiFrame* ui);

// Sets the screen up from the match being set up: its clubs, its length, and whether it is a contest.
void enter_matchup(MatchupState* state, const GameSetup* setup, int num_clubs);
// Leaves the clubs and the length in the setup.
void finish_matchup(const MatchupState* state, GameSetup* setup);
// Every human pad drives the screen. A team's list keeps Up and Down; choosing it, or Right from Team 2's, moves on.
ScreenResult update_matchup_menu(
    MatchupState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui,
    unsigned int* rng_seed
);
void draw_matchup_menu(
    const MatchupState* state, const TeamData* teamData, const PointerState* pointer, const UiFrame* ui,
    const ScreenGeometry* screen, Language lang, ResourceManager* rm
);

#endif /* MATCHUP_MENU_H */
