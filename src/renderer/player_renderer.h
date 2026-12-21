#ifndef PLAYER_RENDERER_H
#define PLAYER_RENDERER_H

#include "body_view.h"
#include "render.h"
#include "rules_state.h"
#include "team_data.h"
#include "world.h"

// Make the players' meshes from the bodies the app lends, which must outlive the renderer; once, however often a match
// screen opens.
void init_player_renderer(const BodyData* bodies);

// Synthesize/cache and return the GPU kit texture for `side` (0 or 1) of a matchup between
// `team0_idx` and `team1_idx`, resolving kit clashes automatically for `side == 1`.
RenderTexture player_renderer_get_team_texture(
    const TeamData* teams, int num_teams, int team0_idx, int team1_idx, int side, int is_joker
);

// Return the cached striped referee kit texture synthesized on the standard player UV atlas.
RenderTexture player_renderer_get_referee_texture(void);

// Draw a bare-handed or gloved standing figure at (x, z) with its planar shadow.
void player_renderer_draw_standing(RenderTexture tex, BodyDress dress, float x, float z, float face_x, float face_z);

// Draw a resting player in the same dugout spot the team walks to.
void player_renderer_draw_in_dugout(RenderTexture tex, BodyDress dress, int side, int slot);

// Draw one figure celebrating, the `who`-th of TOTAL_PLAYERS, on the celebration's clock, as a winner in
// his ring does (body_celebration_moment), at (x, z) with its planar shadow.
void player_renderer_draw_celebrating(
    RenderTexture tex, BodyDress dress, int who, int celebration_ticks, float x, float z, float face_x, float face_z
);

// Draw every player: posed between the last two ticks, in the team's kit, with its shadow and a controlled fielder's
// halo, `halo_size` times its size on a 1080p desktop.
void draw_player_renderer(
    const MatchSession* match, const Scoreboard* scoreboard, const TeamData* teams, int num_teams,
    const BodyView* bodies, Vector3D referee_watches, double alpha, bool settled_dugouts, float halo_size
);

void clean_player_renderer(void);

#endif /* PLAYER_RENDERER_H */
