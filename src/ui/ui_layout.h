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
    int columns; // tabs to a row where the strip folds into rows; 0 for one row of them all
} UiTabStripSpec;

// How wide a scrollbar is drawn. A finger scrolls what the bar measures, so the bar is no target of its own.
#define UI_SCROLLBAR_WIDTH 16.0f

// The step between a screen's parts.
#define UI_GAP 16.0f

// The way on, on every screen, and the lesser button that may stand at the dock's other end.
#define UI_WAY_ON_WIDTH 300.0f
#define UI_LESSER_WIDTH 196.0f

// Between one row and the next, in a list and in a table.
#define UI_ROW_GAP 4.0f

// A button keeps its words this far inside its width: drawing fits them there, and a layout leaves them that room.
#define UI_BUTTON_TEXT_INSET 32.0f

// Where a screen lays out and how big things must be there: its frame, the screen's 2D frame in virtual units, and the
// floors for the pointer in use. Derived each tick from the screen and the pointer; update and draw read the same one,
// so a control is pressed where it is drawn.
typedef struct {
    UiRect rect; // the whole picture
    UiRect safe; // the part of it nothing of the device covers
    UiMetrics metrics;
    UiRect corner; // the buttons in the picture's corner (fullscreen, a match's Pause), which all else keeps clear of
} UiFrame;

UiFrame ui_frame(const ScreenGeometry* screen, UiPointerPrecision pointer);

// A grid laid row by row from the top of `area`: `columns` equal columns `gap_x` apart, rows `row_h` tall and `gap_y`
// apart. The cell of item `index`, and the height `count` items take.
UiRect ui_grid_cell(UiRect area, int columns, float row_h, float gap_x, float gap_y, int index);
float ui_grid_height(int count, int columns, float row_h, float gap_y);

// Cutting a rect: a strip off one side, and what is left of it past a gap. A layout is a few of these in a row.
typedef struct {
    UiRect strip;
    UiRect rest;
} UiCut;
UiCut ui_cut_top(UiRect r, float h, float gap);
UiCut ui_cut_bottom(UiRect r, float h, float gap);
UiCut ui_cut_left(UiRect r, float w, float gap);
UiCut ui_cut_right(UiRect r, float w, float gap);
UiRect ui_inset(UiRect r, float by);
// `h` of a taller room, resting a third of the way down what it leaves, not in the middle; a shorter room whole.
UiRect ui_rest(UiRect room, float h);

// A label with `count` choices beside it (1..UI_CHOICE_ROW_MAX), or beneath it where they do not fit; a read-only
// value is one choice at rest. Choices that do not fit in one row fold across rows inside the row's width.
#define UI_CHOICE_ROW_MAX 4
typedef struct {
    UiRect bounds;
    UiRect label;
    UiRect choices;
    UiRect choice[UI_CHOICE_ROW_MAX];
    int count;
    int columns;
    int stacked;
} UiChoiceRow;

UiChoiceRow ui_choice_row(
    float x, float y, float w, float label_w, float label_h, int count, float choice_least_w, float choice_h, float gap
);

// A table whose columns step aside when width runs short: rank 0 always stays, higher ranks drop first (all columns
// sharing the highest active rank drop together). Any surplus width beyond the kept columns' `least_w` is shared in
// proportion to `weight`.
#define UI_TABLE_MAX_COLS 12
typedef struct {
    float least_w;
    float weight;
    int rank;
} UiTableColSpec;

typedef struct {
    float x[UI_TABLE_MAX_COLS];
    float w[UI_TABLE_MAX_COLS];
    int shown[UI_TABLE_MAX_COLS];
    int shown_count;
} UiTableColumns;

UiTableColumns ui_table_columns(float x, float w, const UiTableColSpec* cols, int count, float gap);

// Clip a control inside a scrolling viewport: one wholly in view is enabled as given; one outside takes no pointer
// and no spatial focus unless it holds focus now, in which case its rect is clamped to the viewport.
UiFocusItem ui_scroll_focus_item(UiRect viewport, UiRect item, int enabled, int is_focused);

// Move focus across a screen that has a scrolling pane holding items [pane_first, pane_first + pane_count).
// `all_items` has every pane item enabled at its unclipped scrolled rect; `visible_items` clips pane items with
// ui_scroll_focus_item. Inside the pane arrows reach off-screen pane items and scroll them into view; at the pane's
// edge they leave to `visible_items`.
void ui_scroll_pane_move_focus(
    UiScrollState* scroll, UiRect viewport, float content_h, const UiFocusItem* all_items,
    const UiFocusItem* visible_items, int count, int pane_first, int pane_count, int* focus, UiDir dir
);

// Cells of one size in a viewport, scrolled when they stand taller than it. A grid that reads down fills its first
// column before its second, as a numbered list does; one that reads across fills its rows.
typedef struct {
    UiRect viewport;
    int count;
    int columns;
    float row_h;
    float gap_x;
    float gap_y;
    int reads_down;
} UiGrid;

// The grid with the fewest columns whose rows all fit `room`, as many as keep a cell `least_w` wide; when none do, it
// has the most columns and scrolls.
UiGrid ui_grid_fitted(UiRect room, int count, float least_w, float row_h, float gap_x, float gap_y, int reads_down);
float ui_grid_content_height(const UiGrid* grid);
// A cell where the grid's scroll puts it.
UiRect ui_grid_item(const UiGrid* grid, const UiScrollState* scroll, int index);
// Whether the whole cell is in view, so a pointer can press it.
int ui_grid_shows(const UiGrid* grid, const UiScrollState* scroll, int index);
void ui_grid_ensure_visible(UiScrollState* scroll, const UiGrid* grid, int index);
// The grid's cells as the first `count` items of a focus table. A cell out of view takes no pointer and no spatial
// focus; the one focus rests on keeps what still shows of it, so the arrows always have somewhere to start.
void ui_grid_focus_items(const UiGrid* grid, const UiScrollState* scroll, int focus, UiFocusItem* items);
// The arrows on a screen whose focus table begins with a grid: through the grid while a cell lies that way, bringing it
// into view, else spatially among all `count` items.
void ui_grid_move_focus(
    const UiGrid* grid, UiScrollState* scroll, const UiFocusItem* items, int count, int* focus, UiDir dir
);
// The arrows inside a grid: 1 when a cell lies that way, in view or not, and `*index` has moved to it; at the edge 0,
// and focus moves spatially.
int ui_grid_step(const UiGrid* grid, int* index, UiDir dir);

int ui_rect_contains(UiRect r, float x, float y);
// How far a screen keeps from the frame's sides: in proportion to the frame's shorter side, between a phone's and a
// desktop's.
float ui_margin(const UiFrame* ui);
// The back button's one place: the corner of where the screen lays out.
UiRect ui_back_button_rect(const UiFrame* ui);
// The way on's one place: the opposite corner, on a menu, on a card over the field and on a walk alike, so a player
// goes from screen to screen without looking for it.
UiRect ui_way_on_rect(const UiFrame* ui);
// A result's card over the field, `h` tall: beside the corner buttons where it stays broad there, else beneath them.
UiRect ui_result_card_rect(const UiFrame* ui, float h);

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
