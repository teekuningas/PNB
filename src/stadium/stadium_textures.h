#ifndef STADIUM_TEXTURES_H
#define STADIUM_TEXTURES_H

// Pure, GL-free procedural RGBA8 texture generators for PNB's Finnish summer stadium:
// terracotta sand court, mowed Nordic grass, feathered chalk lines, pitching plate,
// 8x8 low-poly material palette atlas, fluttering flags, and the live far-end scoreboard.

#include "i18n.h"
#include "rules_pure/match_phase.h"
#include "team_data.h"

#define STADIUM_PALETTE_GRID 8

typedef enum {
    // Row 0: Stadium architecture
    SWATCH_TIMBER_LIGHT = 0,
    SWATCH_TIMBER_DARK = 1,
    SWATCH_STAND_TIMBER = 2,
    SWATCH_ROOF_SLATE = 3,
    SWATCH_SEAT_RED = 4,
    SWATCH_SEAT_CHARCOAL = 5,
    SWATCH_STEEL_DARK = 6,
    SWATCH_WHITE_PAINT = 7,

    // Row 1: Finnish nature & lake
    SWATCH_PINE_BARK = 8,
    SWATCH_PINE_DARK = 9,
    SWATCH_PINE_MID = 10,
    SWATCH_BIRCH_BARK = 11,
    SWATCH_BIRCH_LEAF_BRIGHT = 12,
    SWATCH_BIRCH_LEAF_MID = 13,
    SWATCH_LAKE_WATER = 14,
    SWATCH_SHORE_GRASS = 15,

    // Row 2: Parish church & countryside accents
    SWATCH_CHURCH_WALL = 16,
    SWATCH_CHURCH_TRIM = 17,
    SWATCH_CHURCH_ROOF = 18,
    SWATCH_CHURCH_WINDOW = 19,
    SWATCH_GOLD_FINIAL = 20,
    SWATCH_SCOREBOARD_BACK = 21,
    SWATCH_EMB_GRASS = 22,
    SWATCH_DISTANT_HILL = 23,

    // Row 3: Classic PNB vertical wooden fence, painted timber & countryside gravel road
    SWATCH_BOARD_FOREST = 24,
    SWATCH_ROAD_GRAVEL = 25,
    SWATCH_ROAD_VERGE = 26,
    SWATCH_WOOD_FENCE = 27,
    SWATCH_WOOD_FENCE_WARM = 28,
} StadiumSwatch;

typedef struct {
    int runs[2];
    MatchPhase phase;
    Language lang;
    KitColor team_primary[2];
    KitColor team_accent[2];
} StadiumScoreboardData;

// Return padded UV bounds [u0, v0, u1, v1] inside the 8x8 palette atlas (avoiding mipmap bleed).
void stadium_swatch_uv(StadiumSwatch swatch, float* u0, float* v0, float* u1, float* v1);

// Procedural tileable RGBA8 surface generators (OpenGL bottom-up row order: row 0 = v=0).
void stadium_tex_generate_sand(unsigned char* rgba, int size);
void stadium_tex_generate_grass(unsigned char* rgba, int size);
void stadium_tex_generate_chalk(unsigned char* rgba, int width, int height);
void stadium_tex_generate_plate(unsigned char* rgba, int size);
void stadium_tex_generate_palette(unsigned char* rgba, int size);
void stadium_tex_generate_finnish_flag(unsigned char* rgba, int width, int height);
void stadium_tex_draw_scoreboard(unsigned char* rgba, int width, int height, const StadiumScoreboardData* data);

#endif /* STADIUM_TEXTURES_H */
