#ifndef UI_KEYBOARD_H
#define UI_KEYBOARD_H

// The on-screen keyboard: how a name is typed without a physical keyboard. A touch screen taps its keys and
// a gamepad walks them with the arrows, through the same focus table every other control uses. A key press
// comes out as the RawInputState a physical keyboard would have sent, so a name field has one editing path
// whichever device types into it. Pure and GL-free; ui_draw draws it.

#include <stddef.h>
#include "raw_input.h"
#include "ui_layout.h"

// Three rows of Finnish letters, then Shift, Space, Backspace and OK.
#define UI_KEYBOARD_KEY_COUNT 35

typedef struct {
    int visible; // 1 while the keyboard is up
    int focus; // the key the arrows rest on
    int shift; // the next letter is a capital
} UiKeyboard;

// Bring the keyboard up (`visible` 1) or keep it down for a physical keyboard (`visible` 0), for editing `text`.
void ui_keyboard_open(UiKeyboard* kb, int visible, const char* text);

// The panel, the line that shows the text being typed, and one key's rect.
UiRect ui_keyboard_rect(void);
UiRect ui_keyboard_text_rect(void);
UiRect ui_keyboard_key_rect(int key);

// What a key shows: its letter in the case it would type now, or a special key's mark.
const char* ui_keyboard_key_label(const UiKeyboard* kb, int key);
int ui_keyboard_key_is_ok(int key);

void ui_keyboard_focus_items(UiFocusItem items[UI_KEYBOARD_KEY_COUNT]);

// One key pressed: writes into `out` what a physical keyboard would have sent (a character, Backspace, or
// Enter for OK). Shift is a one-shot capital; ui_keyboard_follow_text sets it again where a word starts, so
// names come out capitalised without asking.
void ui_keyboard_press(UiKeyboard* kb, int key, RawInputState* out);

// After the text changed: the next letter starts a word when the text is empty or ends in a space or hyphen.
void ui_keyboard_follow_text(UiKeyboard* kb, const char* text);

#endif /* UI_KEYBOARD_H */
