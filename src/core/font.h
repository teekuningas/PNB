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

// What text the frames since the last reset drew, for tools that judge a picture's sizes (the screen matrix). A size
// is the font's full height, ascent to descent, about 1.2 em. Written by every visible draw; read by nothing in play.
typedef struct {
    int drawn; // visible text draws
    float smallest; // the smallest size drawn, in virtual units; 0 when nothing was drawn
} TextAudit;
void font_audit_reset(void);
TextAudit font_audit(void);
const FontAtlas* get_font_atlas(void);
void clean_font(void);

#endif /* FONT_H */
