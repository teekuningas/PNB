#include "ui_layout.h"

#include <stddef.h>

#define UI_SCROLL_MIN_THUMB_H 44.0f
#define UI_SCROLL_GUTTER 8.0f // between a scrollbar and what it scrolls
#define UI_FOCUS_EDGE_SLACK 4.0f // touching or barely overlapping controls still count as neighbours

UiFrame ui_frame(const ScreenGeometry* screen, UiPointerPrecision pointer)
{
    return (UiFrame){.rect = screen->frame, .safe = screen->safe, .metrics = ui_metrics(screen, pointer)};
}

UiRect ui_grid_cell(UiRect area, int columns, float row_h, float gap_x, float gap_y, int index)
{
    if (columns < 1) columns = 1;
    const int row = index / columns;
    const int col = index % columns;
    const float cell_w = (area.w - gap_x * (float)(columns - 1)) / (float)columns;
    return (UiRect){area.x + (float)col * (cell_w + gap_x), area.y + (float)row * (row_h + gap_y), cell_w, row_h};
}

float ui_grid_height(int count, int columns, float row_h, float gap_y)
{
    if (count < 1) return 0.0f;
    if (columns < 1) columns = 1;
    const int rows = (count + columns - 1) / columns;
    return (float)rows * row_h + (float)(rows - 1) * gap_y;
}

UiCut ui_cut_top(UiRect r, float h, float gap)
{
    return (UiCut){{r.x, r.y, r.w, h}, {r.x, r.y + h + gap, r.w, r.h - h - gap}};
}

UiCut ui_cut_bottom(UiRect r, float h, float gap)
{
    return (UiCut){{r.x, r.y + r.h - h, r.w, h}, {r.x, r.y, r.w, r.h - h - gap}};
}

UiCut ui_cut_left(UiRect r, float w, float gap)
{
    return (UiCut){{r.x, r.y, w, r.h}, {r.x + w + gap, r.y, r.w - w - gap, r.h}};
}

UiCut ui_cut_right(UiRect r, float w, float gap)
{
    return (UiCut){{r.x + r.w - w, r.y, w, r.h}, {r.x, r.y, r.w - w - gap, r.h}};
}

UiRect ui_inset(UiRect r, float by)
{
    return (UiRect){r.x + by, r.y + by, r.w - 2.0f * by, r.h - 2.0f * by};
}

UiRect ui_rest(UiRect room, float h)
{
    if (h >= room.h) return room;
    return (UiRect){room.x, room.y + (room.h - h) / 3.0f, room.w, h};
}

UiChoiceRow ui_choice_row(
    float x, float y, float w, float label_w, float label_h, int count, float choice_least_w, float choice_h, float gap
)
{
    UiChoiceRow row = {0};
    if (count < 1) count = 1;
    if (count > UI_CHOICE_ROW_MAX) count = UI_CHOICE_ROW_MAX;
    row.count = count;

    const float needed_row = (float)count * choice_least_w + (float)(count - 1) * gap;
    const float beside_w = w - label_w - gap;
    if (label_w > 0.0f && beside_w >= needed_row) {
        const float h = label_h > choice_h ? label_h : choice_h;
        row.stacked = 0;
        row.columns = count;
        row.label = (UiRect){x, y, label_w, h};
        row.choices = (UiRect){x + label_w + gap, y + 0.5f * (h - choice_h), beside_w, choice_h};
        for (int i = 0; i < count; i++)
            row.choice[i] = ui_grid_cell(row.choices, count, choice_h, gap, gap, i);
        row.bounds = (UiRect){x, y, w, h};
        return row;
    }

    int cols = count;
    while (cols > 1 && (float)cols * choice_least_w + (float)(cols - 1) * gap > w)
        cols--;
    const float label_gap = label_h > 0.0f ? 6.0f : 0.0f;
    const float choices_h = ui_grid_height(count, cols, choice_h, gap);
    row.stacked = 1;
    row.columns = cols;
    row.label = (UiRect){x, y, w, label_h};
    row.choices = (UiRect){x, y + label_h + label_gap, w, choices_h};
    for (int i = 0; i < count; i++)
        row.choice[i] = ui_grid_cell(row.choices, cols, choice_h, gap, gap, i);
    row.bounds = (UiRect){x, y, w, label_h + label_gap + choices_h};
    return row;
}

static void ui_scroll_clamp_height(UiScrollState* state, float content_height, float viewport_height);

UiFocusItem ui_scroll_focus_item(UiRect viewport, UiRect item, int enabled, int is_focused)
{
    if (!enabled) return (UiFocusItem){item, 0};
    const float view_top = viewport.y;
    const float view_bottom = viewport.y + viewport.h;
    const int shown = (item.y >= view_top - 0.5f && item.y + item.h <= view_bottom + 0.5f);
    if (shown) return (UiFocusItem){item, 1};
    if (!is_focused) return (UiFocusItem){item, 0};
    float top = item.y < view_top ? view_top : item.y;
    float bottom = item.y + item.h > view_bottom ? view_bottom : item.y + item.h;
    if (top > view_bottom) top = view_bottom;
    if (bottom < top) bottom = top;
    return (UiFocusItem){{item.x, top, item.w, bottom - top}, 1};
}

static void
ui_scroll_ensure_range(UiScrollState* state, float viewport_h, float content_h, float item_top, float item_bottom)
{
    if (!state) return;
    if (item_top < state->scroll_y) {
        state->scroll_y = item_top;
    } else if (item_bottom > state->scroll_y + viewport_h) {
        state->scroll_y = item_bottom - viewport_h;
    }
    ui_scroll_clamp_height(state, content_h, viewport_h);
}

void ui_scroll_pane_move_focus(
    UiScrollState* scroll, UiRect viewport, float content_h, const UiFocusItem* all_items,
    const UiFocusItem* visible_items, int count, int pane_first, int pane_count, int* focus, UiDir dir
)
{
    if (!focus || dir == UI_DIR_NONE) return;
    const int in_pane = (*focus >= pane_first && *focus < pane_first + pane_count);
    if (in_pane) {
        const int next = ui_focus_neighbor(all_items + pane_first, pane_count, *focus - pane_first, dir);
        if (next != *focus - pane_first) {
            *focus = pane_first + next;
            const UiRect r = all_items[*focus].rect;
            const float scroll_y = scroll ? scroll->scroll_y : 0.0f;
            float item_top = r.y - viewport.y + scroll_y;
            float item_bottom = r.y + r.h - viewport.y + scroll_y;
            // Landing on the first or last interactive row reveals any section header above or footer note below it.
            if (dir == UI_DIR_UP && ui_focus_neighbor(all_items + pane_first, pane_count, next, UI_DIR_UP) == next &&
                item_bottom <= viewport.h) {
                item_top = 0.0f;
            } else if (dir == UI_DIR_DOWN &&
                       ui_focus_neighbor(all_items + pane_first, pane_count, next, UI_DIR_DOWN) == next &&
                       content_h - item_top <= viewport.h) {
                item_bottom = content_h;
            }
            ui_scroll_ensure_range(scroll, viewport.h, content_h, item_top, item_bottom);
            return;
        }
    }
    *focus = ui_focus_neighbor(visible_items, count, *focus, dir);
}

static void ui_scroll_clamp_height(UiScrollState* state, float content_height, float viewport_height)
{
    if (!state) return;
    float max_scroll = ui_scroll_max_offset(content_height, viewport_height);
    if (state->scroll_y < 0.0f) state->scroll_y = 0.0f;
    if (state->scroll_y > max_scroll) state->scroll_y = max_scroll;
}

static int grid_rows(const UiGrid* grid)
{
    return (grid->count + grid->columns - 1) / grid->columns;
}

UiGrid ui_grid_fitted(UiRect room, int count, float least_w, float row_h, float gap_x, float gap_y, int reads_down)
{
    UiGrid grid = {room, count, 1, row_h, gap_x, gap_y, reads_down};
    const float cell = least_w + gap_x;
    const int most = cell > 0.0f ? (int)((room.w + gap_x) / cell) : 1;
    while (grid.columns < most && grid.columns < count && ui_grid_content_height(&grid) > room.h)
        grid.columns++;
    return grid;
}

float ui_grid_content_height(const UiGrid* grid)
{
    return ui_grid_height(grid->count, grid->columns, grid->row_h, grid->gap_y);
}

UiRect ui_grid_item(const UiGrid* grid, const UiScrollState* scroll, int index)
{
    UiRect area = grid->viewport;
    if (ui_scroll_max_offset(ui_grid_content_height(grid), area.h) > 0.0f) {
        area.w -= UI_SCROLLBAR_WIDTH + UI_SCROLL_GUTTER;
        if (scroll) area.y -= scroll->scroll_y;
    }
    const int rows = grid_rows(grid);
    const int across = grid->reads_down ? (index % rows) * grid->columns + index / rows : index;
    return ui_grid_cell(area, grid->columns, grid->row_h, grid->gap_x, grid->gap_y, across);
}

int ui_grid_shows(const UiGrid* grid, const UiScrollState* scroll, int index)
{
    const UiRect cell = ui_grid_item(grid, scroll, index);
    const UiRect view = grid->viewport;
    return (cell.y >= view.y - 0.5f && cell.y + cell.h <= view.y + view.h + 0.5f) ? 1 : 0;
}

void ui_grid_ensure_visible(UiScrollState* scroll, const UiGrid* grid, int index)
{
    if (!scroll || index < 0 || index >= grid->count) return;
    const UiScrollState at_top = {0};
    const float top = ui_grid_item(grid, &at_top, index).y - grid->viewport.y;
    if (top < scroll->scroll_y) {
        scroll->scroll_y = top;
    } else if (top + grid->row_h > scroll->scroll_y + grid->viewport.h) {
        scroll->scroll_y = top + grid->row_h - grid->viewport.h;
    }
    ui_scroll_clamp_height(scroll, ui_grid_content_height(grid), grid->viewport.h);
}

int ui_grid_step(const UiGrid* grid, int* index, UiDir dir)
{
    if (!index || *index < 0 || *index >= grid->count) return 0;
    const int rows = grid_rows(grid);
    int row = grid->reads_down ? *index % rows : *index / grid->columns;
    int column = grid->reads_down ? *index / rows : *index % grid->columns;
    switch (dir) {
    case UI_DIR_UP:
        row--;
        break;
    case UI_DIR_DOWN:
        row++;
        break;
    case UI_DIR_LEFT:
        column--;
        break;
    case UI_DIR_RIGHT:
        column++;
        break;
    case UI_DIR_NONE:
        return 0;
    }
    if (row < 0 || row >= rows || column < 0 || column >= grid->columns) return 0;
    const int next = grid->reads_down ? column * rows + row : row * grid->columns + column;
    if (next >= grid->count) return 0;
    *index = next;
    return 1;
}

float ui_margin(const UiFrame* ui)
{
    const float shorter = ui->safe.w < ui->safe.h ? ui->safe.w : ui->safe.h;
    const float margin = shorter * 48.0f / 1080.0f;
    return margin < 20.0f ? 20.0f : (margin > 48.0f ? 48.0f : margin);
}

int ui_rect_contains(UiRect r, float x, float y)
{
    if (r.w <= 0.0f || r.h <= 0.0f) return 0;
    return (x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) ? 1 : 0;
}

UiRect ui_back_button_rect(const UiFrame* ui)
{
    const float margin = ui_margin(ui);
    return (UiRect){ui->safe.x + margin, ui->safe.y + 0.75f * margin, 180.0f, ui_control_height(&ui->metrics)};
}

UiRect ui_way_on_rect(const UiFrame* ui)
{
    const float margin = ui_margin(ui);
    const float h = ui_control_height(&ui->metrics);
    const UiRect safe = ui->safe;
    return (UiRect){safe.x + safe.w - margin - UI_WAY_ON_WIDTH, safe.y + safe.h - margin - h, UI_WAY_ON_WIDTH, h};
}

#define RESULT_CARD_MOST 1400.0f
#define RESULT_CARD_BESIDE_LEAST 760.0f

UiRect ui_result_card_rect(const UiFrame* ui, float h)
{
    const float margin = 24.0f;
    const UiRect safe = ui->safe;
    UiRect room = {safe.x + margin, safe.y + margin, safe.w - 2.0f * margin, h};
    if (ui->corner.w > 0.0f) {
        const float beside = ui->corner.x - UI_GAP - room.x;
        if (beside >= RESULT_CARD_BESIDE_LEAST) {
            // Centred in the picture while it clears the corner on both sides, so nothing shifts when a corner appears.
            const float centred = 2.0f * (ui->corner.x - UI_GAP) - 2.0f * safe.x - safe.w;
            room.w = centred >= RESULT_CARD_BESIDE_LEAST ? centred : beside;
            if (centred >= RESULT_CARD_BESIDE_LEAST) room.x = safe.x + 0.5f * (safe.w - centred);
        } else {
            room.y = ui->corner.y + ui->corner.h + UI_GAP;
        }
    }
    const float w = room.w < RESULT_CARD_MOST ? room.w : RESULT_CARD_MOST;
    return (UiRect){room.x + 0.5f * (room.w - w), room.y, w, h};
}

int ui_back_clicked(const PointerState* ptr, const UiFrame* ui)
{
    return ui_button_interact(ui_back_button_rect(ui), ptr, 1).clicked;
}

UiButtonResult ui_button_interact(UiRect rect, const PointerState* ptr, int enabled)
{
    UiButtonResult res = {0, 0, 0};
    if (!enabled || !ptr || !ptr->active) {
        return res;
    }

    const int inside_now = ui_rect_contains(rect, ptr->x, ptr->y);
    const int started_inside = ui_rect_contains(rect, ptr->start_x, ptr->start_y);

    if (ptr->kind == POINTER_KIND_MOUSE && inside_now && !ptr->dragging) {
        res.hovered = 1;
    }
    if (ptr->down && !ptr->dragging && inside_now && started_inside) {
        res.pressed = 1;
    }
    if (ptr->clicked && inside_now && started_inside) {
        res.clicked = 1;
    }
    return res;
}

float ui_scroll_max_offset(float content_height, float viewport_height)
{
    if (content_height <= viewport_height || viewport_height <= 0.0f) {
        return 0.0f;
    }
    return content_height - viewport_height;
}

int ui_scroll_thumb_rect(
    UiRect viewport, float content_height, float scrollbar_w, const UiScrollState* state, UiRect* out_track,
    UiRect* out_thumb
)
{
    float max_scroll = ui_scroll_max_offset(content_height, viewport.h);
    if (max_scroll <= 0.0f || scrollbar_w <= 0.0f || viewport.h <= 0.0f) {
        return 0;
    }

    UiRect track = {viewport.x + viewport.w - scrollbar_w, viewport.y, scrollbar_w, viewport.h};
    float ratio = viewport.h / content_height;
    float thumb_h = viewport.h * ratio;
    if (thumb_h < UI_SCROLL_MIN_THUMB_H) thumb_h = UI_SCROLL_MIN_THUMB_H;
    if (thumb_h > track.h) thumb_h = track.h;

    float scroll_y = state ? state->scroll_y : 0.0f;
    if (scroll_y < 0.0f) scroll_y = 0.0f;
    if (scroll_y > max_scroll) scroll_y = max_scroll;

    float usable = track.h - thumb_h;
    float thumb_y = track.y + ((max_scroll > 0.0f) ? (scroll_y / max_scroll) * usable : 0.0f);

    if (out_track) *out_track = track;
    if (out_thumb) *out_thumb = (UiRect){track.x, thumb_y, track.w, thumb_h};
    return 1;
}

void ui_scroll_pane_update(
    UiScrollState* state, UiRect viewport, float content_height, float scrollbar_w, const PointerState* ptr
)
{
    if (!state) return;
    float max_scroll = ui_scroll_max_offset(content_height, viewport.h);
    if (max_scroll <= 0.0f) {
        state->scroll_y = 0.0f;
        state->drag_active = 0;
        state->thumb_drag = 0;
        return;
    }

    if (!ptr) {
        ui_scroll_clamp_height(state, content_height, viewport.h);
        return;
    }

    if (ptr->scroll_y != 0.0f && ui_rect_contains(viewport, ptr->x, ptr->y)) {
        state->scroll_y += ptr->scroll_y;
    }

    UiRect track = {0};
    UiRect thumb = {0};
    int has_bar = ui_scroll_thumb_rect(viewport, content_height, scrollbar_w, state, &track, &thumb);

    if (ptr->pressed) {
        if (has_bar && ui_rect_contains(thumb, ptr->start_x, ptr->start_y)) {
            state->drag_active = 1;
            state->thumb_drag = 1;
            state->thumb_grab_y = ptr->start_y - thumb.y;
        } else if (has_bar && ui_rect_contains(track, ptr->start_x, ptr->start_y)) {
            float usable = track.h - thumb.h;
            if (usable > 0.0f) {
                float target_y = ptr->start_y - thumb.h * 0.5f;
                state->scroll_y = ((target_y - track.y) / usable) * max_scroll;
            }
            state->drag_active = 1;
            state->thumb_drag = 1;
            state->thumb_grab_y = thumb.h * 0.5f;
        } else if (ui_rect_contains(viewport, ptr->start_x, ptr->start_y)) {
            state->drag_active = 1;
            state->thumb_drag = 0;
        }
    }

    if (ptr->down && state->drag_active) {
        if (state->thumb_drag && has_bar) {
            float usable = track.h - thumb.h;
            if (usable > 0.0f) {
                float t = (ptr->y - state->thumb_grab_y - track.y) / usable;
                state->scroll_y = t * max_scroll;
            }
        } else if (ptr->dragging) {
            state->scroll_y -= ptr->delta_y;
        }
    }

    if (!ptr->down) {
        state->drag_active = 0;
        state->thumb_drag = 0;
    }

    ui_scroll_clamp_height(state, content_height, viewport.h);
}

float ui_scroll_list_content_height(const UiScrollListSpec* spec)
{
    if (!spec || spec->item_count <= 0) return 0.0f;
    return (float)spec->item_count * spec->row_height + (float)(spec->item_count - 1) * spec->row_gap;
}

void ui_scroll_list_ensure_visible(UiScrollState* state, const UiScrollListSpec* spec, int index)
{
    if (!state || !spec || index < 0 || index >= spec->item_count) return;
    float step = spec->row_height + spec->row_gap;
    float item_top = (float)index * step;
    float item_bottom = item_top + spec->row_height;

    if (item_top < state->scroll_y) {
        state->scroll_y = item_top;
    } else if (item_bottom > state->scroll_y + spec->viewport.h) {
        state->scroll_y = item_bottom - spec->viewport.h;
    }
    ui_scroll_clamp_height(state, ui_scroll_list_content_height(spec), spec->viewport.h);
}

UiRect ui_scroll_list_row_rect(const UiScrollListSpec* spec, const UiScrollState* state, int index)
{
    if (!spec || index < 0 || index >= spec->item_count) {
        return (UiRect){0.0f, 0.0f, 0.0f, 0.0f};
    }
    float content_h = ui_scroll_list_content_height(spec);
    int has_bar = (ui_scroll_max_offset(content_h, spec->viewport.h) > 0.0f && spec->scrollbar_w > 0.0f);
    float row_w = has_bar ? (spec->viewport.w - spec->scrollbar_w - UI_SCROLL_GUTTER) : spec->viewport.w;
    if (row_w < 0.0f) row_w = 0.0f;
    float scroll_y = state ? state->scroll_y : 0.0f;
    float y = spec->viewport.y + (float)index * (spec->row_height + spec->row_gap) - scroll_y;
    return (UiRect){spec->viewport.x, y, row_w, spec->row_height};
}

UiScrollListResult ui_scroll_list_update(UiScrollState* state, const UiScrollListSpec* spec, const PointerState* ptr)
{
    UiScrollListResult res = {-1, -1, -1, 0};
    if (!state || !spec) return res;

    float content_h = ui_scroll_list_content_height(spec);
    int was_thumb_drag = state->thumb_drag;
    ui_scroll_pane_update(state, spec->viewport, content_h, spec->scrollbar_w, ptr);

    if (!ptr || !ptr->active || spec->item_count <= 0) {
        return res;
    }
    res.took_click = ptr->clicked && ui_rect_contains(spec->viewport, ptr->start_x, ptr->start_y);

    int has_bar = (ui_scroll_max_offset(content_h, spec->viewport.h) > 0.0f && spec->scrollbar_w > 0.0f);
    UiRect clip = spec->viewport;
    if (has_bar) {
        clip.w -= (spec->scrollbar_w + UI_SCROLL_GUTTER);
    }

    const int in_clip_now = ui_rect_contains(clip, ptr->x, ptr->y);
    const int in_clip_start = ui_rect_contains(clip, ptr->start_x, ptr->start_y);

    for (int i = 0; i < spec->item_count; i++) {
        UiRect row = ui_scroll_list_row_rect(spec, state, i);
        if (row.y + row.h < clip.y || row.y > clip.y + clip.h) {
            continue;
        }
        const int in_row_now = ui_rect_contains(row, ptr->x, ptr->y);
        const int in_row_start = ui_rect_contains(row, ptr->start_x, ptr->start_y);

        if (ptr->kind == POINTER_KIND_MOUSE && ptr->moved && !ptr->down && in_clip_now && in_row_now) {
            res.hovered_index = i;
        }
        if (!was_thumb_drag && !state->thumb_drag && ptr->down && !ptr->dragging && in_clip_now && in_clip_start &&
            in_row_now && in_row_start) {
            res.pressed_index = i;
        }
        if (!was_thumb_drag && ptr->clicked && in_clip_now && in_clip_start && in_row_now && in_row_start) {
            res.clicked_index = i;
        }
    }

    return res;
}

UiRect ui_tab_strip_item_rect(const UiTabStripSpec* spec, int index)
{
    if (!spec || spec->count <= 0 || index < 0 || index >= spec->count) {
        return (UiRect){0.0f, 0.0f, 0.0f, 0.0f};
    }
    const int columns = spec->columns > 0 ? spec->columns : spec->count;
    const int rows = (spec->count + columns - 1) / columns;
    const float row_h = (spec->bounds.h - spec->gap * (float)(rows - 1)) / (float)rows;
    UiRect tab = ui_grid_cell(spec->bounds, columns, row_h, spec->gap, spec->gap, index);
    if (tab.w < 0.0f) tab.w = 0.0f;
    return tab;
}

static UiNav nav_or(UiNav a, UiNav b)
{
    a.up |= b.up;
    a.down |= b.down;
    a.left |= b.left;
    a.right |= b.right;
    a.confirm |= b.confirm;
    a.back |= b.back;
    a.prev_tab |= b.prev_tab;
    a.next_tab |= b.next_tab;
    return a;
}

UiNav ui_nav_from_pad(const KeyStates* keys, int pad)
{
    UiNav nav = {0};
    if (!keys || pad < 0 || pad >= HUMAN_PAD_COUNT) return nav;
    const int* r = keys->released[pad];
    nav.up = r[KEY_UP];
    nav.down = r[KEY_DOWN];
    nav.left = r[KEY_LEFT];
    nav.right = r[KEY_RIGHT];
    nav.confirm = r[KEY_2];
    // The pause key is one shared key, recorded on pad 0: it steps back on every pad's screen.
    nav.back = r[KEY_1] | keys->released[0][KEY_HOME];
    nav.prev_tab = r[KEY_MINUS];
    nav.next_tab = r[KEY_PLUS];
    return nav;
}

UiNav ui_nav_from_any(const KeyStates* keys)
{
    UiNav nav = {0};
    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        nav = nav_or(nav, ui_nav_from_pad(keys, pad));
    }
    return nav;
}

UiNav ui_nav_from_source(const InputRouter* router, InputSource src)
{
    UiNav nav = {0};
    if (!router || !input_source_is_valid(src) || !router->present[src]) return nav;
    const unsigned char* r = router->released[src];
    nav.up = r[KEY_UP];
    nav.down = r[KEY_DOWN];
    nav.left = r[KEY_LEFT];
    nav.right = r[KEY_RIGHT];
    nav.confirm = r[KEY_2];
    nav.back = r[KEY_1] | r[KEY_HOME];
    nav.prev_tab = r[KEY_MINUS];
    nav.next_tab = r[KEY_PLUS];
    return nav;
}

UiDir ui_nav_dir(const UiNav* nav)
{
    if (!nav) return UI_DIR_NONE;
    if (nav->up) return UI_DIR_UP;
    if (nav->down) return UI_DIR_DOWN;
    if (nav->left) return UI_DIR_LEFT;
    if (nav->right) return UI_DIR_RIGHT;
    return UI_DIR_NONE;
}

// Gap between the intervals [a0, a1] and [b0, b1]; 0 when they overlap.
static float interval_gap(float a0, float a1, float b0, float b1)
{
    if (b0 > a1) return b0 - a1;
    if (a0 > b1) return a0 - b1;
    return 0.0f;
}

int ui_focus_neighbor(const UiFocusItem* items, int count, int current, UiDir dir)
{
    if (!items || current < 0 || current >= count || dir == UI_DIR_NONE) return current;

    const UiRect c = items[current].rect;
    const float ccx = c.x + c.w * 0.5f;
    const float ccy = c.y + c.h * 0.5f;

    int best = current;
    int best_in_beam = 0;
    float best_score = 0.0f;

    for (int i = 0; i < count; i++) {
        if (i == current || !items[i].enabled) continue;
        const UiRect r = items[i].rect;
        if (r.w <= 0.0f || r.h <= 0.0f) continue;
        const float rcx = r.x + r.w * 0.5f;
        const float rcy = r.y + r.h * 0.5f;

        // A candidate lies in `dir` only when it starts beyond the current item's far edge: an item beside
        // the current one (a list row level with a pill row) is never "below" it.
        float major = 0.0f;
        float minor = 0.0f;
        float drift = 0.0f;
        int ahead = 0;
        switch (dir) {
        case UI_DIR_UP:
            ahead = (r.y + r.h <= c.y + UI_FOCUS_EDGE_SLACK);
            major = c.y - (r.y + r.h);
            minor = interval_gap(c.x, c.x + c.w, r.x, r.x + r.w);
            drift = rcx - ccx;
            break;
        case UI_DIR_DOWN:
            ahead = (r.y >= c.y + c.h - UI_FOCUS_EDGE_SLACK);
            major = r.y - (c.y + c.h);
            minor = interval_gap(c.x, c.x + c.w, r.x, r.x + r.w);
            drift = rcx - ccx;
            break;
        case UI_DIR_LEFT:
            ahead = (r.x + r.w <= c.x + UI_FOCUS_EDGE_SLACK);
            major = c.x - (r.x + r.w);
            minor = interval_gap(c.y, c.y + c.h, r.y, r.y + r.h);
            drift = rcy - ccy;
            break;
        case UI_DIR_RIGHT:
            ahead = (r.x >= c.x + c.w - UI_FOCUS_EDGE_SLACK);
            major = r.x - (c.x + c.w);
            minor = interval_gap(c.y, c.y + c.h, r.y, r.y + r.h);
            drift = rcy - ccy;
            break;
        case UI_DIR_NONE:
            break;
        }
        if (!ahead) continue;
        if (major < 0.0f) major = 0.0f;
        if (drift < 0.0f) drift = -drift;

        // An item in the beam (overlapping across the travel) always beats one outside it, so RIGHT moves
        // across a row before it ever climbs to a nearer item diagonally above. Within a tier, distance along
        // the travel counts once, sideways distance three times, and the centre drift only breaks ties.
        const int in_beam = (minor <= 0.0f);
        const float score = major + 3.0f * minor + 0.05f * drift;
        if (best == current || in_beam > best_in_beam || (in_beam == best_in_beam && score < best_score)) {
            best = i;
            best_in_beam = in_beam;
            best_score = score;
        }
    }
    return best;
}

int ui_focus_chosen(const UiFocusItem* items, int count, const PointerState* ptr, const UiNav* nav, int* focus)
{
    if (!items || !focus) return -1;
    if (ptr && ptr->active) {
        for (int i = 0; i < count; i++) {
            const UiButtonResult res = ui_button_interact(items[i].rect, ptr, items[i].enabled);
            if (res.hovered && ptr->moved) *focus = i;
            if (res.clicked) {
                *focus = i;
                return i;
            }
        }
    }
    if (nav && nav->confirm && *focus >= 0 && *focus < count && items[*focus].enabled) {
        return *focus;
    }
    return -1;
}

void ui_grid_focus_items(const UiGrid* grid, const UiScrollState* scroll, int focus, UiFocusItem* items)
{
    const float view_top = grid->viewport.y;
    const float view_bottom = view_top + grid->viewport.h;
    for (int i = 0; i < grid->count; i++) {
        UiRect cell = ui_grid_item(grid, scroll, i);
        const int shown = ui_grid_shows(grid, scroll, i);
        if (!shown) {
            float top = cell.y < view_top ? view_top : cell.y;
            float bottom = cell.y + cell.h > view_bottom ? view_bottom : cell.y + cell.h;
            if (top > view_bottom) top = view_bottom;
            if (bottom < top) bottom = top;
            cell.y = top;
            cell.h = bottom - top;
        }
        items[i] = (UiFocusItem){cell, shown || i == focus};
    }
}

void ui_grid_move_focus(
    const UiGrid* grid, UiScrollState* scroll, const UiFocusItem* items, int count, int* focus, UiDir dir
)
{
    if (dir == UI_DIR_NONE) return;
    if (!ui_grid_step(grid, focus, dir)) *focus = ui_focus_neighbor(items, count, *focus, dir);
    ui_grid_ensure_visible(scroll, grid, *focus);
}

// One step along a choosing control's axis: `back` steps toward the first choice, `forward` toward the last.
static int choice_step(int* selected, int count, UiDir dir, UiDir back, UiDir forward)
{
    if (dir != back && dir != forward) return 0;
    if (selected && count > 0) {
        const int next = *selected + ((dir == forward) ? 1 : -1);
        if (next >= 0 && next < count) *selected = next;
    }
    return 1;
}

int ui_list_step(int* selected, int count, UiDir dir)
{
    return choice_step(selected, count, dir, UI_DIR_UP, UI_DIR_DOWN);
}

int ui_tabs_step(int* selected, int count, UiDir dir)
{
    return choice_step(selected, count, dir, UI_DIR_LEFT, UI_DIR_RIGHT);
}

int ui_scroll_pane_step(UiScrollState* state, float viewport_height, float content_height, UiDir dir, float step)
{
    if (!state || (dir != UI_DIR_UP && dir != UI_DIR_DOWN)) return 0;
    const float before = state->scroll_y;
    state->scroll_y += (dir == UI_DIR_DOWN) ? step : -step;
    ui_scroll_clamp_height(state, content_height, viewport_height);
    return (state->scroll_y != before) ? 1 : 0;
}

int ui_tab_strip_update(const UiTabStripSpec* spec, const PointerState* ptr)
{
    if (!spec || !ptr || !ptr->clicked || spec->count <= 0) {
        return -1;
    }
    for (int i = 0; i < spec->count; i++) {
        UiRect r = ui_tab_strip_item_rect(spec, i);
        if (ui_button_interact(r, ptr, 1).clicked) {
            return i;
        }
    }
    return -1;
}

UiTableColumns ui_table_columns(float x, float w, const UiTableColSpec* cols, int count, float gap)
{
    UiTableColumns out = {0};
    if (!cols || count <= 0) return out;
    if (count > UI_TABLE_MAX_COLS) count = UI_TABLE_MAX_COLS;
    if (w < 0.0f) w = 0.0f;
    if (gap < 0.0f) gap = 0.0f;

    for (int i = 0; i < count; i++)
        out.shown[i] = 1;
    out.shown_count = count;

    for (;;) {
        float needed = 0.0f;
        int max_rank = 0;
        for (int i = 0; i < count; i++) {
            if (!out.shown[i]) continue;
            needed += cols[i].least_w > 0.0f ? cols[i].least_w : 0.0f;
            if (cols[i].rank > max_rank) max_rank = cols[i].rank;
        }
        if (out.shown_count > 1) needed += (float)(out.shown_count - 1) * gap;
        if (needed <= w + 0.01f || max_rank <= 0) break;
        for (int i = 0; i < count; i++) {
            if (out.shown[i] && cols[i].rank == max_rank) {
                out.shown[i] = 0;
                out.shown_count--;
            }
        }
    }

    float base_sum = 0.0f;
    float weight_sum = 0.0f;
    for (int i = 0; i < count; i++) {
        if (!out.shown[i]) continue;
        base_sum += cols[i].least_w > 0.0f ? cols[i].least_w : 0.0f;
        weight_sum += cols[i].weight > 0.0f ? cols[i].weight : 0.0f;
    }
    const float gaps_total = (out.shown_count > 1) ? ((float)(out.shown_count - 1) * gap) : 0.0f;
    const float avail = w > gaps_total ? (w - gaps_total) : 0.0f;
    const float surplus = avail - base_sum;

    float cursor = x;
    int placed = 0;
    for (int i = 0; i < count; i++) {
        if (!out.shown[i]) continue;
        if (placed > 0) cursor += gap;
        const float lw = cols[i].least_w > 0.0f ? cols[i].least_w : 0.0f;
        float cw = lw;
        if (surplus > 0.0f) {
            if (weight_sum > 0.0f) {
                cw += surplus * ((cols[i].weight > 0.0f ? cols[i].weight : 0.0f) / weight_sum);
            } else if (out.shown_count > 0) {
                cw += surplus / (float)out.shown_count;
            }
        } else if (base_sum > 0.0f && avail < base_sum) {
            cw = avail * (lw / base_sum);
        }
        out.x[i] = cursor;
        out.w[i] = cw;
        cursor += cw;
        placed++;
    }
    return out;
}
