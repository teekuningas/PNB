#ifndef UI_LAYOUT_H
#define UI_LAYOUT_H

// Pure, GL-free 2D UI geometry, hit-testing, scrollable list/pane math, and tab strip helpers.
// Shared by both 50 Hz menu updates and const 2D drawing so hitboxes and visuals never drift,
// and compiled directly into the headless unit test suite.

#include "key_states.h"
#include "pointer_state.h"

typedef struct {
    float x;
    float y;
    float w;
    float h;
} UiRect;

// One tick of menu commands. Every keyboard, gamepad and touch pad speaks the same roles, so a menu
// reads these instead of keys: directions move focus, Action 1 confirms, Action 2 steps back (the
// pause key too, so Esc and Start leave a screen), and the strafe pair turns tabs and pages.
typedef struct {
    int up;
    int down;
    int left;
    int right;
    int confirm;
    int back;
    int prev_tab;
    int next_tab;
} UiNav;

typedef enum {
    UI_DIR_NONE = 0,
    UI_DIR_UP,
    UI_DIR_DOWN,
    UI_DIR_LEFT,
    UI_DIR_RIGHT,
} UiDir;

// One focusable control: where it is, and whether it can take focus now.
typedef struct {
    UiRect rect;
    int enabled;
} UiFocusItem;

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

// Menu commands from one human pad, or from every human pad (shared screens: any controller drives them).
UiNav ui_nav_from_pad(const KeyStates* keys, int pad);
UiNav ui_nav_from_any(const KeyStates* keys);
// The direction this tick asks for (vertical before horizontal), or UI_DIR_NONE.
UiDir ui_nav_dir(const UiNav* nav);

// Spatial focus: the nearest enabled item lying in `dir` from `items[current]`, preferring items that
// overlap it across the direction of travel. Returns `current` when nothing lies that way.
int ui_focus_neighbor(const UiFocusItem* items, int count, int current, UiDir dir);

// Pointer half of a focus table: hovering moves `*focus`, and a click returns the clicked index (else -1).
int ui_focus_pointer(const UiFocusItem* items, int count, const PointerState* ptr, int* focus);

// Steps a scroll pane by `step` for an UP/DOWN; returns 1 if it moved, 0 at its edge (focus may leave).
int ui_scroll_pane_step(UiScrollState* state, float viewport_height, float content_height, UiDir dir, float step);

#endif /* UI_LAYOUT_H */
