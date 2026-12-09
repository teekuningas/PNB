#ifndef INPUT_PROFILE_H
#define INPUT_PROFILE_H

// Client-side input device capabilities and control label formatting.
// Tracks how many human pads are currently available (e.g. 1 on touch-only mobile, 2 on desktop
// keyboard) and what device type drives each pad, so menus omit unavailable pads and hints match
// the active device. Strictly client/UI-only — never included by the simulation engine.

#include <stddef.h>
#include "i18n.h"
#include "key_config.h"
#include "key_states.h"

typedef enum {
    INPUT_DEVICE_KEYBOARD = 0,
    INPUT_DEVICE_TOUCH = 1,
    INPUT_DEVICE_GAMEPAD = 2,
} InputDeviceKind;

typedef enum {
    INPUT_CONTROL_UP = 0,
    INPUT_CONTROL_DOWN,
    INPUT_CONTROL_LEFT,
    INPUT_CONTROL_RIGHT,
    INPUT_CONTROL_ACTION,
    INPUT_CONTROL_SECOND_ACTION,
    INPUT_CONTROL_STRAFE_LEFT,
    INPUT_CONTROL_STRAFE_RIGHT,
    INPUT_CONTROL_PAUSE,
} InputControlRole;

typedef struct {
    int available_human_pads;
    InputDeviceKind pad_device[HUMAN_PAD_COUNT];
    // Which KeyBindings::pads[] entry (0 or 1) feeds each logical pad when its device is keyboard.
    // Defaults to {0, 1}; Side Select can route Keyboard 2 (WASD) onto Pad 0 (P1) so HUD hints
    // still match the physical keys that player is actually pressing.
    int pad_kb_slot[HUMAN_PAD_COUNT];
} InputProfile;

// Populate `profile` with desktop defaults (all HUMAN_PAD_COUNT pads available on keyboard).
void input_profile_set_defaults(InputProfile* profile);

// Configure `profile` with `available_pads` (clamped to [1, HUMAN_PAD_COUNT]) and pad 0's device.
// Additional pads (pad >= 1) default to keyboard.
void input_profile_configure(InputProfile* profile, int available_pads, InputDeviceKind pad0_device);

// Update a single pad's active device kind without disturbing other pads.
void input_profile_set_pad_device(InputProfile* profile, int pad_index, InputDeviceKind device);

// Update which keyboard binding slot (0 or 1) corresponds to `pad_index`.
void input_profile_set_pad_kb_slot(InputProfile* profile, int pad_index, int kb_slot);

// True if `pad_index` (0..HUMAN_PAD_COUNT-1) is currently available for human assignment.
int input_profile_pad_available(const InputProfile* profile, int pad_index);

// Pure localized label for one logical control role on `pad_index`.
// Delegates to key_config_key_label for keyboard pads; returns touch overlay labels for touch pads.
const char* input_profile_control_label(
    const InputProfile* profile, const KeyBindings* bindings, int pad_index, InputControlRole role, Language lang
);

// Pure localized direction-group formatter ("Nuolet"/"Arrows" or "W, A, S, D" on keyboard;
// "Ohjain"/"Ristiohjain" or "D-pad" on touch).
void input_profile_format_directions(
    const InputProfile* profile, const KeyBindings* bindings, int pad_index, Language lang, int compact, char* out,
    size_t out_size
);

// Query or update the active client profile (lazily initialized to desktop defaults).
const InputProfile* input_profile_get_active(void);
void input_profile_set_active(const InputProfile* profile);

#endif /* INPUT_PROFILE_H */
