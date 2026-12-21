#include "pointer.h"

#include <math.h>
#include <string.h>

static float distance_2d(float x0, float y0, float x1, float y1)
{
    float dx = x1 - x0;
    float dy = y1 - y0;
    return sqrtf(dx * dx + dy * dy);
}

float pointer_tap_slop(const ScreenGeometry* screen)
{
    if (!(screen->reference_per_unit > 0.0f)) return POINTER_TAP_SLOP_PX;
    const float floor_units = POINTER_TAP_SLOP_REFERENCE_PX / screen->reference_per_unit;
    return floor_units > POINTER_TAP_SLOP_PX ? floor_units : POINTER_TAP_SLOP_PX;
}

void pointer_reset(PointerState* state)
{
    if (!state) return;
    memset(state, 0, sizeof(*state));
}

void pointer_clear_edges(PointerState* state)
{
    if (!state) return;
    state->pressed = 0;
    state->released = 0;
    state->clicked = 0;
    state->scroll_y = 0.0f;
}

void pointer_buffer_reset(PointerInputBuffer* buf)
{
    if (!buf) return;
    memset(buf, 0, sizeof(*buf));
}

void pointer_buffer_move(PointerInputBuffer* buf, float norm_x, float norm_y, PointerKind kind)
{
    if (!buf) return;
    buf->norm_x = norm_x;
    buf->norm_y = norm_y;
    buf->has_position = 1;
    buf->left = 0;
    if (kind != POINTER_KIND_NONE) {
        buf->kind = kind;
    }
}

void pointer_buffer_leave(PointerInputBuffer* buf)
{
    if (!buf) return;
    buf->left = 1;
}

void pointer_buffer_press(PointerInputBuffer* buf, float norm_x, float norm_y, PointerKind kind)
{
    if (!buf) return;
    buf->norm_x = norm_x;
    buf->norm_y = norm_y;
    buf->press_norm_x = norm_x;
    buf->press_norm_y = norm_y;
    buf->has_position = 1;
    buf->is_down = 1;
    buf->latched_press = 1;
    buf->cancelled = 0;
    buf->left = 0;
    if (kind != POINTER_KIND_NONE) {
        buf->kind = kind;
    }
}

void pointer_buffer_release(PointerInputBuffer* buf, float norm_x, float norm_y, PointerKind kind)
{
    if (!buf) return;
    buf->norm_x = norm_x;
    buf->norm_y = norm_y;
    buf->release_norm_x = norm_x;
    buf->release_norm_y = norm_y;
    buf->has_position = 1;
    buf->is_down = 0;
    buf->latched_release = 1;
    if (kind != POINTER_KIND_NONE) {
        buf->kind = kind;
    }
}

void pointer_buffer_cancel(PointerInputBuffer* buf)
{
    if (!buf) return;
    buf->is_down = 0;
    buf->latched_press = 0;
    buf->latched_release = 0;
    buf->cancelled = 1;
}

void pointer_buffer_scroll(PointerInputBuffer* buf, float delta_y_virtual_px)
{
    if (!buf) return;
    buf->scroll_y_accum += delta_y_virtual_px;
}

PointerInputBuffer pointer_buffer_take(PointerInputBuffer* buf)
{
    const PointerInputBuffer events = *buf;
    buf->latched_press = 0;
    buf->latched_release = 0;
    buf->cancelled = 0;
    buf->left = 0;
    buf->scroll_y_accum = 0.0f;
    return events;
}

static PointerContact* contact_named(PointerContacts* fingers, int id)
{
    for (int i = 0; i < POINTER_CONTACTS_MAX; i++) {
        if (fingers->contact[i].id == id) return &fingers->contact[i];
    }
    return NULL;
}

void pointer_contact_press(PointerContacts* fingers, int id, float norm_x, float norm_y)
{
    if (id == 0 || contact_named(fingers, id) != NULL) return;
    PointerContact* free_place = contact_named(fingers, 0);
    if (free_place == NULL) return;
    *free_place = (PointerContact){.id = id};
    pointer_buffer_press(&free_place->events, norm_x, norm_y, POINTER_KIND_TOUCH);
}

void pointer_contact_move(PointerContacts* fingers, int id, float norm_x, float norm_y)
{
    PointerContact* finger = id != 0 ? contact_named(fingers, id) : NULL;
    if (finger != NULL) pointer_buffer_move(&finger->events, norm_x, norm_y, POINTER_KIND_TOUCH);
}

void pointer_contact_release(PointerContacts* fingers, int id, float norm_x, float norm_y)
{
    PointerContact* finger = id != 0 ? contact_named(fingers, id) : NULL;
    if (finger != NULL) pointer_buffer_release(&finger->events, norm_x, norm_y, POINTER_KIND_TOUCH);
}

void pointer_contact_cancel(PointerContacts* fingers, int id)
{
    PointerContact* finger = id != 0 ? contact_named(fingers, id) : NULL;
    if (finger != NULL) pointer_buffer_cancel(&finger->events);
}

PointerContacts pointer_contacts_take(PointerContacts* fingers)
{
    PointerContacts taken = *fingers;
    for (int i = 0; i < POINTER_CONTACTS_MAX; i++) {
        PointerContact* finger = &fingers->contact[i];
        taken.contact[i].events = pointer_buffer_take(&finger->events);
        if (!taken.contact[i].events.is_down) *finger = (PointerContact){0};
    }
    return taken;
}

void pointer_update(PointerState* state, PointerInputBuffer* buf, const ScreenGeometry* screen)
{
    if (!state || !buf) return;
    const float slop = pointer_tap_slop(screen);

    const float prev_x = state->x;
    const float prev_y = state->y;
    const int was_down = state->down;
    const int was_active = state->active;
    const int was_dragging = state->dragging;

    state->pressed = 0;
    state->released = 0;
    state->clicked = 0;
    state->delta_x = 0.0f;
    state->delta_y = 0.0f;
    state->moved = 0;
    state->scroll_y = buf->scroll_y_accum;

    if (buf->cancelled) {
        state->down = 0;
        state->dragging = 0;
        if (state->kind != POINTER_KIND_MOUSE) {
            state->active = 0;
        }
        buf->latched_press = 0;
        buf->latched_release = 0;
        buf->cancelled = 0;
        buf->left = 0;
        buf->scroll_y_accum = 0.0f;
        return;
    }

    float vx = state->x;
    float vy = state->y;
    int inside = 0;
    if (buf->has_position) {
        inside = screen_point_to_frame(screen, buf->norm_x, buf->norm_y, &vx, &vy);
        state->kind = buf->kind;
        state->x = vx;
        state->y = vy;
        if (was_active && (fabsf(vx - prev_x) > 0.5f || fabsf(vy - prev_y) > 0.5f)) {
            state->moved = 1;
        }
        if (buf->left && !buf->is_down && !buf->latched_press) {
            state->active = 0;
        } else {
            state->active = (inside || buf->is_down || buf->latched_press || buf->latched_release) ? 1 : 0;
        }
    } else if (buf->left && !buf->is_down) {
        state->active = 0;
    }

    if (buf->latched_press && buf->latched_release && !buf->is_down) {
        float sx = vx;
        float sy = vy;
        float rx = vx;
        float ry = vy;
        screen_point_to_frame(screen, buf->press_norm_x, buf->press_norm_y, &sx, &sy);
        screen_point_to_frame(screen, buf->release_norm_x, buf->release_norm_y, &rx, &ry);
        state->start_x = sx;
        state->start_y = sy;
        state->x = rx;
        state->y = ry;
        state->active = 1;
        state->pressed = 1;
        state->released = 1;
        state->down = 0;
        state->dragging = 0;
        state->clicked = (distance_2d(sx, sy, rx, ry) <= slop) ? 1 : 0;
    } else if (buf->latched_press || (buf->is_down && !was_down)) {
        float sx = vx;
        float sy = vy;
        if (buf->latched_press) {
            screen_point_to_frame(screen, buf->press_norm_x, buf->press_norm_y, &sx, &sy);
        }
        state->start_x = sx;
        state->start_y = sy;
        state->pressed = 1;
        state->down = 1;
        state->delta_x = state->x - sx;
        state->delta_y = state->y - sy;
        state->dragging = (distance_2d(sx, sy, state->x, state->y) > slop) ? 1 : 0;
    } else if (buf->is_down && was_down) {
        state->down = 1;
        state->delta_x = state->x - prev_x;
        state->delta_y = state->y - prev_y;
        state->dragging =
            (was_dragging || distance_2d(state->start_x, state->start_y, state->x, state->y) > slop) ? 1 : 0;
    } else if (buf->latched_release || (!buf->is_down && was_down)) {
        if (buf->latched_release) {
            float rx = vx;
            float ry = vy;
            screen_point_to_frame(screen, buf->release_norm_x, buf->release_norm_y, &rx, &ry);
            state->x = rx;
            state->y = ry;
        }
        state->down = 0;
        state->released = 1;
        state->clicked =
            (!was_dragging && distance_2d(state->start_x, state->start_y, state->x, state->y) <= slop) ? 1 : 0;
        state->dragging = 0;
    } else {
        state->down = 0;
        state->dragging = 0;
        if (state->kind == POINTER_KIND_TOUCH) {
            state->active = 0;
        }
    }

    buf->latched_press = 0;
    buf->latched_release = 0;
    buf->cancelled = 0;
    buf->left = 0;
    buf->scroll_y_accum = 0.0f;
}
