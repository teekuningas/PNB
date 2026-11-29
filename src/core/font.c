/*
    TrueType font atlas renderer. Bakes ASCII + Latin-1 glyphs (including Nordic Ä, Ö, Å and
    punctuation) into a single power-of-two RGBA atlas at startup via text_layout.c, then batches
    all quads of a string into one GL draw per chunk with no per-character matrix stack churn.
*/

#include "font.h"

#include <stdlib.h>
#include <string.h>
#include "render.h"

#define FONT_FILE_PATH "data/fonts/LiberationSerif-Regular.ttf"
#define FONT_QUAD_BATCH_SIZE 256

static GLuint font_texture = 0;
static FontAtlas font_atlas;

int init_font(void)
{
    unsigned char* rgba = NULL;
    if (font_atlas_load(&font_atlas, FONT_FILE_PATH, &rgba) != 0) {
        return -1;
    }

    glGenTextures(1, &font_texture);
    glBindTexture(GL_TEXTURE_2D, font_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, font_atlas.width, font_atlas.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    free(rgba);

    return 0;
}

void print_text_2d(const char* str, unsigned int len, float x, float y, float size)
{
    if (!str || len == 0 || !font_atlas.loaded || font_texture == 0) {
        return;
    }

    glBindTexture(GL_TEXTURE_2D, font_texture);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.0f, 0.0f, 0.0f, 1.0f);

    FontQuad quads[FONT_QUAD_BATCH_SIZE];
    unsigned int byte_pos = 0;
    float cursor_x = x;

    while (byte_pos < len) {
        int count =
            font_atlas_layout_chunk(&font_atlas, str, len, y, size, &byte_pos, &cursor_x, quads, FONT_QUAD_BATCH_SIZE);
        if (count == 0) continue;

        // Vertex order TL -> BL -> BR -> TR matches draw_texture_2d under Y-down ortho.
        glBegin(GL_QUADS);
        for (int i = 0; i < count; i++) {
            const FontQuad* q = &quads[i];
            glTexCoord2f(q->u0, q->v0);
            glVertex2f(q->x0, q->y0);
            glTexCoord2f(q->u0, q->v1);
            glVertex2f(q->x0, q->y1);
            glTexCoord2f(q->u1, q->v1);
            glVertex2f(q->x1, q->y1);
            glTexCoord2f(q->u1, q->v0);
            glVertex2f(q->x1, q->y0);
        }
        glEnd();
    }

    // Restore the global shadow/textured-quad GL defaults set in initGL().
    glColor4f(1.0f, 1.0f, 1.0f, 0.5f);
    glBlendFunc(GL_ZERO, GL_SRC_ALPHA);
    glDisable(GL_BLEND);
}

float get_text_width_2d(const char* str, unsigned int len, float size)
{
    return font_atlas_measure_width(&font_atlas, str, len, size);
}

const FontAtlas* get_font_atlas(void)
{
    return &font_atlas;
}

void clean_font(void)
{
    if (font_texture != 0) {
        glDeleteTextures(1, &font_texture);
        font_texture = 0;
    }
    memset(&font_atlas, 0, sizeof(font_atlas));
}
