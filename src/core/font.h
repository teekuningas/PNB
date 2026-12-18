#ifndef FONT_H
#define FONT_H

#include "text_layout.h"

int init_font(void);
void print_text_2d(const char* str, unsigned int len, float x, float y, float size);
void print_text_2d_rgba(
    const char* str, unsigned int len, float x, float y, float size, float r, float g, float b, float a
);
void print_text_2d_ellipsized_rgba(
    const char* str, unsigned int len, float x, float y, float max_width, float size, float r, float g, float b, float a
);
float get_text_width_2d(const char* str, unsigned int len, float size);
const FontAtlas* get_font_atlas(void);
void clean_font(void);

#endif /* FONT_H */
