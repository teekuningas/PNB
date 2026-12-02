/*
    Platform-independent keyboard edge detection. Maps active KeyBindings (data/controls.cfg or
    built-in defaults) and a host-supplied physical key-down snapshot into the KeyStates array read
    by menus and the human controller. Zero GLFW/browser dependencies — desktop and WebAssembly
    hosts supply the physical key-down snapshot directly.
*/

#include "input.h"
#include "key_config.h"
#include "key_states.h"

// One key, three readings (see KeyStates). `down` is a level: 1 for as long as the key is held.
// `pressed` and `released` are one-frame EDGES on either side of that level — derived directly
// from the transition between the previous frame's `down` and this frame's `is_down`, so a rapid
// release-then-repress on consecutive ticks clears `released` cleanly with zero hidden static state.
static void
poll_key(KeyStates* keys, const unsigned char phys_down[PHYS_KEY_COUNT], PhysicalKey phys_key, int keyCode, int index)
{
    int is_down = (phys_key > PHYS_KEY_NONE && phys_key < PHYS_KEY_COUNT && phys_down[phys_key] != 0) ? 1 : 0;
    int was_down = keys->down[index][keyCode];

    keys->pressed[index][keyCode] = (is_down && !was_down) ? 1 : 0;
    keys->released[index][keyCode] = (!is_down && was_down) ? 1 : 0;
    keys->down[index][keyCode] = is_down;
}

int init_input(KeyStates* keyStates)
{
    reset_input_state(keyStates);
    return 0;
}

void reset_input_state(KeyStates* keyStates)
{
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < KEY_COUNT; i++) {
            keyStates->released[j][i] = 0;
            keyStates->pressed[j][i] = 0;
            keyStates->down[j][i] = 0;
        }
    }
}

void update_input(KeyStates* keys, const unsigned char phys_down[PHYS_KEY_COUNT])
{
    const KeyBindings* bindings = key_config_get_active();

    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        const PadBindings* b = &bindings->pads[pad];
        poll_key(keys, phys_down, b->strafe_right, KEY_PLUS, pad);
        poll_key(keys, phys_down, b->strafe_left, KEY_MINUS, pad);
        poll_key(keys, phys_down, b->second_action, KEY_1, pad);
        poll_key(keys, phys_down, b->action, KEY_2, pad);
        poll_key(keys, phys_down, b->left, KEY_LEFT, pad);
        poll_key(keys, phys_down, b->right, KEY_RIGHT, pad);
        poll_key(keys, phys_down, b->up, KEY_UP, pad);
        poll_key(keys, phys_down, b->down, KEY_DOWN, pad);
    }

    // Shared pause key is recorded on pad 0; callers check any_human_released(..., KEY_HOME).
    poll_key(keys, phys_down, bindings->pause, KEY_HOME, 0);
}

// Drop both edges without touching `down`. A screen that consumes a key so the next screen does not
// also act on it has to drop the press as well as the release, or the edge it swallowed on one side
// of the transition arrives on the other.
void clear_released_keys(KeyStates* keyStates)
{
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < KEY_COUNT; i++) {
            keyStates->released[j][i] = 0;
            keyStates->pressed[j][i] = 0;
        }
    }
}

int any_human_released(const KeyStates* keyStates, int key)
{
    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        if (keyStates->released[pad][key]) {
            return 1;
        }
    }
    return 0;
}
