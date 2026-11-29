#ifndef GAME_OVER_MENU_H
#define GAME_OVER_MENU_H

#include "key_states.h"
#include "tick_outputs.h"
#include "team_data.h"
#include "render.h"
#include "resource_manager.h"
#include "menu_types.h"

// Updates the game over menu. Any human pad can dismiss the result screen,
// independent of team control — so an AI-vs-AI game a human is watching is not
// trapped here.
MenuStage update_game_over_menu(const GameConclusion* conclusion, const KeyStates* keyStates);

void draw_game_over_menu(
    const GameConclusion* conclusion, const TeamData* teamData, int num_teams, const RenderState* rs,
    ResourceManager* rm
);

#endif /* GAME_OVER_MENU_H */
