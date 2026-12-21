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

// The screen's focus table: the three tabs, then every keyboard binding row (KeyBindSlot order, Pause
// last), then Reset. Binding rows and Reset belong to the Keyboard tab and are disabled on the others.
enum {
    CONTROLS_FOCUS_TABS = 0, // the tab strip: one control, whose choice is the tab shown
    CONTROLS_FOCUS_SLOT,
    CONTROLS_FOCUS_RESET = CONTROLS_FOCUS_SLOT + KEY_BIND_SLOT_COUNT,
    CONTROLS_FOCUS_COUNT,
};

#define CONTROLS_ROLE_ROWS 5

static UiTabStripSpec controls_tab_spec(void)
{
    return (UiTabStripSpec){
        .bounds = {420.0f, 36.0f, 1080.0f, 62.0f},
        .count = CONTROLS_TAB_COUNT,
        .gap = 12.0f,
    };
}

static UiRect controls_kb_card_rect(int pad)
{
    return (pad == 0) ? (UiRect){96.0f, 126.0f, 840.0f, 650.0f} : (UiRect){984.0f, 126.0f, 840.0f, 650.0f};
}

static UiRect controls_bottom_card_rect(void)
{
    return (UiRect){96.0f, 800.0f, 1728.0f, 150.0f};
}

static UiRect controls_row_rect(KeyBindSlot slot)
{
    if (slot == KEY_BIND_PAUSE) {
        UiRect bottom = controls_bottom_card_rect();
        return (UiRect){bottom.x + 24.0f, bottom.y + 42.0f, 560.0f, 66.0f};
    }
    int pad = (slot >= KEY_BIND_P2_UP) ? 1 : 0;
    int row = (int)slot - pad * 8;
    UiRect card = controls_kb_card_rect(pad);
    return (UiRect){card.x + 24.0f, card.y + 84.0f + (float)row * 68.0f, card.w - 48.0f, 60.0f};
}

static UiRect controls_reset_rect(void)
{
    UiRect bottom = controls_bottom_card_rect();
    return (UiRect){bottom.x + bottom.w - 352.0f, bottom.y + 42.0f, 328.0f, 66.0f};
}

// The Gamepad and Touch tabs: one card, the five roles on the left and notes on the right.
static UiRect controls_device_card_rect(void)
{
    return (UiRect){96.0f, 126.0f, 1728.0f, 650.0f};
}

static UiRect controls_role_row_rect(int index)
{
    UiRect card = controls_device_card_rect();
    return (UiRect){card.x + 32.0f, card.y + 96.0f + (float)index * 84.0f, 900.0f, 68.0f};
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

static void persist_active_bindings(ControlsMenuState* state, const KeyBindings* bindings)
{
    char dir[PATH_MAX], path[PATH_MAX], staged[PATH_MAX];
    state->saved_flash = 90;
    state->write_status = WRITE_FAILED;
    if (platform_get_device_dir(dir, sizeof(dir)) || platform_ensure_dir(dir) ||
        platform_get_controls_path(path, sizeof(path)) || platform_get_staging_path(staged, sizeof(staged), path)) {
        return;
    }
    if (key_config_save_file(staged, bindings) != 0) {
        remove(staged);
        return;
    }
    state->write_status = platform_commit_file(path, staged);
}

static void controls_focus_items(const ControlsMenuState* state, UiFocusItem items[CONTROLS_FOCUS_COUNT])
{
    const UiTabStripSpec tabs = controls_tab_spec();
    const int keyboard = (state->tab == CONTROLS_TAB_KEYBOARD);
    items[CONTROLS_FOCUS_TABS] = (UiFocusItem){tabs.bounds, 1};
    for (int s = 0; s < KEY_BIND_SLOT_COUNT; s++) {
        items[CONTROLS_FOCUS_SLOT + s] = (UiFocusItem){controls_row_rect((KeyBindSlot)s), keyboard};
    }
    items[CONTROLS_FOCUS_RESET] = (UiFocusItem){controls_reset_rect(), keyboard};
}

static void select_tab(ControlsMenuState* state, ControlsTab tab)
{
    state->tab = tab;
}

// One control acted on — by a click, or by Action 1 on the focused control.
static void controls_activate(ControlsMenuState* state, KeyBindings* bindings, int id)
{
    if (id >= CONTROLS_FOCUS_SLOT && id < CONTROLS_FOCUS_SLOT + KEY_BIND_SLOT_COUNT) {
        state->rebinding_slot = id - CONTROLS_FOCUS_SLOT;
    } else if (id == CONTROLS_FOCUS_RESET && bindings) {
        key_config_set_defaults(bindings);
        persist_active_bindings(state, bindings);
    }
}

void init_controls_menu(ControlsMenuState* state)
{
    if (!state) return;
    state->tab = CONTROLS_TAB_KEYBOARD;
    state->focus = CONTROLS_FOCUS_SLOT + KEY_BIND_P1_UP;
    state->rebinding_slot = -1;
    state->write_status = WRITE_COMPLETE;
    state->saved_flash = 0;
}

int controls_menu_is_capturing(const ControlsMenuState* state)
{
    return (state != NULL && state->rebinding_slot >= 0) ? 1 : 0;
}

ScreenResult update_controls_menu(
    ControlsMenuState* state, KeyBindings* bindings, const KeyStates* keyStates, const PointerState* pointer,
    const RawInputState* raw
)
{
    if (!state || !keyStates) return SCREEN_BACK;
    if (state->write_status == WRITE_PENDING) {
        char path[PATH_MAX];
        state->write_status =
            platform_get_controls_path(path, sizeof(path)) ? WRITE_FAILED : platform_file_status(path);
    } else if (state->saved_flash > 0) {
        state->saved_flash--;
    }
    if (state->focus < 0 || state->focus >= CONTROLS_FOCUS_COUNT) state->focus = CONTROLS_FOCUS_TABS;

    const UiNav nav = ui_nav_from_any(keyStates);

    // Listening mode: the very next physical key becomes the binding. Escape, a click, or a pad's Action 2
    // cancels — a gamepad that opened the row must always be able to close it again.
    if (state->rebinding_slot >= 0) {
        if ((pointer && pointer->active && pointer->released) || nav.back) {
            state->rebinding_slot = -1;
            return SCREEN_STAY;
        }
        if (raw && raw->pressed_key != PHYS_KEY_NONE) {
            if (raw->pressed_key == PHYS_KEY_ESCAPE && state->rebinding_slot != KEY_BIND_PAUSE) {
                state->rebinding_slot = -1;
                return SCREEN_STAY;
            }
            if (bindings) {
                key_config_rebind_slot(bindings, (KeyBindSlot)state->rebinding_slot, raw->pressed_key);
                persist_active_bindings(state, bindings);
            }
            state->rebinding_slot = -1;
        }
        return SCREEN_STAY;
    }

    if (nav.back) return SCREEN_BACK;

    // A click on a tab is the strip's own: it shows that tab.
    const UiTabStripSpec tabs = controls_tab_spec();
    const int clicked_tab = ui_tab_strip_update(&tabs, pointer);
    if (clicked_tab >= 0) {
        select_tab(state, (ControlsTab)clicked_tab);
        state->focus = CONTROLS_FOCUS_TABS;
        return SCREEN_STAY;
    }

    UiFocusItem items[CONTROLS_FOCUS_COUNT];
    controls_focus_items(state, items);
    const int chosen = ui_focus_chosen(items, CONTROLS_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) {
        controls_activate(state, bindings, chosen);
        return SCREEN_STAY;
    }

    int tab = (int)state->tab;
    const UiDir dir = ui_nav_dir(&nav);
    if (nav.prev_tab || nav.next_tab) {
        // The tab keys turn the tab from anywhere; the rows of the tab left behind go with it.
        ui_tabs_step(&tab, CONTROLS_TAB_COUNT, nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        select_tab(state, (ControlsTab)tab);
        state->focus = CONTROLS_FOCUS_TABS;
    } else if (state->focus == CONTROLS_FOCUS_TABS && ui_tabs_step(&tab, CONTROLS_TAB_COUNT, dir)) {
        select_tab(state, (ControlsTab)tab);
    } else {
        state->focus = ui_focus_neighbor(items, CONTROLS_FOCUS_COUNT, state->focus, dir);
    }
    return SCREEN_STAY;
}

// A label on the left of a row and a value pill on its right — the shape every tab's rows share.
static void draw_labelled_pill_row(
    UiRect row, const char* label, const char* value, float pill_w, int focused, int listening,
    const PointerState* pointer
)
{
    UiButtonResult st = ui_button_interact(row, pointer, 1);
    int light = ui_draw_row_bg(row, focused, listening, st.hovered, st.pressed, 0);
    float tr = light ? 0.95f : 0.08f;
    float tg = light ? 0.99f : 0.12f;
    float tb = light ? 0.86f : 0.05f;

    unsigned int alen = (unsigned int)strlen(label);
    float afit = font_atlas_fit_size(get_font_atlas(), label, alen, row.w - pill_w - 48.0f, 28.0f, 18.0f);
    print_text_2d_rgba(
        label, alen, row.x + 18.0f, row.y + (row.h - afit) * 0.5f, ui_text_unchecked(afit), tr, tg, tb, 1.0f
    );

    UiRect pill = {row.x + row.w - pill_w - 12.0f, row.y + 8.0f, pill_w, row.h - 16.0f};
    if (listening) {
        render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, 0.12f, 0.24f, 0.09f, 0.95f);
        ui_draw_border_2d(pill, 2.5f, 0.96f, 0.96f, 0.72f, 1.0f);
    } else {
        render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, 0.95f, 0.98f, 0.87f, 0.95f);
        ui_draw_border_2d(pill, 2.0f, 0.08f, 0.12f, 0.05f, 0.65f);
    }

    unsigned int klen = (unsigned int)strlen(value);
    float kfit = font_atlas_fit_size(get_font_atlas(), value, klen, pill.w - 20.0f, 26.0f, 16.0f);
    float kw = get_text_width_2d(value, klen, ui_text_unchecked(kfit));
    float kr = listening ? 0.96f : 0.06f;
    float kg = listening ? 0.98f : 0.10f;
    float kb = listening ? 0.86f : 0.04f;
    print_text_2d_rgba(
        value, klen, pill.x + (pill.w - kw) * 0.5f, pill.y + (pill.h - kfit) * 0.5f, ui_text_unchecked(kfit), kr, kg,
        kb, 1.0f
    );
}

static void draw_binding_row(
    KeyBindSlot slot, const KeyBindings* bindings, Language lang, int focused, int listening,
    const PointerState* pointer
)
{
    const char* key_text = listening ? i18n_get(lang, STR_CONTROLS_PRESS_KEY)
                                     : key_config_key_label(key_config_get_slot(bindings, slot), lang);
    draw_labelled_pill_row(
        controls_row_rect(slot), i18n_get(lang, slot_label_id(slot)), key_text, 232.0f, focused, listening, pointer
    );
}

static void draw_keyboard_tab(
    const ControlsMenuState* state, const KeyBindings* bindings, Language lang, const PointerState* pointer
)
{
    const StringId kb_titles[2] = {STR_CONTROLS_KB1, STR_CONTROLS_KB2};

    for (int pad = 0; pad < 2; pad++) {
        UiRect card = controls_kb_card_rect(pad);
        ui_draw_panel(card);
        draw_text_2d(
            i18n_get(lang, kb_titles[pad]), card.x + 28.0f, card.y + 18.0f, ui_text_unchecked(40.0f), TEXT_ALIGN_LEFT
        );
        render_draw_rect_2d(card.x + 24.0f, card.y + 70.0f, card.w - 48.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

        for (int r = 0; r < 8; r++) {
            KeyBindSlot slot = (KeyBindSlot)(pad * 8 + r);
            draw_binding_row(
                slot, bindings, lang, state->focus == CONTROLS_FOCUS_SLOT + (int)slot,
                state->rebinding_slot == (int)slot, pointer
            );
        }
    }

    UiRect bottom = controls_bottom_card_rect();
    ui_draw_panel(bottom);
    draw_binding_row(
        KEY_BIND_PAUSE, bindings, lang, state->focus == CONTROLS_FOCUS_SLOT + KEY_BIND_PAUSE,
        state->rebinding_slot == KEY_BIND_PAUSE, pointer
    );

    const UiRect reset = controls_reset_rect();
    const char* hint = (state->rebinding_slot >= 0) ? i18n_get(lang, STR_CONTROLS_LISTEN_HINT)
                                                    : i18n_get(lang, STR_CONTROLS_REBIND_HINT);
    const float hint_x = bottom.x + 24.0f + 560.0f + 40.0f;
    const float hint_w = reset.x - 40.0f - hint_x;
    if (state->saved_flash > 0 && state->rebinding_slot < 0) {
        StringId message = state->write_status == WRITE_PENDING  ? STR_SAVING
                           : state->write_status == WRITE_FAILED ? STR_SAVE_FAILED
                                                                 : STR_CONTROLS_SAVED;
        draw_text_2d_fit(
            i18n_get(lang, message), hint_x, reset.y + 18.0f, hint_w, ui_text_unchecked(28.0f), TEXT_ALIGN_LEFT
        );
    } else {
        draw_text_2d_fit(hint, hint_x, reset.y + 18.0f, hint_w, ui_text_unchecked(28.0f), TEXT_ALIGN_LEFT);
    }
    ui_draw_button(
        reset, i18n_get(lang, STR_CONTROLS_RESET), ui_text_unchecked(28.0f), UI_BTN_SUBTLE,
        state->focus == CONTROLS_FOCUS_RESET, 1, pointer
    );
}

// The five roles every controller shares, each with how this device plays it.
static void draw_role_rows(const StringId values[CONTROLS_ROLE_ROWS], Language lang)
{
    const StringId roles[CONTROLS_ROLE_ROWS] = {
        STR_CONTROLS_ROLE_DIRECTIONS, STR_CONTROLS_ROW_ACTION, STR_CONTROLS_ROW_SECOND,
        STR_CONTROLS_ROLE_STRAFE,     STR_CONTROLS_ROW_PAUSE,
    };
    for (int i = 0; i < CONTROLS_ROLE_ROWS; i++) {
        draw_labelled_pill_row(
            controls_role_row_rect(i), i18n_get(lang, roles[i]), i18n_get(lang, values[i]), 520.0f, 0, 0, NULL
        );
    }
}

static void draw_gamepad_tab(const InputRouter* router, Language lang)
{
    const UiRect card = controls_device_card_rect();
    ui_draw_panel(card);
    draw_text_2d(
        i18n_get(lang, STR_CONTROLS_TAB_GAMEPAD), card.x + 32.0f, card.y + 24.0f, ui_text_unchecked(40.0f),
        TEXT_ALIGN_LEFT
    );

    const StringId values[CONTROLS_ROLE_ROWS] = {
        STR_CONTROLS_GP_DIRECTIONS, STR_CONTROLS_GP_ACTION, STR_CONTROLS_GP_SECOND,
        STR_CONTROLS_GP_STRAFE,     STR_CONTROLS_GP_PAUSE,
    };
    draw_role_rows(values, lang);
    const UiRect last = controls_role_row_rect(CONTROLS_ROLE_ROWS - 1);
    draw_text_2d_fit(
        i18n_get(lang, STR_CONTROLS_GP_LAYOUT_NOTE), last.x + 8.0f, last.y + last.h + 28.0f, last.w,
        ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT
    );
    draw_text_2d_fit(
        i18n_get(lang, STR_CONTROLS_MENU_NOTE), last.x + 8.0f, last.y + last.h + 72.0f, last.w,
        ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT
    );

    // Live list of the gamepad slots, so a player sees their controller was recognised.
    const float list_x = card.x + 1000.0f;
    const float list_w = card.w - 1000.0f - 32.0f;
    render_draw_rect_2d(card.x + 968.0f, card.y + 96.0f, 2.0f, 420.0f, 0.08f, 0.12f, 0.05f, 0.20f);
    draw_text_2d_fit(
        i18n_get(lang, STR_CONTROLS_GP_CONNECTED), list_x, card.y + 104.0f, list_w, ui_text_unchecked(30.0f),
        TEXT_ALIGN_LEFT
    );
    for (int slot = 0; slot < 4; slot++) {
        const InputSource src = (InputSource)(INPUT_SRC_GAMEPAD_0 + slot);
        const int present = (router != NULL && router->present[src]) ? 1 : 0;
        char name[48];
        input_source_format_label(src, NULL, lang, name, sizeof(name));
        UiRect row = {list_x, card.y + 160.0f + (float)slot * 84.0f, list_w, 68.0f};
        draw_labelled_pill_row(
            row, name, i18n_get(lang, present ? STR_CONTROLS_GP_SLOT_ON : STR_CONTROLS_GP_SLOT_OFF), 260.0f, present, 0,
            NULL
        );
    }
}

static void draw_touch_tab(Language lang)
{
    const UiRect card = controls_device_card_rect();
    ui_draw_panel(card);
    draw_text_2d(
        i18n_get(lang, STR_CONTROLS_TAB_TOUCH), card.x + 32.0f, card.y + 24.0f, ui_text_unchecked(40.0f),
        TEXT_ALIGN_LEFT
    );

    const StringId values[CONTROLS_ROLE_ROWS] = {
        STR_CONTROLS_TOUCH_DIRECTIONS, STR_CONTROLS_TOUCH_ACTION, STR_CONTROLS_TOUCH_SECOND,
        STR_CONTROLS_TOUCH_STRAFE,     STR_CONTROLS_TOUCH_PAUSE,
    };
    draw_role_rows(values, lang);

    const float note_x = card.x + 1000.0f;
    render_draw_rect_2d(card.x + 968.0f, card.y + 96.0f, 2.0f, 420.0f, 0.08f, 0.12f, 0.05f, 0.20f);
    draw_text_block_2d(
        i18n_get(lang, STR_CONTROLS_TOUCH_NOTE), note_x, card.y + 104.0f, card.w - 1000.0f - 40.0f,
        ui_text_unchecked(28.0f), 44.0f
    );
}

void draw_controls_menu(
    const ControlsMenuState* state, const InputRouter* router, const KeyBindings* bindings, const PointerState* pointer,
    const ScreenGeometry* screen, Language lang, ResourceManager* rm
)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const char* tab_labels[CONTROLS_TAB_COUNT] = {
        i18n_get(lang, STR_CONTROLS_TAB_KEYBOARD),
        i18n_get(lang, STR_CONTROLS_TAB_GAMEPAD),
        i18n_get(lang, STR_CONTROLS_TAB_TOUCH),
    };
    const UiTabStripSpec tabs = controls_tab_spec();
    ui_draw_tab_strip(
        &tabs, tab_labels, (int)state->tab, ui_text_unchecked(30.0f), state->focus == CONTROLS_FOCUS_TABS, pointer
    );

    switch (state->tab) {
    case CONTROLS_TAB_GAMEPAD:
        draw_gamepad_tab(router, lang);
        break;
    case CONTROLS_TAB_TOUCH:
        draw_touch_tab(lang);
        break;
    case CONTROLS_TAB_KEYBOARD:
    default:
        draw_keyboard_tab(state, bindings, lang, pointer);
        break;
    }
}
