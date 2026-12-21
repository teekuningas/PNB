#include "ui_keyboard.h"

#include <stdio.h>
#include <string.h>
#include "i18n.h"

enum {
    KEY_ROW_LETTERS = 11, // the first two rows; the third has nine
    KEY_BACKSPACE = 31,
    KEY_SHIFT,
    KEY_SPACE,
    KEY_PERIOD,
    KEY_CANCEL,
    KEY_OK,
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

// The panel sits toward the bottom of the safe area, and shows the text it types on its own top line,
// so it may cover the field it edits. Eleven letters across a narrow phone share the width cleanly
// while keeping every key at least the finger's height.
UiKeyboardLayout ui_keyboard_layout(const UiFrame* ui)
{
    UiKeyboardLayout out = {0};
    const UiRect safe = ui->safe;
    const float control_h = ui_control_height(&ui->metrics);
    const int tight_h = safe.h < 460.0f;
    const float outer_pad = (safe.w < 700.0f || tight_h) ? 4.0f : 16.0f;
    float panel_w = safe.w - 2.0f * outer_pad;
    if (panel_w > 1200.0f) panel_w = 1200.0f;
    const float inner_pad = (panel_w < 700.0f || tight_h) ? 6.0f : 22.0f;
    const float gap = (panel_w < 700.0f) ? 3.0f : (tight_h ? 4.0f : 10.0f);
    const float text_gap = tight_h ? 6.0f : (safe.h < 520.0f ? 8.0f : 16.0f);

    const float text_h =
        (safe.h < 430.0f) ? 48.0f : ((control_h > 64.0f) ? control_h : (safe.h < 520.0f ? 56.0f : 70.0f));
    float key_h = (safe.h < 560.0f) ? control_h : 82.0f;
    if (key_h < control_h) key_h = control_h;

    const float max_panel_h = safe.h - 2.0f * outer_pad;
    const float fixed_h = 2.0f * inner_pad + text_h + text_gap + 3.0f * gap;
    if (fixed_h + 4.0f * key_h > max_panel_h) {
        const float fit_h = (max_panel_h - fixed_h) * 0.25f;
        key_h = (fit_h > control_h) ? fit_h : control_h;
    }
    const float panel_h = fixed_h + 4.0f * key_h;
    const float panel_x = safe.x + 0.5f * (safe.w - panel_w);
    float panel_y = safe.y + safe.h - outer_pad - panel_h;
    if (panel_y < safe.y + outer_pad) panel_y = safe.y + outer_pad;

    out.panel = (UiRect){panel_x, panel_y, panel_w, panel_h};
    const float grid_x = panel_x + inner_pad;
    const float grid_w = panel_w - 2.0f * inner_pad;
    out.text = (UiRect){grid_x, panel_y + inner_pad, grid_w, text_h};
    if (ui->corner.w > 0.0f && out.text.y < ui->corner.y + ui->corner.h && out.text.y + out.text.h > ui->corner.y &&
        out.text.x + out.text.w > ui->corner.x - 8.0f && ui->corner.x - 8.0f > out.text.x + 120.0f) {
        out.text.w = ui->corner.x - 8.0f - out.text.x;
    }

    const float key_w = (grid_w - 10.0f * gap) / (float)KEY_ROW_LETTERS;
    const float step = key_w + gap;
    const float keys_y = out.text.y + out.text.h + text_gap;
    const float row2_y = keys_y + 2.0f * (key_h + gap);
    const float row3_y = keys_y + 3.0f * (key_h + gap);

    for (int k = 0; k < 2 * KEY_ROW_LETTERS; k++) {
        const int row = k / KEY_ROW_LETTERS;
        const int col = k % KEY_ROW_LETTERS;
        out.key[k] = (UiRect){grid_x + (float)col * step, keys_y + (float)row * (key_h + gap), key_w, key_h};
    }
    for (int k = 2 * KEY_ROW_LETTERS; k < KEY_BACKSPACE; k++) {
        out.key[k] = (UiRect){grid_x + (float)(k - 2 * KEY_ROW_LETTERS) * step, row2_y, key_w, key_h};
    }
    out.key[KEY_BACKSPACE] = (UiRect){grid_x + 9.0f * step, row2_y, 2.0f * key_w + gap, key_h};
    out.key[KEY_SHIFT] = (UiRect){grid_x, row3_y, 2.0f * key_w + gap, key_h};
    out.key[KEY_SPACE] = (UiRect){grid_x + 2.0f * step, row3_y, 4.0f * key_w + 3.0f * gap, key_h};
    out.key[KEY_PERIOD] = (UiRect){grid_x + 6.0f * step, row3_y, key_w, key_h};
    out.key[KEY_CANCEL] = (UiRect){grid_x + 7.0f * step, row3_y, 2.0f * key_w + gap, key_h};
    out.key[KEY_OK] = (UiRect){grid_x + 9.0f * step, row3_y, 2.0f * key_w + gap, key_h};
    return out;
}

const char* ui_keyboard_key_label(const UiKeyboard* kb, int key, Language lang)
{
    if (key >= 0 && key < KEY_BACKSPACE) {
        return (kb != NULL && kb->shift) ? UPPER[key] : LOWER[key];
    }
    switch (key) {
    case KEY_BACKSPACE:
        return i18n_get(lang, STR_KEYBOARD_ERASE);
    case KEY_SHIFT:
        return "Aa";
    case KEY_SPACE:
        return i18n_get(lang, STR_KEYBOARD_SPACE);
    case KEY_PERIOD:
        return ".";
    case KEY_CANCEL:
        return i18n_get(lang, STR_KEYBOARD_CANCEL);
    case KEY_OK:
        return i18n_get(lang, STR_KEYBOARD_DONE);
    default:
        return "";
    }
}

int ui_keyboard_key_is_ok(int key)
{
    return key == KEY_OK;
}

void ui_keyboard_focus_items(const UiFrame* ui, UiFocusItem items[UI_KEYBOARD_KEY_COUNT])
{
    const UiKeyboardLayout layout = ui_keyboard_layout(ui);
    for (int k = 0; k < UI_KEYBOARD_KEY_COUNT; k++) {
        items[k] = (UiFocusItem){layout.key[k], 1};
    }
}

void ui_keyboard_follow_text(UiKeyboard* kb, const char* text)
{
    if (kb == NULL) return;
    const size_t len = (text != NULL) ? strlen(text) : 0u;
    kb->shift = (len == 0u || text[len - 1u] == ' ' || text[len - 1u] == '-') ? 1 : 0;
}

void ui_keyboard_reset(UiKeyboard* kb, const char* text)
{
    if (kb == NULL) return;
    kb->focus = KEY_OK; // an unchanged name is one press away
    ui_keyboard_follow_text(kb, text);
}

void ui_keyboard_press(UiKeyboard* kb, int key, RawInputState* out)
{
    if (kb == NULL || out == NULL) return;
    raw_input_clear(out);
    if (key >= 0 && key < KEY_BACKSPACE) {
        snprintf(out->text_utf8, sizeof(out->text_utf8), "%s", kb->shift ? UPPER[key] : LOWER[key]);
        kb->shift = 0;
    } else if (key == KEY_SPACE || key == KEY_PERIOD) {
        raw_input_push_codepoint(out, key == KEY_SPACE ? ' ' : '.');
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
