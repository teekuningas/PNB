#ifndef UI_LAYOUT_H
#define UI_LAYOUT_H

// Pure, GL-free 2D UI geometry, hit-testing, scrollable list/pane math, and tab strip helpers.
// Shared by both 50 Hz menu updates and const 2D drawing so hitboxes and visuals never drift,
// and compiled directly into the headless unit test suite.

#include "input_router.h"
#include "key_states.h"
#include "pointer_state.h"
#include "ui_metrics.h"

typedef ScreenRect UiRect;

// One tick of menu commands. Every keyboard, gamepad and touch pad speaks the same roles, so a menu
// reads these instead of keys: directions move focus, Action 1 chooses, Action 2 steps back (the shared
// pause key too, so Esc and Start step back on every screen), and the strafe pair turns tabs and pages.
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
    int took_click; // a click landed inside the list (on a row, between rows, on its scrollbar): it is the list's
} UiScrollListResult;

typedef struct {
    UiRect bounds;
    int count;
    float gap;
} UiTabStripSpec;

// A button keeps its words this far inside its width: drawing fits them there, and a layout leaves them that room.
#define UI_BUTTON_TEXT_INSET 32.0f

// Where a screen lays out and how big things must be there: its frame, the screen's 2D frame in virtual units, and the
// floors for the pointer in use. Derived each tick from the screen and the pointer; update and draw read the same one,
// so a control is pressed where it is drawn.
typedef struct {
    UiRect rect; // the whole picture
    UiRect safe; // the part of it nothing of the device covers
    UiMetrics metrics;
} UiFrame;

UiFrame ui_frame(const ScreenGeometry* screen, UiPointerPrecision pointer);
// The same for a screen still laid out as the 1920x1080 design: that is all the room it knows.
UiFrame ui_design_frame(const ScreenGeometry* screen, UiPointerPrecision pointer);

// A grid laid row by row from the top of `area`: `columns` equal columns `gap_x` apart, rows `row_h` tall and `gap_y`
// apart. The cell of item `index`, and the height `count` items take.
UiRect ui_grid_cell(UiRect area, int columns, float row_h, float gap_x, float gap_y, int index);
float ui_grid_height(int count, int columns, float row_h, float gap_y);

int ui_rect_contains(UiRect r, float x, float y);
// The back button's one place: the corner of where the screen lays out.
UiRect ui_back_button_rect(const UiFrame* ui);
// A result's card over the field, `top` from the top and `h` tall, and its one button, `down` the picture (0 to 1).
UiRect ui_result_card_rect(const UiFrame* ui, float top, float h);
UiRect ui_result_action_rect(const UiFrame* ui, float down);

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

// Menu commands from one human pad, from every human pad (a shared screen: any controller drives it), or from
// one physical device (Side Select, where each device claims a team for itself).
UiNav ui_nav_from_pad(const KeyStates* keys, int pad);
UiNav ui_nav_from_any(const KeyStates* keys);
UiNav ui_nav_from_source(const InputRouter* router, InputSource src);
// The direction this tick asks for (vertical before horizontal), or UI_DIR_NONE.
UiDir ui_nav_dir(const UiNav* nav);

// Every menu screen is the same short sentence over its focus table, the controls it offers now:
//
//     const UiNav nav = ui_nav_from_pad(keys, pad);          // or ui_nav_from_any on a shared screen
//     if (nav.back) return foo_back(state);                  // out of the innermost layer, or the screen
//     const int chosen = ui_focus_chosen(items, N, pointer, &nav, &state->focus);
//     if (chosen >= 0) return foo_activate(state, chosen);
//     if (!a list or pane took the direction) state->focus = ui_focus_neighbor(items, N, state->focus, dir);
//
// The verbs below answer one question each.

// The control chosen this tick: the one a click hits, else the focused one on Action 1; -1 when none. Hovering
// moves focus and a click lands it, so the pointer and the pads always agree on where focus is. A disabled
// control is never chosen.
int ui_focus_chosen(const UiFocusItem* items, int count, const PointerState* ptr, const UiNav* nav, int* focus);

// Spatial focus: the nearest enabled item lying in `dir` from `items[current]`, preferring items that
// overlap it across the direction of travel. Returns `current` when nothing lies that way: focus never wraps.
int ui_focus_neighbor(const UiFocusItem* items, int count, int current, UiDir dir);

// A control that chooses along one axis is one focus item: its value is its choice, its place in the focus table
// is the whole control (where the focus ring goes), and it keeps the arrows along its axis, which move `*selected`
// through [0, count) and do nothing at either end. The other axis moves focus. Each returns 1 when the direction
// was the control's, so focus stays.
//   A list keeps Up and Down; its rect is its viewport.
//   A tab strip keeps Left and Right; its rect is the strip, and its choice is the page shown.
int ui_list_step(int* selected, int count, UiDir dir);
int ui_tabs_step(int* selected, int count, UiDir dir);

// Steps a scroll pane by `step` for an UP/DOWN; returns 1 if it moved, 0 at its edge (focus may leave).
int ui_scroll_pane_step(UiScrollState* state, float viewport_height, float content_height, UiDir dir, float step);

// Whether the top-left back button was clicked this tick. The router draws the button and acts on it.
int ui_back_clicked(const PointerState* ptr, const UiFrame* ui);

#endif /* UI_LAYOUT_H */
