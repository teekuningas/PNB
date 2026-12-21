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

typedef enum { FULLSCREEN_NONE = 0, FULLSCREEN_OFF, FULLSCREEN_ON } HostFullscreen;

typedef struct {
    // Keyboards: whether one is there at all (a phone has none until a key is pressed), and which physical keys are
    // down. A host latches a press shorter than a tick, so it is down for at least one.
    int keyboard_present;
    unsigned char keys_down[PHYS_KEY_COUNT];

    // The fingers on the screen, each a pointer with a name; and whether the host can give the game the whole screen
    // and has, for the button that asks for it.
    PointerContacts fingers;
    HostFullscreen fullscreen;

    // Gamepads, each in the slot the app asked to keep it in.
    GamepadSnapshot gamepads[GAMEPAD_MAX_SLOTS];

    // The mouse's events since the last tick (pointer_buffer_take), and the text typed.
    PointerInputBuffer pointer;
    RawInputState text;
} HostInput;

// What the app tells a host before it reads its devices: which gamepad slots keep their pads while they are away.
typedef struct {
    unsigned int reserved_gamepad_slots;
} HostInputRequest;

#endif /* HOST_INPUT_H */
