#ifndef GAMEPAD_H
#define GAMEPAD_H

// Platform-independent gamepad normalization and mapping to logical human pads.
// Zero GLFW, Emscripten, or OS dependencies: desktop (GLFW standard gamepad) and browser
// (W3C Web Gamepad API) hosts fill normalized GamepadSnapshot values and delegate deadzone,
// 4-way/8-way directional snapping, and pad assignment here.

#include "key_states.h"

#define GAMEPAD_MAX_SLOTS 4
#define GAMEPAD_MAX_HOST_SLOTS 16
#define GAMEPAD_STICK_DEADZONE 0.35f
#define GAMEPAD_RIGHT_STICK_DEADZONE 0.45f

// Normalized button bitmask matching standard Xbox / DualSense / W3C / GLFW gamepad layouts.
#define GAMEPAD_BTN_SOUTH (1u << 0) // Xbox A / PlayStation Cross
#define GAMEPAD_BTN_EAST (1u << 1) // Xbox B / PlayStation Circle
#define GAMEPAD_BTN_WEST (1u << 2) // Xbox X / PlayStation Square
#define GAMEPAD_BTN_NORTH (1u << 3) // Xbox Y / PlayStation Triangle
#define GAMEPAD_BTN_LB (1u << 4)
#define GAMEPAD_BTN_RB (1u << 5)
#define GAMEPAD_BTN_BACK (1u << 6)
#define GAMEPAD_BTN_START (1u << 7)
#define GAMEPAD_BTN_DPAD_UP (1u << 8)
#define GAMEPAD_BTN_DPAD_RIGHT (1u << 9)
#define GAMEPAD_BTN_DPAD_DOWN (1u << 10)
#define GAMEPAD_BTN_DPAD_LEFT (1u << 11)

typedef struct {
    int connected;
    float left_x; // [-1, 1], right positive
    float left_y; // [-1, 1], down positive
    float right_x; // [-1, 1], right positive
    float right_y; // [-1, 1], down positive
    unsigned int buttons; // bitmask of GAMEPAD_BTN_*
} GamepadSnapshot;

typedef struct {
    int host_id[GAMEPAD_MAX_SLOTS]; // positive platform index + 1; zero means unused
} GamepadSlotMap;

// Keep connected IDs in their slots. A reserved slot keeps its ID even while absent.
// Each output is the index in host_ids for that slot, or -1 if disconnected.
void gamepad_sync_slots(
    GamepadSlotMap* map, const int* host_ids, int count, unsigned int reserved, int indices[GAMEPAD_MAX_SLOTS]
);

// Sample a single connected GamepadSnapshot into `pad_down` (ORing into existing bits).
// Returns 1 if the gamepad produced any input past deadzone this tick, 0 otherwise.
int gamepad_sample_single(const GamepadSnapshot* gp, int cardinal_only, unsigned char pad_down[KEY_COUNT]);

// Sample up to `slot_count` normalized gamepad snapshots into logical human pads [0..HUMAN_PAD_COUNT-1].
// Connected slots are compacted in order onto Pad 0 and Pad 1 and ORed into `logical_down`, so gamepads
// compose cleanly with keyboard and touch sources.
// `pad_cardinal[pad]` snaps that pad's left analog stick to strict 4-way (menus, batting) while leaving
// fielding pads in smooth 8-way diagonal mode (NULL defaults to strict 4-way on all pads); holding
// primary action also forces 4-way snapping so throwing always locks onto a single base.
// Sets `out_pad_active[pad]` to 1 iff that pad's gamepad produced any input past deadzone this tick.
// Returns the total number of connected gamepads observed across `slots`.
int gamepad_sample_pads(
    const GamepadSnapshot* slots, int slot_count, const int pad_cardinal[HUMAN_PAD_COUNT],
    unsigned char logical_down[HUMAN_PAD_COUNT][KEY_COUNT], int out_pad_active[HUMAN_PAD_COUNT]
);

#endif /* GAMEPAD_H */
