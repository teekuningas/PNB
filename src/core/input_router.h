#ifndef INPUT_ROUTER_H
#define INPUT_ROUTER_H

// Client-side physical input source tracker and logical pad router.
// Separates physical devices (Keyboard 1/2, Gamepads 1..4, Touch) from logical match pads
// (Pad 0 / P1 and Pad 1 / P2), enabling explicit NHL/FC-style Side Select and mixed-device
// local multiplayer (e.g., Keyboard 1 vs Gamepad 1) with zero engine changes.
// Pure C, zero GLFW/OpenGL/Emscripten dependencies — compiled directly into the unit suite.

#include <stddef.h>
#include "i18n.h"
#include "input_profile.h"
#include "key_config.h"
#include "key_states.h"

typedef enum {
    INPUT_SRC_NONE = -1,
    INPUT_SRC_KEYBOARD_1 = 0, // KeyBindings::pads[0] (default Arrows + Enter/RShift)
    INPUT_SRC_KEYBOARD_2 = 1, // KeyBindings::pads[1] (default WASD + G/F)
    INPUT_SRC_GAMEPAD_0 = 2,
    INPUT_SRC_GAMEPAD_1 = 3,
    INPUT_SRC_GAMEPAD_2 = 4,
    INPUT_SRC_GAMEPAD_3 = 5,
    INPUT_SRC_TOUCH = 6,
    INPUT_SRC_COUNT = 7,
} InputSource;

typedef struct {
    int present[INPUT_SRC_COUNT];
    unsigned char down[INPUT_SRC_COUNT][KEY_COUNT];
    unsigned char pause_down;
} InputSourceFrame;

typedef struct {
    int present[INPUT_SRC_COUNT];
    unsigned char down[INPUT_SRC_COUNT][KEY_COUNT];
    unsigned char pressed[INPUT_SRC_COUNT][KEY_COUNT];
    unsigned char released[INPUT_SRC_COUNT][KEY_COUNT];

    // When routing_active == 0 (menus / Season / default):
    //   Pad 0 receives Keyboard 1 | Touch | first connected gamepad;
    //   Pad 1 receives Keyboard 2 | second connected gamepad.
    // When routing_active == 1 (set by Side Select for a match):
    //   Pad p receives ONLY pad_source[p] (plus shared pause on Pad 0).
    int routing_active;
    InputSource pad_source[HUMAN_PAD_COUNT];

    // Most recently active physical device (used by Side Select to pre-slot the navigating player).
    InputSource last_active_source;
} InputRouter;

// Initialize a fresh router with desktop defaults (unrouted, no keys held).
void input_router_init(InputRouter* router);

// Clear held levels and edges without changing match routing (used on window focus loss).
void input_router_reset_input(InputRouter* router);

// Drop pressed/released edges across all sources without touching held levels (used on menu transitions).
void input_router_clear_edges(InputRouter* router);

// Activate explicit per-pad source routing for a match (pad_source[p] == INPUT_SRC_NONE leaves pad unmapped). The
// InputProfile follows on the next input_router_step, which derives it from the routing every tick.
void input_router_set_match_routing(InputRouter* router, InputSource pad0_source, InputSource pad1_source);

// Return to unrouted menu/default mode where all connected sources compose onto Pad 0 / Pad 1.
void input_router_clear_match_routing(InputRouter* router);

// Bitmask of the gamepad slots held by the current match, even if they are disconnected.
unsigned int input_router_reserved_gamepad_slots(const InputRouter* router);

// Step one tick: compute per-source edges, route sources into `out_keys`, and update `out_profile` (if non-NULL).
void input_router_step(
    InputRouter* router, const InputSourceFrame* frame, KeyStates* out_keys, InputProfile* out_profile
);

// Determine whether physical gamepad slot `gp_slot` (0..3) should snap its left stick to strict 4-way
// based on `pad_cardinal[0..HUMAN_PAD_COUNT-1]` and the current routing state.
int input_router_gamepad_cardinal(const InputRouter* router, int gp_slot, const int pad_cardinal[HUMAN_PAD_COUNT]);

// The kind of device a source is: a keyboard half, a gamepad, or the touch screen's pad.
InputDeviceKind input_source_device_kind(InputSource src);

// True if `src` is a valid source enum value in [0, INPUT_SRC_COUNT).
int input_source_is_valid(InputSource src);

// Localized human-readable label for a physical input source (e.g., "Näppäimistö 1 (Nuolet)", "Peliohjain 1").
void input_source_format_label(InputSource src, const KeyBindings* bindings, Language lang, char* out, size_t out_size);

#endif /* INPUT_ROUTER_H */
