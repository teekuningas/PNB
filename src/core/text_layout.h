#ifndef TEXT_LAYOUT_H
#define TEXT_LAYOUT_H

#include <stddef.h>
#include <stdint.h>

// Pure, GL-free font metrics, UTF-8 decoding, quad emission, and word wrapping.
// Compiled into both the client (font.c / menu_helpers.c) and the headless unit test suite so
// string widths, wrapping, and UI layout bounds can be verified without an OpenGL context.

#define FONT_ATLAS_WIDTH 1024
#define FONT_ATLAS_HEIGHT 1024
#define FONT_ATLAS_BAKE_SIZE 64.0f

#define FONT_ASCII_FIRST 0x20u
#define FONT_ASCII_COUNT 95u // U+0020 .. U+007E
#define FONT_LATIN1_FIRST 0xA0u
#define FONT_LATIN1_COUNT 96u // U+00A0 .. U+00FF
#define FONT_GLYPH_COUNT (FONT_ASCII_COUNT + FONT_LATIN1_COUNT)

typedef struct {
    float x0, y0, x1, y1; // Quad offsets from (cursor_x, baseline_y) at bake_size
    float u0, v0, u1, v1; // Normalized atlas UVs [0, 1]
    float xadvance; // Horizontal advance at bake_size
    int has_bitmap; // 0 for whitespace glyphs (advance only, no quad emitted)
} FontGlyph;

typedef struct {
    int loaded;
    int width;
    int height;
    float bake_size;
    float cap_height; // Measured uppercase 'H' pixel height at bake_size
    float cap_mid_offset; // Offset from baseline to uppercase 'H' vertical midpoint at bake_size
    FontGlyph glyphs[FONT_GLYPH_COUNT];
} FontAtlas;

typedef struct {
    float x0, y0, x1, y1; // Screen-space quad (top-left to bottom-right, Y down)
    float u0, v0, u1, v1; // Atlas UVs
} FontQuad;

typedef struct {
    unsigned int start; // Byte offset into source text
    unsigned int length; // Byte length of this line
    float width; // Measured width at the requested font size
} TextLine;

// Decode the next UTF-8 codepoint starting at *byte_pos (advancing *byte_pos by 1..4 bytes).
// Malformed sequences advance by 1 byte and return U+FFFD. Never reads past len.
uint32_t utf8_next_codepoint(const char* str, unsigned int len, unsigned int* byte_pos);

// Returns 1 if the entire NUL-terminated string is valid UTF-8, 0 otherwise.
int utf8_is_valid(const char* str);

// Copy complete UTF-8 codepoints up to both the character limit and the destination capacity.
void utf8_copy_prefix(char* dst, size_t capacity, const char* src, size_t max_codepoints);

// Load a TrueType font from ttf_path and bake its glyph atlas.
// If out_rgba is non-NULL, allocates a width*height*4 RGBA8 buffer (white RGB, alpha coverage)
// that the caller must free() after uploading to the GPU. Pass NULL for headless metrics-only use.
// Returns 0 on success, -1 on failure.
int font_atlas_load(FontAtlas* atlas, const char* ttf_path, unsigned char** out_rgba);

// Returns 1 if codepoint has a glyph in the atlas (ASCII or Latin-1 Supplement), 0 otherwise.
int font_atlas_has_codepoint(const FontAtlas* atlas, uint32_t codepoint);

// Measure the horizontal advance width (in virtual pixels) of str[0..len) at font height size.
float font_atlas_measure_width(const FontAtlas* atlas, const char* str, unsigned int len, float size);

// Number of whole UTF-8 bytes that fit at this size and width.
unsigned int
font_atlas_prefix_bytes(const FontAtlas* atlas, const char* str, unsigned int len, float max_width, float size);

// Return desired_size if str fits within max_width, otherwise scale down proportionally (clamped
// to min_size) so the string fits inside max_width.
float font_atlas_fit_size(
    const FontAtlas* atlas, const char* str, unsigned int len, float max_width, float desired_size, float min_size
);

// Emit up to max_quads screen-space quads for str[0..len), starting at *io_byte_pos and advancing
// *io_cursor_x. Call in a loop until *io_byte_pos >= len to batch arbitrarily long strings into
// fixed-size vertex chunks. Returns the number of quads written to out_quads.
int font_atlas_layout_chunk(
    const FontAtlas* atlas, const char* str, unsigned int len, float y, float size, unsigned int* io_byte_pos,
    float* io_cursor_x, FontQuad* out_quads, int max_quads
);

// Greedily wrap text into lines that fit within max_width at font height size.
// Preserves explicit '\n' paragraph breaks (emitting empty lines for "\n\n") and breaks overly
// long words cleanly on UTF-8 codepoint boundaries. Returns the number of lines written.
int text_layout_wrap(
    const FontAtlas* atlas, const char* text, float max_width, float size, TextLine* out_lines, int max_lines
);

#endif /* TEXT_LAYOUT_H */
