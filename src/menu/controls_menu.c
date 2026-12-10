#include "controls_menu.h"

#include <stdio.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "i18n.h"
#include "key_config.h"
#include "menu_helpers.h"
#include "platform.h"
#include "ui_draw.h"
#include "ui_layout.h"

enum {
    CONTROLS_FOCUS_RESET = KEY_BIND_SLOT_COUNT,
    CONTROLS_FOCUS_COUNT = KEY_BIND_SLOT_COUNT + 1,
};

static UiRect controls_reset_rect(void)
{
    return (UiRect){1496.0f, 36.0f, 328.0f, 62.0f};
}

static UiRect controls_kb_card_rect(int pad)
{
    return (pad == 0) ? (UiRect){96.0f, 134.0f, 840.0f, 650.0f} : (UiRect){984.0f, 134.0f, 840.0f, 650.0f};
}

static UiRect controls_row_rect(KeyBindSlot slot)
{
    if (slot == KEY_BIND_PAUSE) {
        return (UiRect){120.0f, 856.0f, 520.0f, 66.0f};
    }
    int pad = (slot >= KEY_BIND_P2_UP) ? 1 : 0;
    int row = (int)slot - pad * 8;
    UiRect card = controls_kb_card_rect(pad);
    return (UiRect){card.x + 24.0f, card.y + 84.0f + (float)row * 68.0f, card.w - 48.0f, 60.0f};
}

static UiRect controls_bottom_card_rect(void)
{
    return (UiRect){96.0f, 808.0f, 1728.0f, 166.0f};
}

static StringId slot_label_id(KeyBindSlot slot)
{
    if (slot == KEY_BIND_PAUSE) return STR_CONTROLS_ROW_PAUSE;
    int row = ((int)slot) % 8;
    switch (row) {
    case 0:
        return STR_CONTROLS_ROW_UP;
    case 1:
        return STR_CONTROLS_ROW_DOWN;
    case 2:
        return STR_CONTROLS_ROW_LEFT;
    case 3:
        return STR_CONTROLS_ROW_RIGHT;
    case 4:
        return STR_CONTROLS_ROW_ACTION;
    case 5:
        return STR_CONTROLS_ROW_SECOND;
    case 6:
        return STR_CONTROLS_ROW_STRAFE_L;
    default:
        return STR_CONTROLS_ROW_STRAFE_R;
    }
}

static void persist_active_bindings(void)
{
    char path[PATH_MAX];
    if (platform_ensure_save_dir() == 0 && platform_get_controls_path(path, sizeof(path)) == 0) {
        if (key_config_save_file(path, key_config_get_active()) == 0) {
            platform_sync_saves();
        }
    }
}

void init_controls_menu(ControlsMenuState* state)
{
    if (!state) return;
    state->focus_slot = 0;
    state->rebinding_slot = -1;
    state->saved_flash = 0;
}

int controls_menu_is_capturing(const ControlsMenuState* state)
{
    return (state != NULL && state->rebinding_slot >= 0) ? 1 : 0;
}

MenuStage update_controls_menu(
    ControlsMenuState* state, const KeyStates* keyStates, const PointerState* pointer, const RawInputState* raw
)
{
    if (!state || !keyStates) return MENU_STAGE_FRONT;
    if (state->saved_flash > 0) state->saved_flash--;

    // Listening mode: capture the very next physical key press, ignoring normal menu navigation.
    if (state->rebinding_slot >= 0) {
        if (pointer && pointer->active && pointer->released) {
            state->rebinding_slot = -1;
            return MENU_STAGE_CONTROLS;
        }
        if (raw && raw->pressed_key != PHYS_KEY_NONE) {
            if (raw->pressed_key == PHYS_KEY_ESCAPE && state->rebinding_slot != KEY_BIND_PAUSE) {
                state->rebinding_slot = -1;
                return MENU_STAGE_CONTROLS;
            }
            KeyBindings updated = *key_config_get_active();
            key_config_rebind_slot(&updated, (KeyBindSlot)state->rebinding_slot, raw->pressed_key);
            key_config_set_active(&updated);
            persist_active_bindings();
            state->rebinding_slot = -1;
            state->saved_flash = 90;
        }
        return MENU_STAGE_CONTROLS;
    }

    if (pointer && pointer->active) {
        if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            return MENU_STAGE_FRONT;
        }
        UiButtonResult reset_res = ui_button_interact(controls_reset_rect(), pointer, 1);
        if (reset_res.hovered && pointer->moved) {
            state->focus_slot = CONTROLS_FOCUS_RESET;
        }
        if (reset_res.clicked) {
            KeyBindings defaults;
            key_config_set_defaults(&defaults);
            key_config_set_active(&defaults);
            persist_active_bindings();
            state->saved_flash = 90;
            return MENU_STAGE_CONTROLS;
        }
        for (int s = 0; s < KEY_BIND_SLOT_COUNT; s++) {
            UiButtonResult r = ui_button_interact(controls_row_rect((KeyBindSlot)s), pointer, 1);
            if (r.hovered && pointer->moved) {
                state->focus_slot = s;
            }
            if (r.clicked) {
                state->focus_slot = s;
                state->rebinding_slot = s;
                return MENU_STAGE_CONTROLS;
            }
        }
    }

    if (keyStates->released[0][KEY_1]) {
        return MENU_STAGE_FRONT;
    }

    if (keyStates->released[0][KEY_2]) {
        if (state->focus_slot == CONTROLS_FOCUS_RESET) {
            KeyBindings defaults;
            key_config_set_defaults(&defaults);
            key_config_set_active(&defaults);
            persist_active_bindings();
            state->saved_flash = 90;
        } else if (state->focus_slot >= 0 && state->focus_slot < KEY_BIND_SLOT_COUNT) {
            state->rebinding_slot = state->focus_slot;
        }
        return MENU_STAGE_CONTROLS;
    }

    if (keyStates->released[0][KEY_DOWN]) {
        if (state->focus_slot < 7) {
            state->focus_slot++;
        } else if (state->focus_slot == 7) {
            state->focus_slot = KEY_BIND_PAUSE;
        } else if (state->focus_slot >= 8 && state->focus_slot < 15) {
            state->focus_slot++;
        } else if (state->focus_slot == 15) {
            state->focus_slot = CONTROLS_FOCUS_RESET;
        } else if (state->focus_slot == KEY_BIND_PAUSE) {
            state->focus_slot = 0;
        } else {
            state->focus_slot = 8;
        }
    } else if (keyStates->released[0][KEY_UP]) {
        if (state->focus_slot > 0 && state->focus_slot <= 7) {
            state->focus_slot--;
        } else if (state->focus_slot == 0) {
            state->focus_slot = KEY_BIND_PAUSE;
        } else if (state->focus_slot > 8 && state->focus_slot <= 15) {
            state->focus_slot--;
        } else if (state->focus_slot == 8) {
            state->focus_slot = CONTROLS_FOCUS_RESET;
        } else if (state->focus_slot == KEY_BIND_PAUSE) {
            state->focus_slot = 7;
        } else {
            state->focus_slot = 15;
        }
    } else if (keyStates->released[0][KEY_LEFT] || keyStates->released[0][KEY_RIGHT]) {
        if (state->focus_slot < 8) {
            state->focus_slot += 8;
        } else if (state->focus_slot < 16) {
            state->focus_slot -= 8;
        } else if (state->focus_slot == KEY_BIND_PAUSE) {
            state->focus_slot = CONTROLS_FOCUS_RESET;
        } else {
            state->focus_slot = KEY_BIND_PAUSE;
        }
    }

    return MENU_STAGE_CONTROLS;
}

static void draw_binding_row(
    KeyBindSlot slot, const KeyBindings* bindings, Language lang, int focused, int listening,
    const PointerState* pointer
)
{
    UiRect row = controls_row_rect(slot);
    UiButtonResult st = ui_button_interact(row, pointer, 1);
    int light = ui_draw_row_bg(row, focused, listening, st.hovered, st.pressed, 0);
    float tr = light ? 0.95f : 0.08f;
    float tg = light ? 0.99f : 0.12f;
    float tb = light ? 0.86f : 0.05f;

    const char* action_name = i18n_get(slot_label_id(slot));
    unsigned int alen = (unsigned int)strlen(action_name);
    float afit = font_atlas_fit_size(get_font_atlas(), action_name, alen, row.w - 280.0f, 28.0f, 18.0f);
    print_text_2d_rgba(action_name, alen, row.x + 18.0f, row.y + (row.h - afit) * 0.5f, afit, tr, tg, tb, 1.0f);

    UiRect pill = {row.x + row.w - 244.0f, row.y + 8.0f, 232.0f, row.h - 16.0f};
    if (listening) {
        render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, 0.12f, 0.24f, 0.09f, 0.95f);
        ui_draw_border_2d(pill, 2.5f, 0.96f, 0.96f, 0.72f, 1.0f);
    } else {
        render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, 0.95f, 0.98f, 0.87f, 0.95f);
        ui_draw_border_2d(pill, 2.0f, 0.08f, 0.12f, 0.05f, 0.65f);
    }

    const char* key_text =
        listening ? i18n_get(STR_CONTROLS_PRESS_KEY) : key_config_key_label(key_config_get_slot(bindings, slot), lang);
    unsigned int klen = (unsigned int)strlen(key_text);
    float kfit = font_atlas_fit_size(get_font_atlas(), key_text, klen, pill.w - 20.0f, 26.0f, 16.0f);
    float kw = get_text_width_2d(key_text, klen, kfit);
    float kr = listening ? 0.96f : 0.06f;
    float kg = listening ? 0.98f : 0.10f;
    float kb = listening ? 0.86f : 0.04f;
    print_text_2d_rgba(
        key_text, klen, pill.x + (pill.w - kw) * 0.5f, pill.y + (pill.h - kfit) * 0.5f, kfit, kr, kg, kb, 1.0f
    );
}

void draw_controls_menu(
    const ControlsMenuState* state, const PointerState* pointer, const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    ui_draw_back_button(pointer);
    draw_text_2d(i18n_get(STR_CONTROLS_TITLE), VIRTUAL_WIDTH * 0.5f, 38.0f, 64.0f, TEXT_ALIGN_CENTER);

    ui_draw_button(
        controls_reset_rect(), i18n_get(STR_CONTROLS_RESET), 28.0f, UI_BTN_SUBTLE,
        state->focus_slot == CONTROLS_FOCUS_RESET, 1, pointer
    );

    if (state->saved_flash > 0) {
        const char* saved = i18n_get(STR_CONTROLS_SAVED);
        draw_text_2d(
            saved, 1472.0f - get_text_width_2d(saved, (unsigned int)strlen(saved), 24.0f), 54.0f, 24.0f, TEXT_ALIGN_LEFT
        );
    }

    const KeyBindings* bindings = key_config_get_active();
    const Language lang = i18n_get_language();
    const StringId kb_titles[2] = {STR_CONTROLS_KB1, STR_CONTROLS_KB2};
    const TeamControlMode kb_ids[2] = {CONTROL_PLAYER_1, CONTROL_PLAYER_2};

    for (int pad = 0; pad < 2; pad++) {
        UiRect card = controls_kb_card_rect(pad);
        ui_draw_panel(card);
        ui_draw_player_badge((UiRect){card.x + 24.0f, card.y + 20.0f, 54.0f, 38.0f}, kb_ids[pad], 24.0f);
        draw_text_2d(i18n_get(kb_titles[pad]), card.x + 92.0f, card.y + 18.0f, 40.0f, TEXT_ALIGN_LEFT);
        render_draw_rect_2d(card.x + 24.0f, card.y + 70.0f, card.w - 48.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

        for (int r = 0; r < 8; r++) {
            KeyBindSlot slot = (KeyBindSlot)(pad * 8 + r);
            draw_binding_row(
                slot, bindings, lang, state->focus_slot == (int)slot, state->rebinding_slot == (int)slot, pointer
            );
        }
    }

    UiRect bottom = controls_bottom_card_rect();
    ui_draw_panel(bottom);
    draw_binding_row(
        KEY_BIND_PAUSE, bindings, lang, state->focus_slot == KEY_BIND_PAUSE, state->rebinding_slot == KEY_BIND_PAUSE,
        pointer
    );

    // Subtle vertical divider between Pause binding and Gamepad/Touch reference.
    render_draw_rect_2d(672.0f, bottom.y + 24.0f, 2.0f, bottom.h - 48.0f, 0.08f, 0.12f, 0.05f, 0.22f);

    const float ref_x = 706.0f;
    const float ref_w = 1094.0f;
    draw_text_2d_fit(i18n_get(STR_CONTROLS_GAMEPAD_REF), ref_x, bottom.y + 42.0f, ref_w, 25.0f, TEXT_ALIGN_LEFT);
    draw_text_2d_fit(i18n_get(STR_CONTROLS_TOUCH_REF), ref_x, bottom.y + 94.0f, ref_w, 25.0f, TEXT_ALIGN_LEFT);
}
