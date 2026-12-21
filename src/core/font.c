/*
    TrueType font atlas renderer. Bakes ASCII + Latin-1 glyphs (including Nordic Ä, Ö, Å and
    punctuation) into a single power-of-two RGBA atlas at startup via text_layout.c, then submits
    glyph quads to render.c's batched 2D VBO path with zero direct OpenGL calls here.
*/

#include "font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "render.h"

#define FONT_FILE_PATH "data/fonts/LiberationSerif-Regular.ttf"
#define FONT_QUAD_BATCH_SIZE 256

static RenderTexture font_texture = RENDER_INVALID_TEXTURE;
static FontAtlas font_atlas;

int init_font(void)
{
    unsigned char* rgba = NULL;
    if (font_atlas_load(&font_atlas, FONT_FILE_PATH, &rgba) != 0) {
        return -1;
    }

    RenderTextureParams params = {.generate_mipmaps = 1, .wrap = RENDER_TEX_WRAP_CLAMP};
    font_texture = render_create_texture(font_atlas.width, font_atlas.height, RENDER_TEX_FORMAT_RGBA8, rgba, params);
    free(rgba);

    return (font_texture != RENDER_INVALID_TEXTURE) ? 0 : -1;
}

static TextAudit text_audit;

void font_audit_reset(void)
{
    text_audit = (TextAudit){0};
}

TextAudit font_audit(void)
{
    return text_audit;
}

void print_text_2d_rgba(
    const char* str, unsigned int len, float x, float y, UiTextSize text_size, float r, float g, float b, float a
)
{
    const float size = text_size.units;
    if (!str || len == 0 || !font_atlas.loaded || font_texture == RENDER_INVALID_TEXTURE) {
        return;
    }

    if (a > 0.0f) {
        if (text_audit.drawn == 0 || size < text_audit.smallest) text_audit.smallest = size;
        text_audit.drawn++;
    }

    FontQuad quads[FONT_QUAD_BATCH_SIZE];
    unsigned int byte_pos = 0;
    float cursor_x = x;

    while (byte_pos < len) {
        int count =
            font_atlas_layout_chunk(&font_atlas, str, len, y, size, &byte_pos, &cursor_x, quads, FONT_QUAD_BATCH_SIZE);
        if (count > 0) {
            render_draw_font_quads_2d(font_texture, quads, count, r, g, b, a);
        }
    }
}

void print_text_2d_ellipsized_rgba(
    const char* str, unsigned int len, float x, float y, float max_width, UiTextSize text_size, float r, float g,
    float b, float a
)
{
    const float size = text_size.units;
    // Text fitted by width can differ by a fraction of a pixel after scaling.
    if (font_atlas_measure_width(&font_atlas, str, len, size) <= max_width + 0.01f) {
        print_text_2d_rgba(str, len, x, y, text_size, r, g, b, a);
        return;
    }

    if (text_audit.cut++ == 0) snprintf(text_audit.first_cut, sizeof(text_audit.first_cut), "%.*s", (int)len, str);
    const char dots[] = "...";
    const float dots_width = font_atlas_measure_width(&font_atlas, dots, sizeof(dots) - 1u, size);
    if (dots_width > max_width) return;
    const unsigned int prefix = font_atlas_prefix_bytes(&font_atlas, str, len, max_width - dots_width, size);
    print_text_2d_rgba(str, prefix, x, y, text_size, r, g, b, a);
    const float end_x = x + font_atlas_measure_width(&font_atlas, str, prefix, size);
    print_text_2d_rgba(dots, sizeof(dots) - 1u, end_x, y, text_size, r, g, b, a);
}

void print_text_2d(const char* str, unsigned int len, float x, float y, UiTextSize size)
{
    print_text_2d_rgba(str, len, x, y, size, 0.0f, 0.0f, 0.0f, 1.0f);
}

float get_text_width_2d(const char* str, unsigned int len, UiTextSize size)
{
    return font_atlas_measure_width(&font_atlas, str, len, size.units);
}

const FontAtlas* get_font_atlas(void)
{
    return &font_atlas;
}

void clean_font(void)
{
    if (font_texture != RENDER_INVALID_TEXTURE) {
        render_destroy_texture(font_texture);
        font_texture = RENDER_INVALID_TEXTURE;
    }
    memset(&font_atlas, 0, sizeof(font_atlas));
}
