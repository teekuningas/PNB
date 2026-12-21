#ifndef STADIUM_H
#define STADIUM_H

// Standalone client-only stadium renderer: crisp terracotta sand, mowed Nordic grass, 3D chalk lines,
// pitching plate, horseshoe grandstand, low outfield boards, live scoreboard, flags, forest, lake,
// traditional wooden church, and a single-draw-call GPU-animated crowd.
// Owns all of its GPU resources explicitly and never couples to the simulation engine.

#include "field.h"
#include "i18n.h"
#include "mat4.h"
#include "render.h"
#include "resource_manager.h"
#include "crowd.h"
#include "stadium_layout.h"
#include "stadium_textures.h"
#include "team_data.h"

typedef struct {
    int initialized;

    RenderTexture sand_tex;
    RenderTexture grass_tex;
    RenderTexture chalk_tex;
    RenderTexture plate_tex;
    RenderTexture palette_tex;
    RenderTexture scoreboard_tex;
    RenderTexture flag_tex;

    RenderMesh sand_mesh;
    RenderMesh grass_mesh;
    RenderMesh lines_mesh;
    RenderMesh plate_mesh; // borrowed from ResourceManager
    RenderMesh arch_mesh;
    RenderMesh shadow_mesh;
    RenderMesh landscape_mesh;
    RenderMesh scoreboard_face_mesh;
    RenderMesh flag_mesh;
    RenderMesh trophy_mesh;
    RenderCrowdMesh crowd_mesh;
    CrowdAudience audience;

    Mat4 plate_transform;
    StadiumScoreboardData last_scoreboard;
    int scoreboard_valid;
} Stadium;

typedef struct {
    StadiumScoreboardData scoreboard;
    CrowdMood mood;
} StadiumDrawParams;

typedef struct {
    Vector3D eye;
    Vector3D target;
    float sky_time;
    StadiumScoreboardData scoreboard;
    CrowdMood mood;
} StadiumBackdropParams;

// Resolve club kit colours (including automatic clash resolution for side 1) into scoreboard/crowd params.
StadiumScoreboardData stadium_scoreboard_for_matchup(
    const TeamData* teams, int num_teams, int team0_idx, int team1_idx, int runs0, int runs1, Language lang
);

int stadium_init(Stadium* stadium, const FieldPositions* field, ResourceManager* rm);
void stadium_draw(Stadium* stadium, const StadiumDrawParams* params);
// Draw sky dome + sunlit stadium as a standalone 3D backdrop for ceremonial menus; leaves 3D mode active.
// Returns 1 if drawn, 0 if the stadium is NULL or not yet initialized.
int stadium_draw_backdrop(Stadium* stadium, const StadiumBackdropParams* params, const ScreenGeometry* screen);
// How long the championship trophy takes to appear: from that many seconds on it simply stands there.
#define STADIUM_TROPHY_ARRIVAL_SECONDS 2.4f

// Draw the championship trophy standing on the ground at (x, z), lit and shadowed like the ground around it,
// `seconds` after it appeared: it grows out of nothing in a golden shimmer, turning once as it comes to rest.
void stadium_draw_trophy(const Stadium* stadium, float x, float z, float seconds);
void stadium_clean(Stadium* stadium);

#endif /* STADIUM_H */
