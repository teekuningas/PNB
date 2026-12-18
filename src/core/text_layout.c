#include "text_layout.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

static int glyph_index_for_codepoint(uint32_t cp)
{
    if (cp >= FONT_ASCII_FIRST && cp < FONT_ASCII_FIRST + FONT_ASCII_COUNT) {
        return (int)(cp - FONT_ASCII_FIRST);
    }
    if (cp >= FONT_LATIN1_FIRST && cp < FONT_LATIN1_FIRST + FONT_LATIN1_COUNT) {
        return (int)(FONT_ASCII_COUNT + (cp - FONT_LATIN1_FIRST));
    }
    return -1;
}

uint32_t utf8_next_codepoint(const char* str, unsigned int len, unsigned int* byte_pos)
{
    if (!str || !byte_pos || *byte_pos >= len) {
        return 0;
    }

    const unsigned char* s = (const unsigned char*)str;
    unsigned int i = *byte_pos;
    unsigned char b0 = s[i];

    if (b0 < 0x80u) {
        *byte_pos = i + 1;
        return (uint32_t)b0;
    }
    if ((b0 & 0xE0u) == 0xC0u) {
        if (i + 1 < len && (s[i + 1] & 0xC0u) == 0x80u) {
            uint32_t cp = ((uint32_t)(b0 & 0x1Fu) << 6) | (uint32_t)(s[i + 1] & 0x3Fu);
            if (cp >= 0x80u) {
                *byte_pos = i + 2;
                return cp;
            }
        }
        *byte_pos = i + 1;
        return 0xFFFDu;
    }
    if ((b0 & 0xF0u) == 0xE0u) {
        if (i + 2 < len && (s[i + 1] & 0xC0u) == 0x80u && (s[i + 2] & 0xC0u) == 0x80u) {
            uint32_t cp =
                ((uint32_t)(b0 & 0x0Fu) << 12) | ((uint32_t)(s[i + 1] & 0x3Fu) << 6) | (uint32_t)(s[i + 2] & 0x3Fu);
            if (cp >= 0x800u && !(cp >= 0xD800u && cp <= 0xDFFFu)) {
                *byte_pos = i + 3;
                return cp;
            }
        }
        *byte_pos = i + 1;
        return 0xFFFDu;
    }
    if ((b0 & 0xF8u) == 0xF0u) {
        if (i + 3 < len && (s[i + 1] & 0xC0u) == 0x80u && (s[i + 2] & 0xC0u) == 0x80u && (s[i + 3] & 0xC0u) == 0x80u) {
            uint32_t cp = ((uint32_t)(b0 & 0x07u) << 18) | ((uint32_t)(s[i + 1] & 0x3Fu) << 12) |
                          ((uint32_t)(s[i + 2] & 0x3Fu) << 6) | (uint32_t)(s[i + 3] & 0x3Fu);
            if (cp >= 0x10000u && cp <= 0x10FFFFu) {
                *byte_pos = i + 4;
                return cp;
            }
        }
        *byte_pos = i + 1;
        return 0xFFFDu;
    }

    *byte_pos = i + 1;
    return 0xFFFDu;
}

int utf8_is_valid(const char* str)
{
    if (!str) return 0;
    unsigned int len = (unsigned int)strlen(str);
    unsigned int pos = 0;
    while (pos < len) {
        uint32_t cp = utf8_next_codepoint(str, len, &pos);
        if (cp == 0xFFFDu) return 0;
    }
    return 1;
}

void utf8_copy_prefix(char* dst, size_t capacity, const char* src, size_t max_codepoints)
{
    if (capacity == 0u) return;
    const unsigned int len = src ? (unsigned int)strlen(src) : 0u;
    unsigned int pos = 0u;
    unsigned int end = 0u;
    while (pos < len && max_codepoints > 0u) {
        const uint32_t cp = utf8_next_codepoint(src, len, &pos);
        if (pos >= capacity || (cp == 0xFFFDu && pos == end + 1u)) break;
        end = pos;
        max_codepoints--;
    }
    if (end > 0u) memcpy(dst, src, end);
    dst[end] = '\0';
}

static unsigned char* read_file_bytes(const char* path, size_t* out_size)
{
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long size = ftell(f);
    if (size <= 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);

    unsigned char* buf = (unsigned char*)malloc((size_t)size);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)size, f) != (size_t)size) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_size = (size_t)size;
    return buf;
}

int font_atlas_load(FontAtlas* atlas, const char* ttf_path, unsigned char** out_rgba)
{
    if (!atlas || !ttf_path) return -1;
    memset(atlas, 0, sizeof(*atlas));
    if (out_rgba) *out_rgba = NULL;

    size_t ttf_size = 0;
    unsigned char* ttf_bytes = read_file_bytes(ttf_path, &ttf_size);
    if (!ttf_bytes) {
        printf("Failed to read font file: %s\n", ttf_path);
        return -1;
    }

    stbtt_fontinfo font_info;
    int font_offset = stbtt_GetFontOffsetForIndex(ttf_bytes, 0);
    if (font_offset < 0 || !stbtt_InitFont(&font_info, ttf_bytes, font_offset)) {
        printf("Failed to parse TrueType font: %s\n", ttf_path);
        free(ttf_bytes);
        return -1;
    }

    const int w = FONT_ATLAS_WIDTH;
    const int h = FONT_ATLAS_HEIGHT;
    const float bake_size = FONT_ATLAS_BAKE_SIZE;

    unsigned char* alpha_pixels = (unsigned char*)calloc((size_t)w * (size_t)h, 1);
    if (!alpha_pixels) {
        free(ttf_bytes);
        return -1;
    }

    stbtt_packedchar ascii_chars[FONT_ASCII_COUNT];
    stbtt_packedchar latin1_chars[FONT_LATIN1_COUNT];
    stbtt_pack_range ranges[2];
    memset(ranges, 0, sizeof(ranges));

    ranges[0].font_size = bake_size;
    ranges[0].first_unicode_codepoint_in_range = (int)FONT_ASCII_FIRST;
    ranges[0].num_chars = (int)FONT_ASCII_COUNT;
    ranges[0].chardata_for_range = ascii_chars;

    ranges[1].font_size = bake_size;
    ranges[1].first_unicode_codepoint_in_range = (int)FONT_LATIN1_FIRST;
    ranges[1].num_chars = (int)FONT_LATIN1_COUNT;
    ranges[1].chardata_for_range = latin1_chars;

    stbtt_pack_context pack_ctx;
    // 8 px padding keeps neighboring glyphs isolated through mipmap levels 0..3 so downscaled
    // text stays crisp and free of neighbor bleed on small mobile and 1x viewports.
    if (!stbtt_PackBegin(&pack_ctx, alpha_pixels, w, h, 0, 8, NULL)) {
        free(alpha_pixels);
        free(ttf_bytes);
        return -1;
    }
    stbtt_PackSetOversampling(&pack_ctx, 2, 1);
    int packed_ok = stbtt_PackFontRanges(&pack_ctx, ttf_bytes, 0, ranges, 2);
    stbtt_PackEnd(&pack_ctx);

    if (!packed_ok) {
        printf("Failed to pack font atlas (%dx%d) for %s\n", w, h, ttf_path);
        free(alpha_pixels);
        free(ttf_bytes);
        return -1;
    }

    int ascent = 0, descent = 0, line_gap = 0;
    stbtt_GetFontVMetrics(&font_info, &ascent, &descent, &line_gap);
    float vscale = stbtt_ScaleForPixelHeight(&font_info, bake_size);
    float fallback_cap = (float)ascent * vscale * 0.75f;

    const float inv_w = 1.0f / (float)w;
    const float inv_h = 1.0f / (float)h;

    for (unsigned int i = 0; i < FONT_GLYPH_COUNT; i++) {
        const stbtt_packedchar* pc = (i < FONT_ASCII_COUNT) ? &ascii_chars[i] : &latin1_chars[i - FONT_ASCII_COUNT];
        FontGlyph* g = &atlas->glyphs[i];
        g->x0 = pc->xoff;
        g->y0 = pc->yoff;
        g->x1 = pc->xoff2;
        g->y1 = pc->yoff2;
        g->u0 = (float)pc->x0 * inv_w;
        g->v0 = (float)pc->y0 * inv_h;
        g->u1 = (float)pc->x1 * inv_w;
        g->v1 = (float)pc->y1 * inv_h;
        g->xadvance = pc->xadvance;
        g->has_bitmap = (pc->x1 > pc->x0 && pc->y1 > pc->y0) ? 1 : 0;
    }

    // Measure uppercase 'H' so requested font height `size` centers uppercase letters cleanly
    // inside [y, y + size] (visual midpoint at exact y + 0.5*size for arrows, HUD, and slots).
    const FontGlyph* cap_glyph = &atlas->glyphs['H' - FONT_ASCII_FIRST];
    float cap_height = (cap_glyph->has_bitmap && (cap_glyph->y1 - cap_glyph->y0) > 1.0f)
                           ? (cap_glyph->y1 - cap_glyph->y0)
                           : fallback_cap;
    float cap_mid_offset = (cap_glyph->has_bitmap && (cap_glyph->y1 - cap_glyph->y0) > 1.0f)
                               ? 0.5f * (cap_glyph->y0 + cap_glyph->y1)
                               : -0.5f * fallback_cap;
    if (cap_height <= 0.0f) {
        printf("Invalid font metrics in %s\n", ttf_path);
        free(alpha_pixels);
        free(ttf_bytes);
        return -1;
    }

    if (out_rgba) {
        unsigned char* rgba = (unsigned char*)malloc((size_t)w * (size_t)h * 4);
        if (!rgba) {
            free(alpha_pixels);
            free(ttf_bytes);
            return -1;
        }
        for (int i = 0; i < w * h; i++) {
            rgba[i * 4 + 0] = 255;
            rgba[i * 4 + 1] = 255;
            rgba[i * 4 + 2] = 255;
            rgba[i * 4 + 3] = alpha_pixels[i];
        }
        *out_rgba = rgba;
    }

    free(alpha_pixels);
    free(ttf_bytes);

    atlas->loaded = 1;
    atlas->width = w;
    atlas->height = h;
    atlas->bake_size = bake_size;
    atlas->cap_height = cap_height;
    atlas->cap_mid_offset = cap_mid_offset;
    return 0;
}

int font_atlas_has_codepoint(const FontAtlas* atlas, uint32_t codepoint)
{
    if (!atlas || !atlas->loaded) return 0;
    return glyph_index_for_codepoint(codepoint) >= 0;
}

static const FontGlyph* lookup_glyph(const FontAtlas* atlas, uint32_t cp)
{
    int idx = glyph_index_for_codepoint(cp);
    if (idx < 0) {
        idx = glyph_index_for_codepoint('?');
    }
    return &atlas->glyphs[idx];
}

// Calibrate scale directly from the font's measured uppercase 'H' height so uppercase glyphs
// fill 78% of `size` and sit vertically centered at y + 0.5*size, leaving breathing room for
// Nordic diacritics above and descenders below.
#define FONT_CAP_HEIGHT_RATIO 0.78f

static float text_scale_for_size(const FontAtlas* atlas, float size)
{
    return (size * FONT_CAP_HEIGHT_RATIO) / atlas->cap_height;
}

float font_atlas_measure_width(const FontAtlas* atlas, const char* str, unsigned int len, float size)
{
    if (!str || len == 0 || size <= 0.0f) return 0.0f;

    // Fallback for headless paths where init_font() was never called: count UTF-8 codepoints.
    if (!atlas || !atlas->loaded) {
        unsigned int pos = 0;
        unsigned int count = 0;
        while (pos < len) {
            utf8_next_codepoint(str, len, &pos);
            count++;
        }
        return (float)count * (size * 0.6f);
    }

    float scale = text_scale_for_size(atlas, size);
    float width = 0.0f;
    unsigned int pos = 0;
    while (pos < len) {
        uint32_t cp = utf8_next_codepoint(str, len, &pos);
        const FontGlyph* g = lookup_glyph(atlas, cp);
        width += g->xadvance * scale;
    }
    return width;
}

unsigned int
font_atlas_prefix_bytes(const FontAtlas* atlas, const char* str, unsigned int len, float max_width, float size)
{
    float width = 0.0f;
    unsigned int pos = 0u;
    while (pos < len) {
        const unsigned int start = pos;
        utf8_next_codepoint(str, len, &pos);
        width += font_atlas_measure_width(atlas, str + start, pos - start, size);
        if (width > max_width) return start;
    }
    return pos;
}

float font_atlas_fit_size(
    const FontAtlas* atlas, const char* str, unsigned int len, float max_width, float desired_size, float min_size
)
{
    if (!str || len == 0 || max_width <= 0.0f) return desired_size;
    float w = font_atlas_measure_width(atlas, str, len, desired_size);
    if (w <= max_width || w <= 0.0f) return desired_size;
    float fitted = desired_size * (max_width / w);
    return (fitted < min_size) ? min_size : fitted;
}

int font_atlas_layout_chunk(
    const FontAtlas* atlas, const char* str, unsigned int len, float y, float size, unsigned int* io_byte_pos,
    float* io_cursor_x, FontQuad* out_quads, int max_quads
)
{
    if (!atlas || !atlas->loaded || !str || !io_byte_pos || !io_cursor_x || !out_quads || max_quads <= 0) {
        return 0;
    }

    float scale = text_scale_for_size(atlas, size);
    float baseline_y = y + 0.5f * size - atlas->cap_mid_offset * scale;
    int emitted = 0;

    while (*io_byte_pos < len && emitted < max_quads) {
        uint32_t cp = utf8_next_codepoint(str, len, io_byte_pos);
        const FontGlyph* g = lookup_glyph(atlas, cp);
        if (g->has_bitmap) {
            FontQuad* q = &out_quads[emitted++];
            q->x0 = *io_cursor_x + g->x0 * scale;
            q->y0 = baseline_y + g->y0 * scale;
            q->x1 = *io_cursor_x + g->x1 * scale;
            q->y1 = baseline_y + g->y1 * scale;
            q->u0 = g->u0;
            q->v0 = g->v0;
            q->u1 = g->u1;
            q->v1 = g->v1;
        }
        *io_cursor_x += g->xadvance * scale;
    }

    return emitted;
}

int text_layout_wrap(
    const FontAtlas* atlas, const char* text, float max_width, float size, TextLine* out_lines, int max_lines
)
{
    if (!text || !out_lines || max_lines <= 0) return 0;

    unsigned int total_len = (unsigned int)strlen(text);
    unsigned int pos = 0;
    int line_count = 0;

    while (pos < total_len && line_count < max_lines) {
        // Explicit empty line (e.g., paragraph break "\n\n").
        if (text[pos] == '\n') {
            out_lines[line_count++] = (TextLine){.start = pos, .length = 0, .width = 0.0f};
            pos++;
            continue;
        }

        unsigned int para_end = pos;
        while (para_end < total_len && text[para_end] != '\n') {
            para_end++;
        }

        // Greedily pack whole words up to para_end that fit within max_width.
        unsigned int line_end = pos;
        unsigned int scan = pos;
        while (scan < para_end) {
            unsigned int word_end = scan;
            while (word_end < para_end && text[word_end] == ' ') {
                word_end++;
            }
            while (word_end < para_end && text[word_end] != ' ') {
                word_end++;
            }

            float w = font_atlas_measure_width(atlas, text + pos, word_end - pos, size);
            if (w > max_width) {
                break;
            }
            line_end = word_end;
            scan = word_end;
        }

        // If a single word overflows max_width, break cleanly on UTF-8 codepoint boundaries
        // (always consuming at least one codepoint for guaranteed forward progress).
        if (line_end == pos) {
            unsigned int cursor = pos;
            unsigned int last_fit = pos;
            while (cursor < para_end) {
                unsigned int next = cursor;
                utf8_next_codepoint(text, para_end, &next);
                float w = font_atlas_measure_width(atlas, text + pos, next - pos, size);
                if (w > max_width && last_fit > pos) {
                    break;
                }
                last_fit = next;
                cursor = next;
            }
            line_end = last_fit;
        }

        float line_w = font_atlas_measure_width(atlas, text + pos, line_end - pos, size);
        out_lines[line_count++] = (TextLine){.start = pos, .length = line_end - pos, .width = line_w};

        pos = line_end;
        while (pos < para_end && text[pos] == ' ') {
            pos++;
        }
        if (pos < total_len && text[pos] == '\n') {
            pos++;
        }
    }

    return line_count;
}
