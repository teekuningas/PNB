/*
    Platform-specific GLFW keyboard polling. Maps the active KeyBindings (data/controls.cfg or
    built-in defaults) into the platform-independent KeyStates array read by menus and the human
    controller.
*/

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "key_config.h"
#include "key_states.h"
#include "session.h"
#include "input.h"

static int buttonsJustReleased[3][KEY_COUNT];

static int physical_key_to_glfw(PhysicalKey key)
{
    if (key >= PHYS_KEY_A && key <= PHYS_KEY_Z) {
        return GLFW_KEY_A + (int)(key - PHYS_KEY_A);
    }
    if (key >= PHYS_KEY_0 && key <= PHYS_KEY_9) {
        return GLFW_KEY_0 + (int)(key - PHYS_KEY_0);
    }
    if (key >= PHYS_KEY_F1 && key <= PHYS_KEY_F12) {
        return GLFW_KEY_F1 + (int)(key - PHYS_KEY_F1);
    }

    switch (key) {
    case PHYS_KEY_UP:
        return GLFW_KEY_UP;
    case PHYS_KEY_DOWN:
        return GLFW_KEY_DOWN;
    case PHYS_KEY_LEFT:
        return GLFW_KEY_LEFT;
    case PHYS_KEY_RIGHT:
        return GLFW_KEY_RIGHT;
    case PHYS_KEY_ENTER:
        return GLFW_KEY_ENTER;
    case PHYS_KEY_SPACE:
        return GLFW_KEY_SPACE;
    case PHYS_KEY_TAB:
        return GLFW_KEY_TAB;
    case PHYS_KEY_BACKSPACE:
        return GLFW_KEY_BACKSPACE;
    case PHYS_KEY_ESCAPE:
        return GLFW_KEY_ESCAPE;
    case PHYS_KEY_LEFT_SHIFT:
        return GLFW_KEY_LEFT_SHIFT;
    case PHYS_KEY_RIGHT_SHIFT:
        return GLFW_KEY_RIGHT_SHIFT;
    case PHYS_KEY_LEFT_CTRL:
        return GLFW_KEY_LEFT_CONTROL;
    case PHYS_KEY_RIGHT_CTRL:
        return GLFW_KEY_RIGHT_CONTROL;
    case PHYS_KEY_LEFT_ALT:
        return GLFW_KEY_LEFT_ALT;
    case PHYS_KEY_RIGHT_ALT:
        return GLFW_KEY_RIGHT_ALT;
    case PHYS_KEY_COMMA:
        return GLFW_KEY_COMMA;
    case PHYS_KEY_PERIOD:
        return GLFW_KEY_PERIOD;
    case PHYS_KEY_SLASH:
        return GLFW_KEY_SLASH;
    case PHYS_KEY_SEMICOLON:
        return GLFW_KEY_SEMICOLON;
    case PHYS_KEY_APOSTROPHE:
        return GLFW_KEY_APOSTROPHE;
    case PHYS_KEY_MINUS:
        return GLFW_KEY_MINUS;
    case PHYS_KEY_EQUAL:
        return GLFW_KEY_EQUAL;
    case PHYS_KEY_LEFT_BRACKET:
        return GLFW_KEY_LEFT_BRACKET;
    case PHYS_KEY_RIGHT_BRACKET:
        return GLFW_KEY_RIGHT_BRACKET;
    case PHYS_KEY_BACKSLASH:
        return GLFW_KEY_BACKSLASH;
    case PHYS_KEY_GRAVE:
        return GLFW_KEY_GRAVE_ACCENT;
    default:
        return GLFW_KEY_UNKNOWN;
    }
}

// One key, three readings (see KeyStates). `down` is a level: 1 for as long as the key is held.
// `pressed` and `released` are one-frame EDGES on either side of that level — pressed on the frame
// the key goes down, released on the frame after it comes up.
static void poll_key(KeyStates* keys, GLFWwindow* window, PhysicalKey phys_key, int keyCode, int index)
{
    int glfw_key = physical_key_to_glfw(phys_key);
    int is_down = (glfw_key != GLFW_KEY_UNKNOWN && glfwGetKey(window, glfw_key) == GLFW_PRESS);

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

void update_input(StateInfo* stateInfo, GLFWwindow* window)
{
    KeyStates* keys = stateInfo->key_states;
    const KeyBindings* bindings = key_config_get_active();

    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        const PadBindings* b = &bindings->pads[pad];
        poll_key(keys, window, b->strafe_right, KEY_PLUS, pad);
        poll_key(keys, window, b->strafe_left, KEY_MINUS, pad);
        poll_key(keys, window, b->second_action, KEY_1, pad);
        poll_key(keys, window, b->action, KEY_2, pad);
        poll_key(keys, window, b->left, KEY_LEFT, pad);
        poll_key(keys, window, b->right, KEY_RIGHT, pad);
        poll_key(keys, window, b->up, KEY_UP, pad);
        poll_key(keys, window, b->down, KEY_DOWN, pad);
    }

    // Shared pause key is recorded on pad 0; callers check any_human_released(..., KEY_HOME).
    poll_key(keys, window, bindings->pause, KEY_HOME, 0);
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
