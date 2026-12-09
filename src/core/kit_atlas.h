#ifndef KIT_ATLAS_H
#define KIT_ATLAS_H

// Pure, GL-free procedural player kit atlas synthesizer and kit-clash resolver.
// Paints all ten disjoint UV islands shared by PNB's 267 player OBJ meshes (jersey, sleeves,
// helmet, collar, pants, pants panel, skin, hair, cleats/glove/bat, socks/ball) directly from
// a club's data-driven TeamKit palette, plus iconic harlequin diamond joker jerseys.

#include "team_data.h"

#define KIT_ATLAS_DEFAULT_SIZE 256

// Deterministic fallback kit palette for a club index when an XML roster omits <kit>.
TeamKit kit_default_for_index(int index);

// Parse a "#RRGGBB" (or "RRGGBB") hex color string. Returns 1 on success, 0 on failure.
int kit_parse_hex_color(const char* hex, KitColor* out_color);

// Parse a kit pattern name ("solid", "pinstripe", "hoops", "wide_stripe"). Defaults to KIT_PATTERN_SOLID.
KitPattern kit_parse_pattern(const char* name);

// True if two teams' primary jerseys are visually too close and Team 2 should wear an away variant.
int kit_colors_clash(const TeamKit* a, const TeamKit* b);

// Derive a high-contrast away kit from `src` (white-based for dark/saturated clubs, dark-navy for light clubs).
TeamKit kit_make_away_variant(const TeamKit* src);

// Synthesize a `size x size` RGBA8 player UV atlas (4 * size * size bytes) for `kit`.
// When `is_joker` is non-zero, the jersey island carries pesäpallo's harlequin diamond pattern.
void kit_synthesize_rgba(const TeamKit* kit, int is_joker, int size, unsigned char* out_rgba);

#endif /* KIT_ATLAS_H */
