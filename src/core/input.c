/*
    Platform-independent keyboard edge detection. Maps active KeyBindings (data/controls.cfg or
    built-in defaults) and a host-supplied physical key-down snapshot into the KeyStates array read
    by menus and the human controller. Zero GLFW/browser dependencies — desktop and WebAssembly
    hosts supply the physical key-down snapshot directly.
*/

#include "input.h"
#include "key_config.h"
#include "key_states.h"
#include "session.h"

static int buttonsJustReleased[3][KEY_COUNT];

// One key, three readings (see KeyStates). `down` is a level: 1 for as long as the key is held.
// `pressed` and `released` are one-frame EDGES on either side of that level — pressed on the frame
// the key goes down, released on the frame after it comes up.
static void
poll_key(KeyStates* keys, const unsigned char phys_down[PHYS_KEY_COUNT], PhysicalKey phys_key, int keyCode, int index)
{
    int is_down = (phys_key > PHYS_KEY_NONE && phys_key < PHYS_KEY_COUNT && phys_down[phys_key] != 0);

    if (is_down) {
        keys->pressed[index][keyCode] = (keys->down[index][keyCode] == 0) ? 1 : 0;
        keys->down[index][keyCode] = 1;
    } else {
        keys->pressed[index][keyCode] = 0;
        if (keys->down[index][keyCode] == 1) {
            keys->released[index][keyCode] = 1;
            keys->down[index][keyCode] = 0;
            buttonsJustReleased[index][keyCode] = 1;
        } else if (buttonsJustReleased[index][keyCode] == 1) {
            buttonsJustReleased[index][keyCode] = 0;
            keys->released[index][keyCode] = 0;
        }
    }
}

int init_input(StateInfo* stateInfo)
{
    reset_input_state(stateInfo->key_states);
    return 0;
}

void reset_input_state(KeyStates* keyStates)
{
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < KEY_COUNT; i++) {
            keyStates->released[j][i] = 0;
            keyStates->pressed[j][i] = 0;
            keyStates->down[j][i] = 0;
            buttonsJustReleased[j][i] = 0;
        }
    }
}

void update_input(StateInfo* stateInfo, const unsigned char phys_down[PHYS_KEY_COUNT])
{
    KeyStates* keys = stateInfo->key_states;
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
