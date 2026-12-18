#ifndef INPUT_PROFILE_H
#define INPUT_PROFILE_H

// Client-side input device capabilities. Tracks how many human pads are currently available (e.g. 1 on
// touch-only mobile, 2 on desktop keyboard) and what device type drives each pad, so menus omit unavailable pads and
// a name is typed on the keyboard at hand. The screen never names a key: it names what a choice does, and its primary
// choice is Action 1's. Strictly client/UI-only — never included by the simulation engine.

#include <stdbool.h>
#include "key_states.h"

typedef enum {
    INPUT_DEVICE_KEYBOARD = 0,
    INPUT_DEVICE_TOUCH = 1,
    INPUT_DEVICE_GAMEPAD = 2,
} InputDeviceKind;

typedef struct {
    int available_human_pads;
    InputDeviceKind pad_device[HUMAN_PAD_COUNT];
    bool touch_overlay_active; // Host visibility, independent of which devices are seated in the match.
} InputProfile;

// Populate `profile` with desktop defaults (all HUMAN_PAD_COUNT pads available on keyboard).
void input_profile_set_defaults(InputProfile* profile);

// Configure `profile` with `available_pads` (clamped to [1, HUMAN_PAD_COUNT]) and pad 0's device.
// Additional pads (pad >= 1) default to keyboard.
void input_profile_configure(InputProfile* profile, int available_pads, InputDeviceKind pad0_device);

// Update a single pad's active device kind without disturbing other pads.
void input_profile_set_pad_device(InputProfile* profile, int pad_index, InputDeviceKind device);

// True if `pad_index` (0..HUMAN_PAD_COUNT-1) is currently available for human assignment.
int input_profile_pad_available(const InputProfile* profile, int pad_index);

// Query or update the active client profile (lazily initialized to desktop defaults).
const InputProfile* input_profile_get_active(void);
void input_profile_set_active(const InputProfile* profile);

#endif /* INPUT_PROFILE_H */
