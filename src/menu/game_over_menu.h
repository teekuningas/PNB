#ifndef GAME_OVER_MENU_H
#define GAME_OVER_MENU_H

#include <stddef.h>
#include "i18n.h"
#include "key_states.h"
#include "pointer_state.h"
#include "tick_outputs.h"
#include "team_data.h"
#include "render.h"
#include "resource_manager.h"
#include "stadium.h"
#include "menu_types.h"

// Formats the Game Over victory headline: leads with the winning team's name, showing team
// number only on mirror matches (when both sides play the same club).
void game_over_format_headline(
    const GameConclusion* conclusion, const TeamData* teamData, int num_teams, Language lang, char* out, size_t out_size
);

// Any human pad, or the pointer, continues: an AI-vs-AI match a human is watching is never trapped here.
ScreenResult update_game_over_menu(const KeyStates* keyStates, const PointerState* pointer);

void draw_game_over_menu(
    const GameConclusion* conclusion, const TeamData* teamData, int num_teams, Stadium* stadium, float backdrop_seconds,
    const PointerState* pointer, const RenderState* rs, ResourceManager* rm
);

#endif /* GAME_OVER_MENU_H */
