#ifndef PLAYER_RENDERER_H
#define PLAYER_RENDERER_H

#include "rules_state.h"
#include "world.h"
#include "player_view.h"
#include "../core/resource_manager.h"

int init_player_renderer(ResourceManager* rm);

// Draw every player: pose, team kit, ground shadow, and controlled-fielder marker.
void draw_player_renderer(
    const MatchSession* match, const Scoreboard* scoreboard, const PlayerView* players, double alpha
);

int clean_player_renderer(void);

#endif /* PLAYER_RENDERER_H */
