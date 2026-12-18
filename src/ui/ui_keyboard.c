#include "ui_keyboard.h"

#include <stdio.h>
#include <string.h>
#include "i18n.h"

enum {
    KEY_ROW_LETTERS = 11, // the first two rows; the third has nine
    KEY_BACKSPACE = 31,
    KEY_SHIFT = 32,
    KEY_SPACE = 33,
    KEY_CANCEL = 34,
    KEY_OK = 35,
};

static const char* const LOWER[KEY_BACKSPACE] = {
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p",        "\xC3\xA5", // å
    "a", "s", "d", "f", "g", "h", "j", "k", "l", "\xC3\xB6", "\xC3\xA4", // ö ä
    "z", "x", "c", "v", "b", "n", "m", "-", "'",
};

static const char* const UPPER[KEY_BACKSPACE] = {
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P",        "\xC3\x85", // Å
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "\xC3\x96", "\xC3\x84", // Ö Ä
    "Z", "X", "C", "V", "B", "N", "M", "-", "'",
};

// The panel sits in the lower half of the screen, and shows the text it types on its own top line, so it may
// cover the field it edits.
static const float PANEL_X = 360.0f;
static const float PANEL_Y = 560.0f;
static const float PANEL_W = 1200.0f;
static const float PANEL_H = 500.0f;
static const float KEY_W = 96.0f;
static const float KEY_H = 82.0f;
static const float KEY_GAP = 10.0f;
static const float KEYS_X = 382.0f; // PANEL_X + (PANEL_W - (11 * KEY_W + 10 * KEY_GAP)) / 2
static const float KEYS_Y = 668.0f;

UiRect ui_keyboard_rect(void)
{
    return (UiRect){PANEL_X, PANEL_Y, PANEL_W, PANEL_H};
}

UiRect ui_keyboard_text_rect(void)
{
    return (UiRect){KEYS_X, PANEL_Y + 22.0f, 11.0f * KEY_W + 10.0f * KEY_GAP, 70.0f};
}

UiRect ui_keyboard_key_rect(int key)
{
    const float step = KEY_W + KEY_GAP;
    if (key >= 0 && key < 2 * KEY_ROW_LETTERS) {
        const int row = key / KEY_ROW_LETTERS;
        const int col = key % KEY_ROW_LETTERS;
        return (UiRect){KEYS_X + (float)col * step, KEYS_Y + (float)row * (KEY_H + KEY_GAP), KEY_W, KEY_H};
    }
    const float row2_y = KEYS_Y + 2.0f * (KEY_H + KEY_GAP);
    const float row3_y = KEYS_Y + 3.0f * (KEY_H + KEY_GAP);
    if (key >= 2 * KEY_ROW_LETTERS && key < KEY_BACKSPACE) {
        return (UiRect){KEYS_X + (float)(key - 2 * KEY_ROW_LETTERS) * step, row2_y, KEY_W, KEY_H};
    }
    switch (key) {
    case KEY_BACKSPACE:
        return (UiRect){KEYS_X + 9.0f * step, row2_y, 2.0f * KEY_W + KEY_GAP, KEY_H};
    case KEY_SHIFT:
        return (UiRect){KEYS_X, row3_y, 2.0f * KEY_W + KEY_GAP, KEY_H};
    case KEY_SPACE:
        return (UiRect){KEYS_X + 2.0f * step, row3_y, 5.0f * KEY_W + 4.0f * KEY_GAP, KEY_H};
    case KEY_CANCEL:
        return (UiRect){KEYS_X + 7.0f * step, row3_y, 2.0f * KEY_W + KEY_GAP, KEY_H};
    case KEY_OK:
        return (UiRect){KEYS_X + 9.0f * step, row3_y, 2.0f * KEY_W + KEY_GAP, KEY_H};
    default:
        return (UiRect){0.0f, 0.0f, 0.0f, 0.0f};
    }
}

const char* ui_keyboard_key_label(const UiKeyboard* kb, int key)
{
    if (key >= 0 && key < KEY_BACKSPACE) {
        return (kb != NULL && kb->shift) ? UPPER[key] : LOWER[key];
    }
    switch (key) {
    case KEY_BACKSPACE:
        return i18n_get(STR_KEYBOARD_ERASE);
    case KEY_SHIFT:
        return "Aa";
    case KEY_SPACE:
        return i18n_get(STR_KEYBOARD_SPACE);
    case KEY_CANCEL:
        return i18n_get(STR_KEYBOARD_CANCEL);
    case KEY_OK:
        return i18n_get(STR_KEYBOARD_DONE);
    default:
        return "";
    }
}

int ui_keyboard_key_is_ok(int key)
{
    return key == KEY_OK;
}

void ui_keyboard_focus_items(UiFocusItem items[UI_KEYBOARD_KEY_COUNT])
{
    for (int k = 0; k < UI_KEYBOARD_KEY_COUNT; k++) {
        items[k] = (UiFocusItem){ui_keyboard_key_rect(k), 1};
    }
}

void ui_keyboard_follow_text(UiKeyboard* kb, const char* text)
{
    if (kb == NULL) return;
    const size_t len = (text != NULL) ? strlen(text) : 0u;
    kb->shift = (len == 0u || text[len - 1u] == ' ' || text[len - 1u] == '-') ? 1 : 0;
}

int ui_keyboard_wanted(const PointerState* pointer, InputDeviceKind pad_device)
{
    if (pointer != NULL && pointer->active && pointer->clicked) return 1;
    return pad_device != INPUT_DEVICE_KEYBOARD;
}

void ui_keyboard_open(UiKeyboard* kb, int visible, const char* text)
{
    if (kb == NULL) return;
    kb->visible = visible ? 1 : 0;
    kb->focus = KEY_OK; // an unchanged name is one press away
    ui_keyboard_follow_text(kb, text);
}

void ui_keyboard_press(UiKeyboard* kb, int key, RawInputState* out)
{
    if (kb == NULL || out == NULL) return;
    raw_input_clear(out);
    if (key >= 0 && key < KEY_BACKSPACE) {
        snprintf(out->text_utf8, sizeof(out->text_utf8), "%s", ui_keyboard_key_label(kb, key));
        kb->shift = 0;
    } else if (key == KEY_SPACE) {
        snprintf(out->text_utf8, sizeof(out->text_utf8), " ");
    } else if (key == KEY_BACKSPACE) {
        out->backspace_pressed = 1;
    } else if (key == KEY_SHIFT) {
        kb->shift = !kb->shift;
    } else if (key == KEY_CANCEL) {
        out->cancel_pressed = 1;
    } else if (key == KEY_OK) {
        out->confirm_pressed = 1;
    }
}
