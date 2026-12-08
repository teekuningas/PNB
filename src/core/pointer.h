#ifndef POINTER_H
#define POINTER_H

// Platform-independent 2D pointer edge detection and surface-to-virtual coordinate projection.
// Mirrors src/core/input.h for mouse and touch: zero GLFW/browser/OpenGL dependencies.

#include "pointer_state.h"

void pointer_reset(PointerState* state);
void pointer_clear_edges(PointerState* state);

void pointer_buffer_reset(PointerInputBuffer* buf);
void pointer_buffer_move(PointerInputBuffer* buf, float norm_x, float norm_y, PointerKind kind);
void pointer_buffer_leave(PointerInputBuffer* buf);
void pointer_buffer_press(PointerInputBuffer* buf, float norm_x, float norm_y, PointerKind kind);
void pointer_buffer_release(PointerInputBuffer* buf, float norm_x, float norm_y, PointerKind kind);
void pointer_buffer_cancel(PointerInputBuffer* buf);
void pointer_buffer_scroll(PointerInputBuffer* buf, float delta_y_virtual_px);

// Advance `state` for one 50 Hz tick from host-accumulated `buf`, mapping normalized [0..1]
// surface coordinates into virtual 1920x1080 space and draining one-tick latches in `buf`.
void pointer_update(PointerState* state, PointerInputBuffer* buf, int fb_width, int fb_height);

#endif /* POINTER_H */
