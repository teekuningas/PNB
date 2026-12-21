#ifndef HOST_INPUT_H
#define HOST_INPUT_H

// What a host's devices say in one tick: facts only, in the devices' own terms. Every host (the desktop window, the
// browser page, a tool that plays a script) fills the same value, and the app alone turns it into routed commands, so
// no host knows the bindings, the seats or the gesture rules, and no two hosts can disagree about them.

#include "gamepad.h"
#include "key_config.h"
#include "key_states.h"
#include "pointer_state.h"
#include "raw_input.h"

typedef struct {
    // Keyboards: whether one is there at all (a phone has none until a key is pressed), and which physical keys are
    // down. A host latches a press shorter than a tick, so it is down for at least one.
    int keyboard_present;
    unsigned char keys_down[PHYS_KEY_COUNT];

    // The touch deck: whether it is there, whether the host's touch layout is active on this surface, its logical
    // keys, and the holds it gave up without a release (a finger slid off, the page lost focus).
    int touch_present;
    int touch_overlay_active;
    unsigned char touch_down[KEY_COUNT];
    unsigned char touch_cancelled[KEY_COUNT];

    // Gamepads, each in the slot the app asked to keep it in.
    GamepadSnapshot gamepads[GAMEPAD_MAX_SLOTS];

    // The pointer's events since the last tick (pointer_buffer_take), and the text typed.
    PointerInputBuffer pointer;
    RawInputState text;
} HostInput;

// What the app tells a host before it reads its devices: which gamepad slots keep their pads while they are away.
typedef struct {
    unsigned int reserved_gamepad_slots;
} HostInputRequest;

#endif /* HOST_INPUT_H */
