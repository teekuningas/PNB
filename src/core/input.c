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
static void poll_logical_key(KeyStates* keys, int is_down, int keyCode, int index)
{
    int level = is_down ? 1 : 0;
    int was_down = keys->down[index][keyCode];

    keys->pressed[index][keyCode] = (level && !was_down) ? 1 : 0;
    keys->released[index][keyCode] = (!level && was_down) ? 1 : 0;
    keys->down[index][keyCode] = level;
}

static int phys_key_is_down(const unsigned char phys_down[PHYS_KEY_COUNT], PhysicalKey phys_key)
{
    return (phys_key > PHYS_KEY_NONE && phys_key < PHYS_KEY_COUNT && phys_down[phys_key] != 0) ? 1 : 0;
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

void input_sample_keyboard(
    const unsigned char phys_down[PHYS_KEY_COUNT], const KeyBindings* bindings,
    unsigned char logical_down[HUMAN_PAD_COUNT][KEY_COUNT]
)
{
    if (!phys_down || !bindings || !logical_down) return;

    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        const PadBindings* b = &bindings->pads[pad];
        if (phys_key_is_down(phys_down, b->strafe_right)) logical_down[pad][KEY_PLUS] = 1;
        if (phys_key_is_down(phys_down, b->strafe_left)) logical_down[pad][KEY_MINUS] = 1;
        if (phys_key_is_down(phys_down, b->second_action)) logical_down[pad][KEY_1] = 1;
        if (phys_key_is_down(phys_down, b->action)) logical_down[pad][KEY_2] = 1;
        if (phys_key_is_down(phys_down, b->left)) logical_down[pad][KEY_LEFT] = 1;
        if (phys_key_is_down(phys_down, b->right)) logical_down[pad][KEY_RIGHT] = 1;
        if (phys_key_is_down(phys_down, b->up)) logical_down[pad][KEY_UP] = 1;
        if (phys_key_is_down(phys_down, b->down)) logical_down[pad][KEY_DOWN] = 1;
    }

    // Shared pause key is recorded on pad 0; callers check any_human_released(..., KEY_HOME).
    if (phys_key_is_down(phys_down, bindings->pause)) logical_down[0][KEY_HOME] = 1;
}

void update_input_logical(KeyStates* keys, const unsigned char logical_down[HUMAN_PAD_COUNT][KEY_COUNT])
{
    if (!keys || !logical_down) return;

    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        for (int code = 0; code < KEY_COUNT; code++) {
            poll_logical_key(keys, logical_down[pad][code], code, pad);
        }
    }
}

void update_input(KeyStates* keys, const unsigned char phys_down[PHYS_KEY_COUNT], const KeyBindings* bindings)
{
    unsigned char logical_down[HUMAN_PAD_COUNT][KEY_COUNT] = {{0}};
    input_sample_keyboard(phys_down, bindings, logical_down);
    update_input_logical(keys, logical_down);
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
