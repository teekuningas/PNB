#ifndef UI_KEYBOARD_H
#define UI_KEYBOARD_H

// The on-screen keyboard uses the same focus table as other menu controls. A key press
// comes out as the RawInputState a physical keyboard would have sent, so a name field has one editing path
// whichever device types into it. Pure and GL-free; ui_draw draws it.

#include <stddef.h>
#include "i18n.h"
#include "raw_input.h"
#include "ui_layout.h"

// Finnish letters, name punctuation and editing keys.
#define UI_KEYBOARD_KEY_COUNT 37

typedef struct {
    int focus; // the key the arrows rest on
    int shift; // the next letter is a capital
} UiKeyboard;

typedef struct {
    UiRect panel;
    UiRect text;
    UiRect key[UI_KEYBOARD_KEY_COUNT];
} UiKeyboardLayout;

// Focus Done on opening the dialog or typing directly.
void ui_keyboard_reset(UiKeyboard* kb, const char* text);

// The panel, the line that shows the text being typed, and every key's rect sized to `ui->safe`.
UiKeyboardLayout ui_keyboard_layout(const UiFrame* ui);

// What a key shows: its letter in the case it would type now, or a special key's mark.
const char* ui_keyboard_key_label(const UiKeyboard* kb, int key, Language lang);
int ui_keyboard_key_is_ok(int key);

void ui_keyboard_focus_items(const UiFrame* ui, UiFocusItem items[UI_KEYBOARD_KEY_COUNT]);

// One key pressed: writes into `out` what a physical keyboard would have sent (a character, Backspace, or
// Enter for OK). Shift is a one-shot capital; ui_keyboard_follow_text sets it again where a word starts, so
// names come out capitalised without asking.
void ui_keyboard_press(UiKeyboard* kb, int key, RawInputState* out);

// After the text changed: the next letter starts a word when the text is empty or ends in a space or hyphen.
void ui_keyboard_follow_text(UiKeyboard* kb, const char* text);

#endif /* UI_KEYBOARD_H */
