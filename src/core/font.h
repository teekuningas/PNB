#ifndef FONT_H
#define FONT_H

#include "text_layout.h"

// A text size in virtual units, the font's full height, that has met its role's floor: ui_text / ui_text_size
// (ui_metrics.h) make one. Text too wide for its place may shrink to fit, down to its floor and never below.
typedef struct {
    float units;
    float least; // the smallest it may shrink to fit: its role's floor
} UiTextSize;

// The smallest `size` may shrink to fit: its floor, or `fallback` when no floor was set.
static inline float ui_text_least(UiTextSize size, float fallback)
{
    return size.least > 0.0f ? size.least : fallback;
}

// `size` shrunk to `fitted` units to fit a width: the same text, still no smaller than it may be.
static inline UiTextSize ui_text_fitted(UiTextSize size, float fitted)
{
    return (UiTextSize){fitted, size.least};
}

int init_font(void);
void print_text_2d(const char* str, unsigned int len, float x, float y, UiTextSize size);
void print_text_2d_rgba(
    const char* str, unsigned int len, float x, float y, UiTextSize size, float r, float g, float b, float a
);
void print_text_2d_ellipsized_rgba(
    const char* str, unsigned int len, float x, float y, float max_width, UiTextSize size, float r, float g, float b,
    float a
);
float get_text_width_2d(const char* str, unsigned int len, UiTextSize size);

// What text the last picture drew, for tools that judge a picture's sizes (the screen matrix); the app resets it as
// each picture begins. A size is the font's full height, ascent to descent, about 1.1 em. Written by every visible
// draw; read by nothing in play.
// Where one text was drawn: the box its glyphs cover, in frame units, and the clip it was drawn under, so a tool can
// see a text that runs off the picture, over another text, or out of its button.
#define TEXT_AUDIT_BOXES_MAX 512
typedef struct {
    float x0, y0, x1, y1;
    int clipped;
    float clip_x, clip_y, clip_w, clip_h;
    char words[32];
} TextAuditBox;

typedef struct {
    int drawn; // visible text draws
    float smallest; // the smallest size drawn, in virtual units; 0 when nothing was drawn
    int cut; // texts that did not fit their place at their smallest and were cut short
    char first_cut[48]; // the first of them, whole
    int listed; // the first TEXT_AUDIT_BOXES_MAX drawn
    TextAuditBox boxes[TEXT_AUDIT_BOXES_MAX];
} TextAudit;
void font_audit_reset(void);
const TextAudit* font_audit(void);
const FontAtlas* get_font_atlas(void);
void clean_font(void);

#endif /* FONT_H */
