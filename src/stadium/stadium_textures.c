#include "stadium_textures.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "foundation.h"

static unsigned char clamp_u8(float v)
{
    if (v <= 0.0f) return 0u;
    if (v >= 255.0f) return 255u;
    return (unsigned char)(v + 0.5f);
}

static unsigned int hash2(int x, int y, unsigned int seed)
{
    unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static float hash2_unit(int x, int y, unsigned int seed)
{
    return (float)(hash2(x, y, seed) & 0xFFFFu) / 65535.0f;
}

// Tileable 2D value noise with period `period` in both axes.
static float periodic_noise(float u, float v, int period, unsigned int seed)
{
    float fx = u * (float)period;
    float fy = v * (float)period;
    int ix = (int)floorf(fx);
    int iy = (int)floorf(fy);
    float tx = fx - (float)ix;
    float ty = fy - (float)iy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);

    int x0 = ((ix % period) + period) % period;
    int y0 = ((iy % period) + period) % period;
    int x1 = (x0 + 1) % period;
    int y1 = (y0 + 1) % period;

    float a = hash2_unit(x0, y0, seed);
    float b = hash2_unit(x1, y0, seed);
    float c = hash2_unit(x0, y1, seed);
    float d = hash2_unit(x1, y1, seed);
    float ab = a + (b - a) * tx;
    float cd = c + (d - c) * tx;
    return ab + (cd - ab) * ty;
}

static void put_px(unsigned char* rgba, int width, int x, int y, float r, float g, float b, float a)
{
    size_t idx = ((size_t)y * (size_t)width + (size_t)x) * 4u;
    rgba[idx + 0] = clamp_u8(r);
    rgba[idx + 1] = clamp_u8(g);
    rgba[idx + 2] = clamp_u8(b);
    rgba[idx + 3] = clamp_u8(a);
}

void stadium_swatch_uv(StadiumSwatch swatch, float* u0, float* v0, float* u1, float* v1)
{
    int idx = (int)swatch;
    int col = idx % STADIUM_PALETTE_GRID;
    int row = idx / STADIUM_PALETTE_GRID;
    const float cell = 1.0f / (float)STADIUM_PALETTE_GRID;
    const float pad = cell * 0.08f; // generous inset so mipmap filtering never bleeds across cells
    if (u0) *u0 = (float)col * cell + pad;
    if (u1) *u1 = (float)(col + 1) * cell - pad;
    if (v0) *v0 = (float)row * cell + pad;
    if (v1) *v1 = (float)(row + 1) * cell - pad;
}

void stadium_tex_generate_sand(unsigned char* rgba, int size)
{
    if (rgba == NULL || size <= 0) return;

    for (int y = 0; y < size; y++) {
        float v = (float)y / (float)size;
        for (int x = 0; x < size; x++) {
            float u = (float)x / (float)size;
            // Layered periodic noise: gentle raked variation + subtle sand patchiness + crisp mineral grain.
            float broad = periodic_noise(u, v, 8, 11u) - 0.5f;
            float mid = periodic_noise(u, v, 24, 29u) - 0.5f;
            float rake = sinf(v * 2.0f * (float)PI * 16.0f + broad * 1.4f) * 0.5f;
            float fine = hash2_unit(x, y, 73u) - 0.5f;
            float sparkle = (hash2_unit(x, y, 131u) > 0.965f) ? 1.0f : 0.0f;

            // Sun-warmed Finnish terracotta sand turf (Saarikenttä clay-red warmth, crisp & clean).
            float shift = broad * 18.0f + mid * 11.0f + rake * 3.5f + fine * 16.0f + sparkle * 22.0f;
            float r = 186.0f + shift;
            float g = 104.0f + shift * 0.68f + broad * 4.0f;
            float b = 68.0f + shift * 0.52f;
            put_px(rgba, size, x, y, r, g, b, 255.0f);
        }
    }
}

void stadium_tex_generate_grass(unsigned char* rgba, int size)
{
    if (rgba == NULL || size <= 0) return;

    for (int y = 0; y < size; y++) {
        float v = (float)y / (float)size;
        for (int x = 0; x < size; x++) {
            float u = (float)x / (float)size;
            // Subtle alternating mowed-lawn stripes (4 bands per tile) + fine summer meadow grain.
            float stripe = sinf(u * 2.0f * (float)PI * 2.0f);
            float stripe_soft = stripe / (0.35f + fabsf(stripe)); // softened square wave
            float broad = periodic_noise(u, v, 8, 211u) - 0.5f;
            float mid = periodic_noise(u, v, 32, 223u) - 0.5f;
            float fine = hash2_unit(x, y, 257u) - 0.5f;

            float shade = stripe_soft * 8.0f + broad * 15.0f + mid * 9.0f + fine * 13.0f;
            float r = 92.0f + shade * 0.85f;
            float g = 152.0f + shade * 1.08f;
            float b = 56.0f + shade * 0.55f;
            put_px(rgba, size, x, y, r, g, b, 255.0f);
        }
    }
}

void stadium_tex_generate_chalk(unsigned char* rgba, int width, int height)
{
    if (rgba == NULL || width <= 0 || height <= 0) return;

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            // Paint the crisp chalk stripe in the middle 25% of the ribbon (|u - 0.5| <= 0.125) and keep
            // the outer 75% transparent with matching chalk RGB. Geometry quads are 4x the physical chalk
            // width so far horizontal lines span >1 screen pixel vertically and hardware mipmapping produces
            // continuous, antialiased coverage with zero sub-pixel dashing or dark fringe bleed.
            float u = ((float)x + 0.5f) / (float)width;
            float dist_center = fabsf(u - 0.5f);
            float t = (0.145f - dist_center) / 0.040f;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            float smooth = t * t * (3.0f - 2.0f * t);
            float grain = (hash2_unit(x, y, 311u) - 0.5f) * 5.0f;
            put_px(rgba, width, x, y, 248.0f + grain, 246.0f + grain, 238.0f + grain, smooth * 248.0f);
        }
    }
}

void stadium_tex_generate_plate(unsigned char* rgba, int size)
{
    if (rgba == NULL || size <= 0) return;

    for (int y = 0; y < size; y++) {
        float ny = ((float)y + 0.5f) / (float)size * 2.0f - 1.0f;
        for (int x = 0; x < size; x++) {
            float nx = ((float)x + 0.5f) / (float)size * 2.0f - 1.0f;
            float r = sqrtf(nx * nx + ny * ny);
            float grain = (hash2_unit(x, y, 401u) - 0.5f) * 5.0f;
            float rim = (r > 0.82f) ? ((r - 0.82f) / 0.18f) : 0.0f;
            if (rim > 1.0f) rim = 1.0f;
            // Clean white rubber top with a subtle bevelled inner ring and faint sand dust on the outer edge.
            float ring = (fabsf(r - 0.72f) < 0.03f) ? -10.0f : 0.0f;
            float cr = 246.0f + grain + ring - rim * 22.0f;
            float cg = 244.0f + grain + ring - rim * 34.0f;
            float cb = 238.0f + grain + ring - rim * 44.0f;
            put_px(rgba, size, x, y, cr, cg, cb, 255.0f);
        }
    }
}

static void fill_swatch_base(
    unsigned char* rgba, int size, StadiumSwatch swatch, float r, float g, float b, float grain_amp,
    int horizontal_slats, unsigned int seed
)
{
    const int cell = size / STADIUM_PALETTE_GRID;
    const int col = (int)swatch % STADIUM_PALETTE_GRID;
    const int row = (int)swatch / STADIUM_PALETTE_GRID;
    const int x0 = col * cell;
    const int y0 = row * cell;

    for (int ly = 0; ly < cell; ly++) {
        float slat = 0.0f;
        if (horizontal_slats > 0) {
            int band = (ly * horizontal_slats) % cell;
            slat = (band < horizontal_slats) ? -14.0f : ((band < horizontal_slats * 2) ? 6.0f : 0.0f);
        }
        for (int lx = 0; lx < cell; lx++) {
            float n = (hash2_unit(lx + x0, ly + y0, seed) - 0.5f) * grain_amp;
            put_px(rgba, size, x0 + lx, y0 + ly, r + n + slat, g + n + slat, b + n + slat, 255.0f);
        }
    }
}

static void fill_birch_bark_swatch(unsigned char* rgba, int size, StadiumSwatch swatch)
{
    const int cell = size / STADIUM_PALETTE_GRID;
    const int col = (int)swatch % STADIUM_PALETTE_GRID;
    const int row = (int)swatch / STADIUM_PALETTE_GRID;
    const int x0 = col * cell;
    const int y0 = row * cell;

    for (int ly = 0; ly < cell; ly++) {
        for (int lx = 0; lx < cell; lx++) {
            float n = (hash2_unit(lx, ly, 521u) - 0.5f) * 8.0f;
            float r = 238.0f + n;
            float g = 234.0f + n;
            float b = 224.0f + n;
            // Iconic Finnish silver birch horizontal dark lenticel dashes.
            unsigned int h = hash2(lx / 7, ly / 2, 541u);
            if ((ly % 5 == 1) && (h % 9u == 0u)) {
                r = 56.0f;
                g = 52.0f;
                b = 48.0f;
            }
            put_px(rgba, size, x0 + lx, y0 + ly, r, g, b, 255.0f);
        }
    }
}

static void fill_lake_swatch(unsigned char* rgba, int size, StadiumSwatch swatch)
{
    const int cell = size / STADIUM_PALETTE_GRID;
    const int col = (int)swatch % STADIUM_PALETTE_GRID;
    const int row = (int)swatch / STADIUM_PALETTE_GRID;
    const int x0 = col * cell;
    const int y0 = row * cell;

    for (int ly = 0; ly < cell; ly++) {
        float v = (float)ly / (float)cell;
        float ripple = sinf(v * 2.0f * (float)PI * 6.0f) * 6.0f;
        for (int lx = 0; lx < cell; lx++) {
            float glint = (hash2_unit(lx / 4, ly, 607u) > 0.91f) ? 18.0f : 0.0f;
            float r = 74.0f + ripple * 0.6f + glint;
            float g = 136.0f + ripple * 0.8f + glint;
            float b = 188.0f + ripple + glint * 0.8f;
            put_px(rgba, size, x0 + lx, y0 + ly, r, g, b, 255.0f);
        }
    }
}

static void fill_church_window_swatch(unsigned char* rgba, int size, StadiumSwatch swatch)
{
    const int cell = size / STADIUM_PALETTE_GRID;
    const int col = (int)swatch % STADIUM_PALETTE_GRID;
    const int row = (int)swatch / STADIUM_PALETTE_GRID;
    const int x0 = col * cell;
    const int y0 = row * cell;

    for (int ly = 0; ly < cell; ly++) {
        for (int lx = 0; lx < cell; lx++) {
            int border = (lx < 5 || lx >= cell - 5 || ly < 5 || ly >= cell - 5);
            int mullion = (abs(lx - cell / 2) <= 1 || abs(ly - cell / 3) <= 1 || abs(ly - (2 * cell) / 3) <= 1);
            if (border || mullion) {
                put_px(rgba, size, x0 + lx, y0 + ly, 240.0f, 236.0f, 224.0f, 255.0f);
            } else {
                float grad = (float)ly / (float)cell * 18.0f;
                put_px(rgba, size, x0 + lx, y0 + ly, 36.0f + grad, 52.0f + grad, 74.0f + grad, 255.0f);
            }
        }
    }
}

static void fill_board_swatch(
    unsigned char* rgba, int size, StadiumSwatch swatch, float bg_r, float bg_g, float bg_b, float ac_r, float ac_g,
    float ac_b, int motif
)
{
    const int cell = size / STADIUM_PALETTE_GRID;
    const int col = (int)swatch % STADIUM_PALETTE_GRID;
    const int row = (int)swatch / STADIUM_PALETTE_GRID;
    const int x0 = col * cell;
    const int y0 = row * cell;

    for (int ly = 0; ly < cell; ly++) {
        float v = (float)ly / (float)cell;
        for (int lx = 0; lx < cell; lx++) {
            float u = (float)lx / (float)cell;
            float r = bg_r;
            float g = bg_g;
            float b = bg_b;
            // Clean white framing bar top & bottom like classic wooden ballpark boards.
            if (v < 0.14f || v > 0.86f) {
                r = 242.0f;
                g = 240.0f;
                b = 230.0f;
            } else if (motif == 0 && fabsf(v - 0.5f) < 0.14f) {
                // Horizontal stadium stripe
                r = ac_r;
                g = ac_g;
                b = ac_b;
            } else if (motif == 1 && (u > 0.18f && u < 0.82f) && (fabsf(v - 0.5f) < 0.18f)) {
                // Clean graphic badge block
                r = ac_r;
                g = ac_g;
                b = ac_b;
            } else if (motif == 2 && fabsf((u - 0.5f) * 1.4f + (v - 0.5f)) < 0.22f) {
                // Diagonal Finnish sports sash
                r = ac_r;
                g = ac_g;
                b = ac_b;
            }
            float n = (hash2_unit(lx + x0, ly + y0, 701u + (unsigned int)swatch) - 0.5f) * 5.0f;
            put_px(rgba, size, x0 + lx, y0 + ly, r + n, g + n, b + n, 255.0f);
        }
    }
}

static void fill_wood_fence_swatch(unsigned char* rgba, int size, StadiumSwatch swatch)
{
    const int cell = size / STADIUM_PALETTE_GRID;
    const int col = (int)swatch % STADIUM_PALETTE_GRID;
    const int row = (int)swatch / STADIUM_PALETTE_GRID;
    const int x0 = col * cell;
    const int y0 = row * cell;
    const int plank_w = (cell >= 16) ? (cell / 8) : 2;

    // Warm sunlit vertical pine planks — a clean, live-lit homage to original PNB's iconic wooden fence.
    for (int ly = 0; ly < cell; ly++) {
        for (int lx = 0; lx < cell; lx++) {
            int plank = lx / plank_w;
            int local_x = lx % plank_w;
            float plank_tone = (hash2_unit(plank, 13, 811u) - 0.5f) * 18.0f;
            float seam = (local_x == 0) ? -28.0f : (local_x == 1 ? 8.0f : 0.0f);
            float grain = sinf((float)ly * 0.35f + (float)plank * 2.1f) * 4.0f +
                          (hash2_unit(lx + x0, ly + y0, 823u) - 0.5f) * 7.0f;
            float r = 212.0f + plank_tone + seam + grain;
            float g = 176.0f + plank_tone * 0.88f + seam * 0.85f + grain * 0.85f;
            float b = 120.0f + plank_tone * 0.72f + seam * 0.70f + grain * 0.65f;
            put_px(rgba, size, x0 + lx, y0 + ly, r, g, b, 255.0f);
        }
    }
}

void stadium_tex_generate_palette(unsigned char* rgba, int size)
{
    if (rgba == NULL || size < STADIUM_PALETTE_GRID * 8) return;
    memset(rgba, 255, (size_t)size * (size_t)size * 4u);

    // Row 0: Stadium architecture
    fill_swatch_base(rgba, size, SWATCH_TIMBER_LIGHT, 206.0f, 164.0f, 108.0f, 12.0f, 8, 101u);
    fill_swatch_base(rgba, size, SWATCH_TIMBER_DARK, 124.0f, 88.0f, 54.0f, 12.0f, 6, 102u);
    fill_swatch_base(rgba, size, SWATCH_CONCRETE, 196.0f, 194.0f, 186.0f, 10.0f, 0, 103u);
    fill_swatch_base(rgba, size, SWATCH_ROOF_SLATE, 56.0f, 62.0f, 70.0f, 8.0f, 10, 104u);
    fill_swatch_base(rgba, size, SWATCH_SEAT_RED, 186.0f, 54.0f, 44.0f, 8.0f, 0, 105u);
    fill_swatch_base(rgba, size, SWATCH_SEAT_CHARCOAL, 66.0f, 72.0f, 78.0f, 8.0f, 0, 106u);
    fill_swatch_base(rgba, size, SWATCH_STEEL_DARK, 44.0f, 50.0f, 54.0f, 6.0f, 0, 107u);
    fill_swatch_base(rgba, size, SWATCH_WHITE_PAINT, 242.0f, 240.0f, 234.0f, 5.0f, 0, 108u);

    // Row 1: Finnish forest & lake
    fill_swatch_base(rgba, size, SWATCH_PINE_BARK, 114.0f, 72.0f, 44.0f, 16.0f, 0, 109u);
    fill_swatch_base(rgba, size, SWATCH_PINE_DARK, 36.0f, 82.0f, 44.0f, 14.0f, 0, 110u);
    fill_swatch_base(rgba, size, SWATCH_PINE_MID, 54.0f, 108.0f, 52.0f, 14.0f, 0, 111u);
    fill_birch_bark_swatch(rgba, size, SWATCH_BIRCH_BARK);
    fill_swatch_base(rgba, size, SWATCH_BIRCH_LEAF_BRIGHT, 118.0f, 174.0f, 66.0f, 14.0f, 0, 113u);
    fill_swatch_base(rgba, size, SWATCH_BIRCH_LEAF_MID, 84.0f, 144.0f, 54.0f, 14.0f, 0, 114u);
    fill_lake_swatch(rgba, size, SWATCH_LAKE_WATER);
    fill_swatch_base(rgba, size, SWATCH_SHORE_GRASS, 104.0f, 150.0f, 62.0f, 12.0f, 0, 116u);

    // Row 2: Traditional Finnish wooden church & distant horizon
    fill_swatch_base(rgba, size, SWATCH_CHURCH_WALL, 224.0f, 212.0f, 172.0f, 8.0f, 12, 117u);
    fill_swatch_base(rgba, size, SWATCH_CHURCH_TRIM, 152.0f, 134.0f, 98.0f, 8.0f, 0, 118u);
    fill_swatch_base(rgba, size, SWATCH_CHURCH_ROOF, 58.0f, 56.0f, 58.0f, 10.0f, 14, 119u);
    fill_church_window_swatch(rgba, size, SWATCH_CHURCH_WINDOW);
    fill_swatch_base(rgba, size, SWATCH_GOLD_FINIAL, 232.0f, 192.0f, 76.0f, 6.0f, 0, 121u);
    fill_swatch_base(rgba, size, SWATCH_SCOREBOARD_BACK, 34.0f, 40.0f, 42.0f, 5.0f, 0, 122u);
    fill_swatch_base(rgba, size, SWATCH_EMB_GRASS, 86.0f, 140.0f, 54.0f, 12.0f, 0, 123u);
    fill_swatch_base(rgba, size, SWATCH_DISTANT_HILL, 58.0f, 102.0f, 66.0f, 10.0f, 0, 124u);

    // Row 3: Classic PNB wooden fence & calm PNB-palette boards (forest-ink, sage-parchment, meadow-lime)
    fill_board_swatch(rgba, size, SWATCH_BOARD_FOREST, 30.0f, 56.0f, 28.0f, 184.0f, 239.0f, 101.0f, 0);
    fill_board_swatch(rgba, size, SWATCH_BOARD_CREAM, 228.0f, 242.0f, 190.0f, 30.0f, 51.0f, 21.0f, 1);
    fill_board_swatch(rgba, size, SWATCH_BOARD_MEADOW, 172.0f, 224.0f, 88.0f, 30.0f, 51.0f, 21.0f, 0);
    fill_wood_fence_swatch(rgba, size, SWATCH_WOOD_FENCE);
}

void stadium_tex_generate_finnish_flag(unsigned char* rgba, int width, int height)
{
    if (rgba == NULL || width <= 0 || height <= 0) return;

    for (int y = 0; y < height; y++) {
        float v = ((float)y + 0.5f) / (float)height;
        for (int x = 0; x < width; x++) {
            float u = ((float)x + 0.5f) / (float)width;
            float shade = 1.0f + sinf(u * 3.0f * (float)PI) * 0.05f;
            // Official Finnish flag proportions: 11x18, blue cross 3 units wide at hoist offset 5..8.
            int in_h = (v >= 4.0f / 11.0f && v <= 7.0f / 11.0f);
            int in_v = (u >= 5.0f / 18.0f && u <= 8.0f / 18.0f);
            if (in_h || in_v) {
                put_px(rgba, width, x, y, 16.0f * shade, 68.0f * shade, 148.0f * shade, 255.0f);
            } else {
                put_px(rgba, width, x, y, 246.0f * shade, 246.0f * shade, 244.0f * shade, 255.0f);
            }
        }
    }
}

// Compact 5x7 uppercase bitmap glyphs for the live far-end scoreboard (A-Z, 0-9, '.', '-').
static void glyph_5x7(char ch, unsigned char rows[7])
{
    static const unsigned char BLANK[7] = {0, 0, 0, 0, 0, 0, 0};
    static const unsigned char DIGITS[10][7] = {
        {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, // 0
        {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, // 1
        {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}, // 2
        {0x1F, 0x02, 0x04, 0x06, 0x01, 0x11, 0x0E}, // 3
        {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, // 4
        {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, // 5
        {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, // 6
        {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, // 7
        {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, // 8
        {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, // 9
    };
    static const unsigned char LETTERS[26][7] = {
        {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, // A
        {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}, // B
        {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, // C
        {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}, // D
        {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, // E
        {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}, // F
        {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, // G
        {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, // H
        {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, // I
        {0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C}, // J
        {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}, // K
        {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}, // L
        {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, // M
        {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}, // N
        {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, // O
        {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}, // P
        {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}, // Q
        {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}, // R
        {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}, // S
        {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, // T
        {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, // U
        {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}, // V
        {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}, // W
        {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}, // X
        {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}, // Y
        {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}, // Z
    };
    static const unsigned char DOT[7] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C};
    static const unsigned char DASH[7] = {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00};

    if (ch >= '0' && ch <= '9') {
        memcpy(rows, DIGITS[ch - '0'], 7);
    } else if (ch >= 'A' && ch <= 'Z') {
        memcpy(rows, LETTERS[ch - 'A'], 7);
    } else if (ch >= 'a' && ch <= 'z') {
        memcpy(rows, LETTERS[ch - 'a'], 7);
    } else if (ch == '.') {
        memcpy(rows, DOT, 7);
    } else if (ch == '-') {
        memcpy(rows, DASH, 7);
    } else {
        memcpy(rows, BLANK, 7);
    }
}

static void sb_fill_rect(unsigned char* rgba, int w, int h, int x0, int y0, int rw, int rh, float r, float g, float b)
{
    for (int dy = 0; dy < rh; dy++) {
        int py = h - 1 - (y0 + dy); // top-down y0 -> OpenGL bottom-up row
        if (py < 0 || py >= h) continue;
        for (int dx = 0; dx < rw; dx++) {
            int px = x0 + dx;
            if (px < 0 || px >= w) continue;
            put_px(rgba, w, px, py, r, g, b, 255.0f);
        }
    }
}

static void sb_draw_text_centered(
    unsigned char* rgba, int w, int h, const char* text, int cx, int top_y, int scale, float r, float g, float b
)
{
    if (text == NULL) return;
    int len = (int)strlen(text);
    if (len <= 0) return;
    int total_w = len * 6 * scale - scale;
    int start_x = cx - total_w / 2;

    for (int i = 0; i < len; i++) {
        unsigned char rows[7];
        glyph_5x7(text[i], rows);
        int gx = start_x + i * 6 * scale;
        for (int ry = 0; ry < 7; ry++) {
            for (int rx = 0; rx < 5; rx++) {
                if ((rows[ry] >> (4 - rx)) & 1u) {
                    sb_fill_rect(rgba, w, h, gx + rx * scale, top_y + ry * scale, scale, scale, r, g, b);
                }
            }
        }
    }
}

void stadium_tex_draw_scoreboard(unsigned char* rgba, int width, int height, const StadiumScoreboardData* data)
{
    if (rgba == NULL || width < 64 || height < 32 || data == NULL) return;

    // Deep charcoal Finnish ballpark LED board with crisp forest-slate frame.
    sb_fill_rect(rgba, width, height, 0, 0, width, height, 28.0f, 34.0f, 36.0f);
    sb_fill_rect(rgba, width, height, 4, 4, width - 8, height - 8, 18.0f, 22.0f, 24.0f);

    // Subtle header band and vertical divider.
    int header_h = (height * 28) / 128;
    sb_fill_rect(rgba, width, height, 6, 6, width - 12, header_h, 30.0f, 44.0f, 32.0f);
    sb_fill_rect(rgba, width, height, width / 2 - 1, header_h + 10, 2, height - header_h - 32, 56.0f, 64.0f, 62.0f);

    // Team colour strips under the header matching each club's kit.
    int strip_y = header_h + 8;
    int strip_h = 5;
    sb_fill_rect(
        rgba, width, height, 10, strip_y, width / 2 - 16, strip_h, (float)data->team_primary[0].r,
        (float)data->team_primary[0].g, (float)data->team_primary[0].b
    );
    sb_fill_rect(
        rgba, width, height, width / 2 + 6, strip_y, width / 2 - 16, strip_h, (float)data->team_primary[1].r,
        (float)data->team_primary[1].g, (float)data->team_primary[1].b
    );

    const char* home_lbl = (data->lang == LANG_EN) ? "HOME" : "KOTI";
    const char* away_lbl = (data->lang == LANG_EN) ? "AWAY" : "VIERAS";
    int hdr_scale = (width >= 200) ? 2 : 1;
    int hdr_y = 6 + (header_h - 7 * hdr_scale) / 2;
    sb_draw_text_centered(rgba, width, height, home_lbl, width / 4, hdr_y, hdr_scale, 244.0f, 244.0f, 234.0f);
    sb_draw_text_centered(rgba, width, height, away_lbl, (3 * width) / 4, hdr_y, hdr_scale, 244.0f, 244.0f, 234.0f);

    // Large glowing warm amber-gold score digits (like Saarikenttä's iconic scoreboard!).
    char s0[12];
    char s1[12];
    int r0 = (data->runs[0] < 0) ? 0 : (data->runs[0] > 99 ? 99 : data->runs[0]);
    int r1 = (data->runs[1] < 0) ? 0 : (data->runs[1] > 99 ? 99 : data->runs[1]);
    snprintf(s0, sizeof(s0), "%d", r0);
    snprintf(s1, sizeof(s1), "%d", r1);

    int digit_scale = (width >= 240) ? 7 : 3;
    int digit_y = strip_y + strip_h + 10;
    sb_draw_text_centered(rgba, width, height, s0, width / 4, digit_y, digit_scale, 255.0f, 214.0f, 74.0f);
    sb_draw_text_centered(rgba, width, height, s1, (3 * width) / 4, digit_y, digit_scale, 255.0f, 214.0f, 74.0f);

    // Bottom status bar: compact period & inning label.
    char phase_buf[16];
    switch (data->phase.kind) {
    case MATCH_PHASE_FIRST_PERIOD:
        snprintf(phase_buf, sizeof(phase_buf), (data->lang == LANG_EN) ? "P1 - %d" : "1J - %d", data->phase.inning);
        break;
    case MATCH_PHASE_SECOND_PERIOD:
        snprintf(phase_buf, sizeof(phase_buf), (data->lang == LANG_EN) ? "P2 - %d" : "2J - %d", data->phase.inning);
        break;
    case MATCH_PHASE_SUPER_INNING:
        snprintf(phase_buf, sizeof(phase_buf), (data->lang == LANG_EN) ? "SUPER" : "SUPER");
        break;
    case MATCH_PHASE_HOMERUN_CONTEST:
        snprintf(phase_buf, sizeof(phase_buf), (data->lang == LANG_EN) ? "CONTEST" : "KOTARI");
        break;
    }
    int foot_scale = (width >= 200) ? 2 : 1;
    int foot_y = height - 8 - 7 * foot_scale;
    sb_draw_text_centered(rgba, width, height, phase_buf, width / 2, foot_y, foot_scale, 183.0f, 237.0f, 82.0f);
}
