#ifndef GAME_FRAME_H
#define GAME_FRAME_H

#include "rules_state.h"
#include "world.h"
#include "session.h"
#include "menu_types.h"
#include "resource_manager.h"
#include "body_view.h"

int init_game_frame(StateInfo* stateInfo, ResourceManager* rm);
// One tick of the game, unless it is paused. Returns 1 if it ticked — the screen's clocks advance with the
// game and not with the screen, and only the tick knows whether it ran.
int update_game_frame(StateInfo* stateInfo, MenuInfo* menuInfo);
void draw_game_frame(
    const MatchSession* match, const Scoreboard* scoreboard, const TeamData* teams, int num_teams,
    const BodyView* bodies, Vector3D referee_watches, double alpha, bool settled_dugouts, float halo_size
);
int clean_game_frame(void);

#endif /* GAME_FRAME_H */
