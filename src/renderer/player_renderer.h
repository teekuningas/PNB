#ifndef PLAYER_RENDERER_H
#define PLAYER_RENDERER_H

#include "player_view.h"
#include "render.h"
#include "rules_state.h"
#include "team_data.h"
#include "world.h"
#include "../core/resource_manager.h"

int init_player_renderer(ResourceManager* rm);

// Synthesize/cache and return the GPU kit texture for `side` (0 or 1) of a matchup between
// `team0_idx` and `team1_idx`, resolving kit clashes automatically for `side == 1`.
RenderTexture player_renderer_get_team_texture(
    const TeamData* teams, int num_teams, int team0_idx, int team1_idx, int side, int is_joker
);

// Return the cached striped referee kit texture synthesized on the standard player UV atlas.
RenderTexture player_renderer_get_referee_texture(void);

// Draw one standing bare-handed figure (captain, referee, or champion) at (x, z) with its planar shadow.
void player_renderer_draw_standing(RenderTexture tex, float x, float z, float face_x, float face_z);

// Draw every player: pose, data-driven team kit, ground shadow, and controlled-fielder halo.
void draw_player_renderer(
    const MatchSession* match, const Scoreboard* scoreboard, const TeamData* teams, int num_teams,
    const PlayerView* players, Vector3D referee_watches, double alpha
);

int clean_player_renderer(void);

#endif /* PLAYER_RENDERER_H */
