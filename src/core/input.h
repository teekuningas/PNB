#ifndef INPUT_H
#define INPUT_H

#include "key_config.h"
#include "key_states.h"

int init_input(KeyStates* keyStates);

// Project a physical keyboard snapshot into logical per-pad held states using `bindings` (ORs into
// `logical_down`, so callers can combine keyboard, touch overlay, or gamepad sources cleanly).
void input_sample_keyboard(
    const unsigned char phys_down[PHYS_KEY_COUNT], const KeyBindings* bindings,
    unsigned char logical_down[HUMAN_PAD_COUNT][KEY_COUNT]
);

// Derive per-frame `down`, `pressed`, and `released` edges from a combined logical pad snapshot.
void update_input_logical(KeyStates* keyStates, const unsigned char logical_down[HUMAN_PAD_COUNT][KEY_COUNT]);

// Convenience helper for keyboard-only hosts: samples `bindings` and updates edges.
void update_input(KeyStates* keyStates, const unsigned char phys_down[PHYS_KEY_COUNT], const KeyBindings* bindings);
void reset_input_state(KeyStates* keyStates);
void clear_released_keys(KeyStates* keyStates);

// True if any human pad released `key` this frame. Input source is independent
// of team control, so watcher-facing screens (e.g. game over) use this to accept
// input regardless of which team(s) the AI controlled. Only real pads are read,
// never the phantom CONTROL_AI slot.
int any_human_released(const KeyStates* keyStates, int key);

#endif /* INPUT_H */
