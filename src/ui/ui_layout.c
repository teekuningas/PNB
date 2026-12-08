#include "ui_layout.h"

#include <stddef.h>

#define UI_SCROLL_MIN_THUMB_H 44.0f
#define UI_SCROLL_GUTTER 8.0f

int ui_rect_contains(UiRect r, float x, float y)
{
    if (r.w <= 0.0f || r.h <= 0.0f) return 0;
    return (x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) ? 1 : 0;
}

UiRect ui_back_button_rect(void)
{
    return (UiRect){48.0f, 36.0f, 240.0f, 62.0f};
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

static void ui_scroll_clamp_height(UiScrollState* state, float content_height, float viewport_height)
{
    if (!state) return;
    float max_scroll = ui_scroll_max_offset(content_height, viewport_height);
    if (state->scroll_y < 0.0f) state->scroll_y = 0.0f;
    if (state->scroll_y > max_scroll) state->scroll_y = max_scroll;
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
    UiScrollListResult res = {-1, -1, -1};
    if (!state || !spec) return res;

    float content_h = ui_scroll_list_content_height(spec);
    int was_thumb_drag = state->thumb_drag;
    ui_scroll_pane_update(state, spec->viewport, content_h, spec->scrollbar_w, ptr);

    if (!ptr || !ptr->active || spec->item_count <= 0) {
        return res;
    }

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
    float total_gap = spec->gap * (float)(spec->count - 1);
    float item_w = (spec->bounds.w - total_gap) / (float)spec->count;
    if (item_w < 0.0f) item_w = 0.0f;
    return (UiRect){spec->bounds.x + (float)index * (item_w + spec->gap), spec->bounds.y, item_w, spec->bounds.h};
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
