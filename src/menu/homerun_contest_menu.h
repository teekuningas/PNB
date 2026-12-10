#ifndef HOMERUN_CONTEST_MENU_H
#define HOMERUN_CONTEST_MENU_H

#include "menu_types.h"
#include "resource_manager.h"
#include "key_states.h"
#include "pointer_state.h"
#include "team_data.h"
#include "match_labels.h"
#include "render.h"

// Initialize a home-run contest line-up for one team (`team` is its roster, at `team_index` in the match's
// rosters), already holding the suggested picks: the strongest hitters bat, the fastest of the rest run.
void init_homerun_contest_state(
    HomerunContestState* state, const TeamData* team, int team_index, TeamControlMode player_control, int choiceCount
);

// Update function for a home-run contest stage. Returns next MenuStage.
MenuStage update_homerun_contest_menu(
    HomerunContestState* state, const KeyStates* keyStates, const PointerState* pointer, MenuStage currentStage,
    GameSetup* gameSetup
);

// Draw function for a home-run contest stage
void draw_homerun_contest_menu(
    const HomerunContestState* state, int slot, const MatchTeams* teams, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
);

#endif // HOMERUN_CONTEST_MENU_H