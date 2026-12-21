#ifndef POINTER_STATE_H
#define POINTER_STATE_H

// Client-side normalized 2D pointer state (mouse on desktop, touch/mouse on web/mobile),
// expressed in virtual 1920x1080 coordinates (top-left origin, Y down). Strictly client/UI-only:
// never included by the simulation engine and never part of World snapshots.

#define POINTER_TAP_SLOP_PX 18.0f // virtual units
#define POINTER_TAP_SLOP_REFERENCE_PX 8.0f // Android's touch slop, 8 dp

typedef enum {
    POINTER_KIND_NONE = 0,
    POINTER_KIND_MOUSE = 1,
    POINTER_KIND_TOUCH = 2,
} PointerKind;

typedef struct {
    float x;
    float y;
    float start_x;
    float start_y;
    float delta_x;
    float delta_y;
    float scroll_y; // Vertical wheel delta this tick in virtual pixels (+ = scroll down)
    int active; // 1 when pointer is inside/valid over the active viewport
    int down; // 1 while primary button or finger is held
    int pressed; // 1 on the tick the press began
    int released; // 1 on the tick the press ended
    int clicked; // 1 on release iff the gesture stayed within POINTER_TAP_SLOP_PX (clean tap/click)
    int dragging; // 1 while held after moving past POINTER_TAP_SLOP_PX
    int moved; // 1 if position moved since previous tick (guards mouse hover against fighting keyboard)
    PointerKind kind;
} PointerState;

// Host-side event accumulator fed by GLFW callbacks or DOM pointer/wheel listeners between 50 Hz ticks.
// Latches quick press/release transitions so sub-20 ms taps are never lost between fixed ticks.
typedef struct {
    float norm_x;
    float norm_y;
    float press_norm_x;
    float press_norm_y;
    float release_norm_x;
    float release_norm_y;
    float scroll_y_accum;
    int has_position;
    int is_down;
    int latched_press;
    int latched_release;
    int cancelled;
    int left;
    PointerKind kind;
} PointerInputBuffer;

// Several fingers at once: each is a pointer with a name of its own, from its landing to its lifting. A host adds to
// them between ticks; the tick that hears a finger lift is the last to hear of it.
#define POINTER_CONTACTS_MAX 8

typedef struct {
    int id; // the host's name for the finger, never 0; 0 when this place is free
    PointerInputBuffer events;
} PointerContact;

typedef struct {
    PointerContact contact[POINTER_CONTACTS_MAX];
} PointerContacts;

#endif /* POINTER_STATE_H */
