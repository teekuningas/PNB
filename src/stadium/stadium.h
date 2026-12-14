#ifndef STADIUM_H
#define STADIUM_H

// Standalone client-only stadium renderer: crisp terracotta sand, mowed Nordic grass, 3D chalk lines,
// pitching plate, horseshoe grandstand, low outfield boards, live scoreboard, flags, forest, lake,
// traditional wooden church, and a single-draw-call GPU-animated crowd.
// Owns all of its GPU resources explicitly and never couples to the simulation engine.

#include "field.h"
#include "mat4.h"
#include "render.h"
#include "resource_manager.h"
#include "stadium_layout.h"
#include "stadium_textures.h"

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
    RenderCrowdMesh crowd_mesh;

    Mat4 plate_transform;
    StadiumScoreboardData last_scoreboard;
    int scoreboard_valid;
} Stadium;

typedef struct {
    StadiumScoreboardData scoreboard;
    CrowdMood mood;
} StadiumDrawParams;

int stadium_init(Stadium* stadium, const FieldPositions* field, ResourceManager* rm);
void stadium_draw(Stadium* stadium, const StadiumDrawParams* params);
void stadium_clean(Stadium* stadium);

#endif /* STADIUM_H */
