#ifndef POINTER_H
#define POINTER_H

// Platform-independent 2D pointer edge detection and surface-to-virtual coordinate projection.
// Mirrors src/core/input.h for mouse and touch: zero GLFW/browser/OpenGL dependencies.

#include "pointer_state.h"
#include "screen.h"

void pointer_reset(PointerState* state);
void pointer_clear_edges(PointerState* state);

void pointer_buffer_reset(PointerInputBuffer* buf);
void pointer_buffer_move(PointerInputBuffer* buf, float norm_x, float norm_y, PointerKind kind);
void pointer_buffer_leave(PointerInputBuffer* buf);
void pointer_buffer_press(PointerInputBuffer* buf, float norm_x, float norm_y, PointerKind kind);
void pointer_buffer_release(PointerInputBuffer* buf, float norm_x, float norm_y, PointerKind kind);
void pointer_buffer_cancel(PointerInputBuffer* buf);
void pointer_buffer_scroll(PointerInputBuffer* buf, float delta_y_virtual_px);
// The events since the last tick, as a value; the host's accumulator keeps its position and hold and drops its latches.
PointerInputBuffer pointer_buffer_take(PointerInputBuffer* buf);

// The same events for fingers, by name. A finger past the last free place is not heard.
void pointer_contact_press(PointerContacts* fingers, int id, float norm_x, float norm_y);
void pointer_contact_move(PointerContacts* fingers, int id, float norm_x, float norm_y);
void pointer_contact_release(PointerContacts* fingers, int id, float norm_x, float norm_y);
void pointer_contact_cancel(PointerContacts* fingers, int id);
// The fingers since the last tick, as a value; those that lifted or were cancelled then free their places.
PointerContacts pointer_contacts_take(PointerContacts* fingers);

// Advance `state` for one 50 Hz tick from host-accumulated `buf`, mapping normalized [0..1]
// surface coordinates into the screen's 2D frame and draining one-tick latches in `buf`.
void pointer_update(PointerState* state, PointerInputBuffer* buf, const ScreenGeometry* screen);

// How far a press may wander, in virtual units, and still be a tap on this screen: POINTER_TAP_SLOP_PX, and never
// less than POINTER_TAP_SLOP_REFERENCE_PX for the eye and the finger.
float pointer_tap_slop(const ScreenGeometry* screen);

#endif /* POINTER_H */
