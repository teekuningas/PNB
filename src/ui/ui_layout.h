#ifndef UI_LAYOUT_H
#define UI_LAYOUT_H

// Pure, GL-free 2D UI geometry, hit-testing, scrollable list/pane math, and tab strip helpers.
// Shared by both 50 Hz menu updates and const 2D drawing so hitboxes and visuals never drift,
// and compiled directly into the headless unit test suite.

#include "pointer_state.h"

typedef struct {
    float x;
    float y;
    float w;
    float h;
} UiRect;

typedef struct {
    int hovered;
    int pressed;
    int clicked;
} UiButtonResult;

typedef struct {
    float scroll_y;
    int drag_active;
    int thumb_drag;
    float thumb_grab_y;
} UiScrollState;

typedef struct {
    UiRect viewport;
    int item_count;
    float row_height;
    float row_gap;
    float scrollbar_w;
} UiScrollListSpec;

typedef struct {
    int hovered_index; // -1 if none (only set on desktop mouse move)
    int pressed_index; // -1 if none
    int clicked_index; // -1 if none
} UiScrollListResult;

typedef struct {
    UiRect bounds;
    int count;
    float gap;
} UiTabStripSpec;

int ui_rect_contains(UiRect r, float x, float y);
UiRect ui_back_button_rect(void);

UiButtonResult ui_button_interact(UiRect rect, const PointerState* ptr, int enabled);

float ui_scroll_max_offset(float content_height, float viewport_height);
int ui_scroll_thumb_rect(
    UiRect viewport, float content_height, float scrollbar_w, const UiScrollState* state, UiRect* out_track,
    UiRect* out_thumb
);
void ui_scroll_pane_update(
    UiScrollState* state, UiRect viewport, float content_height, float scrollbar_w, const PointerState* ptr
);

float ui_scroll_list_content_height(const UiScrollListSpec* spec);
void ui_scroll_list_ensure_visible(UiScrollState* state, const UiScrollListSpec* spec, int index);
UiRect ui_scroll_list_row_rect(const UiScrollListSpec* spec, const UiScrollState* state, int index);
UiScrollListResult ui_scroll_list_update(UiScrollState* state, const UiScrollListSpec* spec, const PointerState* ptr);

UiRect ui_tab_strip_item_rect(const UiTabStripSpec* spec, int index);
int ui_tab_strip_update(const UiTabStripSpec* spec, const PointerState* ptr);

#endif /* UI_LAYOUT_H */
