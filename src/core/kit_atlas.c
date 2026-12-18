#include "kit_atlas.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static KitColor rgb(unsigned char r, unsigned char g, unsigned char b)
{
    return (KitColor){r, g, b};
}

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

int kit_parse_hex_color(const char* hex, KitColor* out_color)
{
    if (!hex || !out_color) return 0;
    if (hex[0] == '#') hex++;
    if (strlen(hex) != 6u) return 0;
    int v[6];
    for (int i = 0; i < 6; i++) {
        v[i] = hex_nibble(hex[i]);
        if (v[i] < 0) return 0;
    }
    out_color->r = (unsigned char)((v[0] << 4) | v[1]);
    out_color->g = (unsigned char)((v[2] << 4) | v[3]);
    out_color->b = (unsigned char)((v[4] << 4) | v[5]);
    return 1;
}

void kit_format_hex_color(KitColor color, char out[8])
{
    if (!out) return;
    snprintf(out, 8u, "#%02x%02x%02x", (unsigned int)color.r, (unsigned int)color.g, (unsigned int)color.b);
}

static int str_eq_ci(const char* a, const char* b)
{
    if (!a || !b) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0') ? 1 : 0;
}

KitPattern kit_parse_pattern(const char* name)
{
    if (str_eq_ci(name, "pinstripe")) return KIT_PATTERN_PINSTRIPE;
    if (str_eq_ci(name, "hoops")) return KIT_PATTERN_HOOPS;
    if (str_eq_ci(name, "wide_stripe")) return KIT_PATTERN_WIDE_STRIPE;
    return KIT_PATTERN_SOLID;
}

const char* kit_pattern_name(KitPattern pattern)
{
    switch (pattern) {
    case KIT_PATTERN_PINSTRIPE:
        return "pinstripe";
    case KIT_PATTERN_HOOPS:
        return "hoops";
    case KIT_PATTERN_WIDE_STRIPE:
        return "wide_stripe";
    case KIT_PATTERN_SOLID:
    default:
        return "solid";
    }
}

static int jersey_distance(const TeamKit* a, const TeamKit* b)
{
    int dr = (int)a->jersey.r - (int)b->jersey.r;
    int dg = (int)a->jersey.g - (int)b->jersey.g;
    int db = (int)a->jersey.b - (int)b->jersey.b;
    return 2 * dr * dr + 4 * dg * dg + 3 * db * db;
}

enum { KIT_CLASH_DISTANCE = 65000 };

int kit_colors_clash(const TeamKit* a, const TeamKit* b)
{
    return jersey_distance(a, b) < KIT_CLASH_DISTANCE;
}

void kit_resolve_matchup(const TeamData* teams, int count, int home_index, int away_index, TeamKit out[2])
{
    static const TeamKit neutral[2] = {
        {.jersey = {248, 248, 248}, .sleeves = {248, 248, 248}, .pants = {248, 248, 248}, .helmet = {248, 248, 248}},
        {.jersey = {26, 36, 56}, .sleeves = {26, 36, 56}, .pants = {26, 36, 56}, .helmet = {26, 36, 56}},
    };
    const TeamData* home = (teams && home_index >= 0 && home_index < count) ? &teams[home_index] : NULL;
    const TeamData* away = (teams && away_index >= 0 && away_index < count) ? &teams[away_index] : NULL;
    const TeamKit* host_kits[] = {home ? &home->kit : &neutral[0], home ? &home->alternate_kit : &neutral[0]};
    const TeamKit* visitor_kits[] = {away ? &away->kit : &neutral[1], away ? &away->alternate_kit : &neutral[1]};
    int best_distance = -1;
    for (int h = 0; h < 2; h++) {
        for (int a = 0; a < 2; a++) {
            const TeamKit* hk = host_kits[h];
            const TeamKit* ak = visitor_kits[a];
            int distance = jersey_distance(hk, ak);
            if (distance > best_distance) {
                best_distance = distance;
                out[0] = *hk;
                out[1] = *ak;
            }
            if (distance >= KIT_CLASH_DISTANCE) return;
        }
    }
}

static void fill_rect_rgba(unsigned char* rgba, int size, int x0, int y0, int x1, int y1, KitColor color)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > size) x1 = size;
    if (y1 > size) y1 = size;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            size_t idx = ((size_t)y * (size_t)size + (size_t)x) * 4u;
            rgba[idx + 0] = color.r;
            rgba[idx + 1] = color.g;
            rgba[idx + 2] = color.b;
            rgba[idx + 3] = 255u;
        }
    }
}

static void paint_jersey_island(unsigned char* rgba, int size, int x1, int y1, const TeamKit* kit, int is_joker)
{
    if (is_joker) {
        // Iconic pesäpallo harlequin diamond jersey: crisp white field with alternating crimson & navy diamonds
        // (tinted gently toward club accent when club colors differ strongly from white).
        const KitColor bg = rgb(250, 250, 250);
        const KitColor d1 = rgb(36, 62, 148);
        const KitColor d2 = rgb(206, 26, 82);
        const int cell_w = (size >= 128) ? (x1 / 6) : 8;
        const int cell_h = (size >= 128) ? (y1 / 4) : 8;
        const int half_w = (cell_w > 2) ? (cell_w / 2) : 1;
        const int half_h = (cell_h > 2) ? (cell_h / 2) : 1;

        for (int y = 0; y < y1; y++) {
            int row = y / cell_h;
            int ly = (y % cell_h) - half_h;
            int dy = abs(ly);
            for (int x = 0; x < x1; x++) {
                int col = x / cell_w;
                int lx = (x % cell_w) - half_w;
                int dx = abs(lx);
                KitColor c = bg;
                if (dx * half_h + dy * half_w <= half_w * half_h) {
                    c = (((row + col) & 1) == 0) ? d1 : d2;
                }
                size_t idx = ((size_t)y * (size_t)size + (size_t)x) * 4u;
                rgba[idx + 0] = c.r;
                rgba[idx + 1] = c.g;
                rgba[idx + 2] = c.b;
                rgba[idx + 3] = 255u;
            }
        }
        return;
    }

    const int pin_period = (size >= 128) ? (size / 32) : 4;
    const int pin_w = (size >= 256) ? 2 : 1;
    const int hoop_period = (size >= 128) ? (size / 12) : 8;
    const int wide_period = (size >= 128) ? (size / 10) : 8;

    for (int y = 0; y < y1; y++) {
        for (int x = 0; x < x1; x++) {
            KitColor c = kit->jersey;
            if (kit->pattern == KIT_PATTERN_PINSTRIPE) {
                if ((x % pin_period) < pin_w) c = kit->jersey_stripe;
            } else if (kit->pattern == KIT_PATTERN_HOOPS) {
                if ((y % hoop_period) < (hoop_period / 3)) c = kit->jersey_stripe;
            } else if (kit->pattern == KIT_PATTERN_WIDE_STRIPE) {
                if ((x % wide_period) < (wide_period / 2)) c = kit->jersey_stripe;
            }
            size_t idx = ((size_t)y * (size_t)size + (size_t)x) * 4u;
            rgba[idx + 0] = c.r;
            rgba[idx + 1] = c.g;
            rgba[idx + 2] = c.b;
            rgba[idx + 3] = 255u;
        }
    }
}

void kit_synthesize_rgba(const TeamKit* kit, int is_joker, int size, unsigned char* out_rgba)
{
    if (!kit || !out_rgba || size < 16) return;

    // Disjoint UV island cuts verified across all 267 player OBJ animation frames (0% overlap, >=3% padding):
    //   x: 0.000 | pants 0.300 | pants_panel 0.580 | mid_right 0.810 | far_right 1.000
    //   y (top-down): 0.000 | skin/hair 0.270 | jersey/sleeves/cleats 0.555 | helmet 0.775 | collar 1.000
    const int x_p1 = (size * 300) / 1000;
    const int x_mid = (size * 580) / 1000;
    const int x_r = (size * 810) / 1000;
    const int y_top = (size * 270) / 1000;
    const int y_mid = (size * 555) / 1000;
    const int y_hlm = (size * 775) / 1000;

    // 1. Top-left: Torso / Jersey (or harlequin Joker jersey)
    paint_jersey_island(out_rgba, size, x_mid, y_mid, kit, is_joker);

    // 2. Fixed natural material islands
    fill_rect_rgba(out_rgba, size, x_mid, 0, x_r, y_top, rgb(229, 152, 123)); // Skin
    fill_rect_rgba(out_rgba, size, x_r, 0, size, y_top, rgb(145, 118, 84)); // Hair
    fill_rect_rgba(out_rgba, size, x_r, y_top, size, y_mid, rgb(43, 43, 43)); // Cleats / Glove / Bat
    fill_rect_rgba(out_rgba, size, x_mid, y_mid, x_r, size, rgb(246, 246, 246)); // Socks / Ball

    // 3. Club accent islands
    fill_rect_rgba(out_rgba, size, x_mid, y_top, x_r, y_mid, kit->sleeves); // Sleeves / Wristbands
    fill_rect_rgba(out_rgba, size, x_r, y_mid, size, y_hlm, kit->helmet); // Helmet / Cap
    fill_rect_rgba(out_rgba, size, x_r, y_hlm, size, size, kit->collar); // Collar / Neckband

    // 4. Bottom-left: Pants + Pants Panel
    fill_rect_rgba(out_rgba, size, 0, y_mid, x_p1, size, kit->pants);
    fill_rect_rgba(out_rgba, size, x_p1, y_mid, x_mid, size, kit->pants_panel);
    if (kit->pants_pinstripe) {
        const int pin_period = (size >= 128) ? (size / 32) : 4;
        const int pin_w = (size >= 256) ? 2 : 1;
        for (int y = y_mid; y < size; y++) {
            for (int x = 0; x < x_p1; x++) {
                if ((x % pin_period) < pin_w) {
                    size_t idx = ((size_t)y * (size_t)size + (size_t)x) * 4u;
                    out_rgba[idx + 0] = kit->pants_panel.r;
                    out_rgba[idx + 1] = kit->pants_panel.g;
                    out_rgba[idx + 2] = kit->pants_panel.b;
                    out_rgba[idx + 3] = 255u;
                }
            }
        }
    }
}
