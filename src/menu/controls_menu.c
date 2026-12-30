#include "controls_menu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "i18n.h"
#include "key_config.h"
#include "log.h"
#include "menu_helpers.h"
#include "platform.h"
#include "ui_draw.h"
#include "ui_layout.h"
#include "version.h"

// The screen's focus table: the four tabs, then every keyboard binding row (KeyBindSlot order, Pause
// last), Reset (Keyboard tab), and Export diagnostics (Diagnostics tab).
enum {
    CONTROLS_FOCUS_TABS = 0, // the tab strip: one control, whose choice is the tab shown
    CONTROLS_FOCUS_SLOT,
    CONTROLS_FOCUS_RESET = CONTROLS_FOCUS_SLOT + KEY_BIND_SLOT_COUNT,
    CONTROLS_FOCUS_DIAG_EXPORT,
    CONTROLS_FOCUS_COUNT,
};

#define CONTROLS_ROLE_ROWS 5
#define CONTROLS_PANEL_PAD 16.0f
#define CONTROLS_WIDE_LEAST 960.0f
#define CONTROLS_ROW_GAP 6.0f
#define CONTROLS_HEAD_H 38.0f
#define CONTROLS_COL_GAP 24.0f
#define CONTROLS_SCROLL_STEP 120.0f

static void controls_tab_labels(Language lang, const char* labels[CONTROLS_TAB_COUNT])
{
    labels[CONTROLS_TAB_KEYBOARD] = i18n_get(lang, STR_CONTROLS_TAB_KEYBOARD);
    labels[CONTROLS_TAB_GAMEPAD] = i18n_get(lang, STR_CONTROLS_TAB_GAMEPAD);
    labels[CONTROLS_TAB_TOUCH] = i18n_get(lang, STR_CONTROLS_TAB_TOUCH);
    labels[CONTROLS_TAB_DIAGNOSTICS] = i18n_get(lang, STR_CONTROLS_TAB_DIAGNOSTICS);
}

static float role_row_height(float width, const UiMetrics* m)
{
    const float control_h = ui_control_height(m);
    const float label_h = ui_text(m, UI_TEXT_LABEL).units;
    if (width >= 560.0f) return control_h > 58.0f ? control_h : 58.0f;
    return label_h + control_h + 18.0f;
}

static float measure_wrapped_height(const char* text, float max_w, UiTextSize size, float line_h)
{
    if (!text || text[0] == '\0' || max_w <= 20.0f) return 0.0f;
    TextLine lines[24];
    const int n = text_layout_wrap(get_font_atlas(), text, max_w, size.units, lines, 24);
    return (float)(n > 0 ? n : 1) * line_h;
}

static float info_tab_content_height(
    const ControlsMenuState* state, ControlsTab tab, float avail_w, int wide, const UiMetrics* m, Language lang
)
{
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);
    const float col_w = wide ? (0.5f * (avail_w - CONTROLS_COL_GAP)) : avail_w;
    const float text_w = col_w - 8.0f;
    const float rh = role_row_height(col_w, m);
    const float rows_h = (float)CONTROLS_ROLE_ROWS * rh + (float)(CONTROLS_ROLE_ROWS - 1) * 8.0f;

    if (tab == CONTROLS_TAB_GAMEPAD) {
        const float note_lh = cap_sz.units * 1.35f;
        const float n1 = measure_wrapped_height(i18n_get(lang, STR_CONTROLS_GP_LAYOUT_NOTE), text_w, cap_sz, note_lh);
        const float n2 = measure_wrapped_height(i18n_get(lang, STR_CONTROLS_MENU_NOTE), text_w, cap_sz, note_lh);
        const float left_h = CONTROLS_HEAD_H + 8.0f + rows_h + 14.0f + n1 + 8.0f + n2 + 8.0f;
        const float slot_h = role_row_height(col_w, m);
        const float right_h = CONTROLS_HEAD_H + 8.0f + 4.0f * slot_h + 3.0f * 8.0f + 8.0f;
        if (wide) return left_h > right_h ? left_h : right_h;
        return left_h + 14.0f + right_h;
    }
    if (tab == CONTROLS_TAB_TOUCH) {
        const float left_h = CONTROLS_HEAD_H + 8.0f + rows_h + 8.0f;
        const float note_h =
            measure_wrapped_height(i18n_get(lang, STR_CONTROLS_TOUCH_NOTE), text_w, label_sz, label_sz.units * 1.4f) +
            8.0f;
        if (wide) {
            const float right_h = CONTROLS_HEAD_H + 8.0f + note_h;
            return left_h > right_h ? left_h : right_h;
        }
        return left_h + 14.0f + note_h;
    }
    // Diagnostics tab
    const float left_h = CONTROLS_HEAD_H + 8.0f + rows_h + 8.0f;
    float note_h =
        measure_wrapped_height(i18n_get(lang, STR_CONTROLS_DIAG_NOTE), text_w, label_sz, label_sz.units * 1.4f);
    if (state && state->diag_flash > 0) {
        char msg[256];
        if (state->diag_status_arg[0] != '\0') {
            snprintf(msg, sizeof(msg), i18n_get(lang, state->diag_status_id), state->diag_status_arg);
        } else {
            snprintf(msg, sizeof(msg), "%s", i18n_get(lang, state->diag_status_id));
        }
        note_h += 18.0f + measure_wrapped_height(msg, text_w, cap_sz, label_sz.units * 1.25f);
    }
    note_h += 8.0f;
    if (wide) {
        const float right_h = CONTROLS_HEAD_H + 8.0f + note_h;
        return left_h > right_h ? left_h : right_h;
    }
    return left_h + 14.0f + note_h;
}

ControlsLayout controls_layout(const ControlsMenuState* state, const UiFrame* ui, Language lang)
{
    const UiMetrics* m = &ui->metrics;
    const char* tlabels[CONTROLS_TAB_COUNT];
    controls_tab_labels(lang, tlabels);
    const UiTabs tabs = ui_tabs(ui, get_font_atlas(), tlabels, CONTROLS_TAB_COUNT);

    const int has_dock = (state->tab == CONTROLS_TAB_KEYBOARD || state->tab == CONTROLS_TAB_DIAGNOSTICS);
    const UiScaffoldNeeds needs = {
        .tabs = &tabs,
        .dock_rows = has_dock ? 1 : 0,
        .beside_w = (state->tab == CONTROLS_TAB_KEYBOARD) ? UI_LESSER_WIDTH : 0.0f,
    };
    ControlsLayout layout = {.at = ui_scaffold(ui, &needs)};
    layout.tabs = ui_tabs_spec(&tabs, &layout.at);
    layout.panel = layout.at.body;
    layout.viewport = ui_inset(layout.panel, CONTROLS_PANEL_PAD);

    const float control_h = ui_control_height(m);
    if (state->tab == CONTROLS_TAB_KEYBOARD) {
        const char* reset_lbl = i18n_get(lang, STR_CONTROLS_RESET);
        const UiTextSize btn_sz = ui_text(m, UI_TEXT_LABEL);
        float rw = ui_labels_least_width(get_font_atlas(), &reset_lbl, 1, btn_sz, UI_BUTTON_TEXT_INSET);
        if (rw < UI_LESSER_WIDTH) rw = UI_LESSER_WIDTH;
        if (rw > 300.0f) rw = 300.0f;
        const float full_dock_w = (layout.at.way_on.x + layout.at.way_on.w) - layout.at.beside.x;
        if (rw > full_dock_w) rw = full_dock_w;
        layout.reset = (UiRect){layout.at.beside.x, layout.at.beside.y, rw, control_h};
        if (full_dock_w > rw + 120.0f) {
            layout.reset_hint = (UiRect){
                layout.reset.x + layout.reset.w + 16.0f,
                layout.reset.y,
                full_dock_w - rw - 16.0f,
                control_h,
            };
        }
    } else if (state->tab == CONTROLS_TAB_DIAGNOSTICS) {
        layout.diag_export = layout.at.way_on;
    }

    layout.row_h = control_h > 52.0f ? control_h : 52.0f;

    for (int pass = 0; pass < 2; pass++) {
        const float sb = (pass == 1) ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
        const float avail_w = layout.viewport.w - sb;
        layout.wide = (avail_w >= CONTROLS_WIDE_LEAST) ? 1 : 0;

        if (state->tab == CONTROLS_TAB_KEYBOARD) {
            const float step = layout.row_h + CONTROLS_ROW_GAP;
            const float x0 = layout.viewport.x;
            const float y0 = layout.viewport.y;
            if (layout.wide) {
                const float col_w = 0.5f * (avail_w - CONTROLS_COL_GAP);
                for (int pad = 0; pad < 2; pad++) {
                    const float cx = x0 + (float)pad * (col_w + CONTROLS_COL_GAP);
                    layout.kb_head[pad] = (UiRect){cx, y0, col_w, CONTROLS_HEAD_H};
                    for (int r = 0; r < 8; r++) {
                        layout.row[pad * 8 + r] =
                            (UiRect){cx, y0 + CONTROLS_HEAD_H + 8.0f + (float)r * step, col_w, layout.row_h};
                    }
                }
                const float pause_y = y0 + CONTROLS_HEAD_H + 8.0f + 8.0f * step + 10.0f;
                layout.row[KEY_BIND_PAUSE] = (UiRect){x0, pause_y, col_w, layout.row_h};
                layout.content_h = (pause_y + layout.row_h) - y0;
            } else {
                float y = y0;
                for (int pad = 0; pad < 2; pad++) {
                    layout.kb_head[pad] = (UiRect){x0, y, avail_w, CONTROLS_HEAD_H};
                    y += CONTROLS_HEAD_H + 8.0f;
                    for (int r = 0; r < 8; r++) {
                        layout.row[pad * 8 + r] = (UiRect){x0, y, avail_w, layout.row_h};
                        y += step;
                    }
                    y += 10.0f;
                }
                layout.row[KEY_BIND_PAUSE] = (UiRect){x0, y, avail_w, layout.row_h};
                layout.content_h = (y + layout.row_h) - y0;
            }
        } else {
            layout.content_h = info_tab_content_height(state, state->tab, avail_w, layout.wide, m, lang);
        }

        layout.has_scrollbar = ui_scroll_max_offset(layout.content_h, layout.viewport.h) > 0.0f;
        if (pass == 0 && !layout.has_scrollbar) break;
    }

    if (state->tab == CONTROLS_TAB_KEYBOARD && layout.has_scrollbar && state->scroll.scroll_y > 0.0f) {
        const float sy = state->scroll.scroll_y;
        layout.kb_head[0].y -= sy;
        layout.kb_head[1].y -= sy;
        for (int s = 0; s < KEY_BIND_SLOT_COUNT; s++)
            layout.row[s].y -= sy;
    }
    return layout;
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

static void controls_focus_items(
    const ControlsMenuState* state, const ControlsLayout* layout, int clip_scroll,
    UiFocusItem items[CONTROLS_FOCUS_COUNT]
)
{
    const int keyboard = (state->tab == CONTROLS_TAB_KEYBOARD);
    const int diagnostics = (state->tab == CONTROLS_TAB_DIAGNOSTICS);
    items[CONTROLS_FOCUS_TABS] = (UiFocusItem){layout->tabs.bounds, 1};
    for (int s = 0; s < KEY_BIND_SLOT_COUNT; s++) {
        const int id = CONTROLS_FOCUS_SLOT + s;
        items[id] = clip_scroll ? ui_scroll_focus_item(layout->viewport, layout->row[s], keyboard, state->focus == id)
                                : (UiFocusItem){layout->row[s], keyboard};
    }
    items[CONTROLS_FOCUS_RESET] = (UiFocusItem){layout->reset, keyboard};
    items[CONTROLS_FOCUS_DIAG_EXPORT] = (UiFocusItem){layout->diag_export, diagnostics};
}

static void select_tab(ControlsMenuState* state, ControlsTab tab)
{
    if (state->tab != tab) {
        state->tab = tab;
        memset(&state->scroll, 0, sizeof(state->scroll));
    }
}

static void controls_activate(ControlsMenuState* state, KeyBindings* bindings, int id)
{
    if (id >= CONTROLS_FOCUS_SLOT && id < CONTROLS_FOCUS_SLOT + KEY_BIND_SLOT_COUNT) {
        state->rebinding_slot = id - CONTROLS_FOCUS_SLOT;
    } else if (id == CONTROLS_FOCUS_RESET && bindings) {
        key_config_set_defaults(bindings);
        persist_active_bindings(state, bindings);
    } else if (id == CONTROLS_FOCUS_DIAG_EXPORT) {
        state->diag_requested = 1;
    }
}

void init_controls_menu(ControlsMenuState* state)
{
    if (!state) return;
    memset(state, 0, sizeof(*state));
    state->tab = CONTROLS_TAB_KEYBOARD;
    state->focus = CONTROLS_FOCUS_SLOT + KEY_BIND_P1_UP;
    state->rebinding_slot = -1;
    state->write_status = WRITE_COMPLETE;
}

int controls_menu_is_capturing(const ControlsMenuState* state)
{
    return (state != NULL && state->rebinding_slot >= 0) ? 1 : 0;
}

int controls_menu_take_diagnostics_request(ControlsMenuState* state)
{
    if (!state || !state->diag_requested) return 0;
    state->diag_requested = 0;
    return 1;
}

void controls_menu_set_diagnostics_result(ControlsMenuState* state, int ok, const char* exported_path)
{
    if (!state) return;
    state->diag_status_id = ok ? STR_DIAGNOSTICS_SAVED_FMT : STR_SAVE_FAILED;
    if (ok && exported_path) {
        platform_path_for_people(exported_path, state->diag_status_arg, sizeof(state->diag_status_arg));
    } else {
        state->diag_status_arg[0] = '\0';
    }
    state->diag_flash = 240;
}

ScreenResult update_controls_menu(
    ControlsMenuState* state, KeyBindings* bindings, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui, Language lang, const RawInputState* raw
)
{
    if (!state || !keyStates) return SCREEN_BACK;
    if (state->diag_flash > 0) state->diag_flash--;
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

    ControlsLayout layout = controls_layout(state, ui, lang);
    if (layout.content_h > 0.0f) {
        const float prev_scroll = state->scroll.scroll_y;
        ui_scroll_pane_update(&state->scroll, layout.viewport, layout.content_h, UI_SCROLLBAR_WIDTH, pointer);
        if (state->scroll.scroll_y != prev_scroll) layout = controls_layout(state, ui, lang);
    }

    const int clicked_tab = ui_tab_strip_update(&layout.tabs, pointer);
    if (clicked_tab >= 0) {
        select_tab(state, (ControlsTab)clicked_tab);
        state->focus = CONTROLS_FOCUS_TABS;
        return SCREEN_STAY;
    }

    const PointerState* act_ptr = (pointer && (pointer->dragging || state->scroll.thumb_drag)) ? NULL : pointer;
    UiFocusItem all_items[CONTROLS_FOCUS_COUNT];
    UiFocusItem visible_items[CONTROLS_FOCUS_COUNT];
    controls_focus_items(state, &layout, 0, all_items);
    controls_focus_items(state, &layout, 1, visible_items);
    const int chosen = ui_focus_chosen(visible_items, CONTROLS_FOCUS_COUNT, act_ptr, &nav, &state->focus);
    if (chosen >= 0) {
        controls_activate(state, bindings, chosen);
        return SCREEN_STAY;
    }

    int tab = (int)state->tab;
    const UiDir dir = ui_nav_dir(&nav);
    if (nav.prev_tab || nav.next_tab) {
        ui_tabs_step(&tab, CONTROLS_TAB_COUNT, nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        select_tab(state, (ControlsTab)tab);
        state->focus = CONTROLS_FOCUS_TABS;
    } else if (state->focus == CONTROLS_FOCUS_TABS &&
               !(layout.at.dock_in_bar && dir == UI_DIR_RIGHT && tab + 1 >= CONTROLS_TAB_COUNT) &&
               ui_tabs_step(&tab, CONTROLS_TAB_COUNT, dir)) {
        select_tab(state, (ControlsTab)tab);
    } else if (state->tab == CONTROLS_TAB_KEYBOARD) {
        ui_scroll_pane_move_focus(
            &state->scroll, layout.viewport, layout.content_h, all_items, visible_items, CONTROLS_FOCUS_COUNT,
            CONTROLS_FOCUS_SLOT, KEY_BIND_SLOT_COUNT, &state->focus, dir
        );
    } else if (layout.has_scrollbar &&
               ui_scroll_pane_step(&state->scroll, layout.viewport.h, layout.content_h, dir, CONTROLS_SCROLL_STEP)) {
        // Scrolled the info pane; focus moves only once the scroll hits its edge.
    } else {
        state->focus = ui_focus_neighbor(visible_items, CONTROLS_FOCUS_COUNT, state->focus, dir);
    }
    return SCREEN_STAY;
}

static void draw_pill_box(UiRect pill, const char* value, int listening, UiTextSize size)
{
    if (listening) {
        render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, 0.12f, 0.24f, 0.09f, 0.95f);
        ui_draw_border_2d(pill, 2.5f, 0.96f, 0.96f, 0.72f, 1.0f);
    } else {
        render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, 0.95f, 0.98f, 0.87f, 0.95f);
        ui_draw_border_2d(pill, 2.0f, 0.08f, 0.12f, 0.05f, 0.65f);
    }
    const float r = listening ? 0.96f : 0.06f;
    const float g = listening ? 0.98f : 0.10f;
    const float b = listening ? 0.86f : 0.04f;
    ui_draw_words_fitted(value, pill.x + 0.5f * pill.w, pill.y + 0.5f * pill.h, pill.w - 16.0f, size, r, g, b, 1.0f);
}

// A label and a value pill: side by side when wide, stacked cleanly when narrow.
static void draw_labelled_pill_row(
    UiRect row, const char* label, const char* value, float pill_frac, int focused, int listening, int interactive,
    const UiMetrics* m, const PointerState* pointer
)
{
    const UiButtonResult st = interactive ? ui_button_interact(row, pointer, 1) : (UiButtonResult){0};
    const int light = ui_draw_row_bg(row, interactive ? label : NULL, focused, listening, st.hovered, st.pressed, 0);
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);

    const UiRect inner = ui_inset(row, 10.0f);
    const int stacked = (!interactive && row.w < 560.0f);
    if (stacked) {
        const float top_cy = inner.y + 0.5f * label_sz.units;
        ui_draw_words_left(label, inner.x + 4.0f, top_cy, inner.w - 8.0f, label_sz, light);
        const float pill_y = inner.y + label_sz.units + 6.0f;
        const UiRect pill = {inner.x, pill_y, inner.w, inner.y + inner.h - pill_y};
        draw_pill_box(pill, value, listening, cap_sz);
        return;
    }

    float pill_w = row.w * pill_frac;
    if (pill_w < 140.0f) pill_w = 140.0f;
    if (pill_w > 520.0f) pill_w = 520.0f;
    if (pill_w > row.w * 0.58f) pill_w = row.w * 0.58f;
    const UiRect pill = {row.x + row.w - pill_w - 10.0f, row.y + 6.0f, pill_w, row.h - 12.0f};
    const float label_w = pill.x - (row.x + 16.0f) - 12.0f;
    ui_draw_words_left(label, row.x + 16.0f, row.y + 0.5f * row.h, label_w, label_sz, light);
    draw_pill_box(pill, value, listening, interactive ? cap_sz : cap_sz);
}

static void draw_keyboard_tab(
    const ControlsMenuState* state, const ControlsLayout* layout, const KeyBindings* bindings, const UiMetrics* m,
    const ScreenGeometry* screen, Language lang, const PointerState* pointer
)
{
    const StringId kb_titles[2] = {STR_CONTROLS_KB1, STR_CONTROLS_KB2};
    const UiRect vp = layout->viewport;
    const UiTextSize body_sz = ui_text(m, UI_TEXT_BODY);
    const PointerState* vp_ptr =
        (pointer && !pointer->dragging && !state->scroll.thumb_drag && ui_rect_contains(vp, pointer->x, pointer->y))
            ? pointer
            : NULL;

    render_set_scissor_2d(screen, vp.x - 6.0f, vp.y - 6.0f, vp.w + 12.0f, vp.h + 12.0f);
    for (int pad = 0; pad < 2; pad++) {
        const UiRect h = layout->kb_head[pad];
        if (h.y + h.h >= vp.y && h.y <= vp.y + vp.h) {
            ui_draw_words_left(i18n_get(lang, kb_titles[pad]), h.x + 6.0f, h.y + 0.5f * h.h, h.w - 12.0f, body_sz, 0);
            render_draw_rect_2d(h.x, h.y + h.h + 2.0f, h.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);
        }
    }
    for (int s = 0; s < KEY_BIND_SLOT_COUNT; s++) {
        const UiRect r = layout->row[s];
        if (r.y + r.h < vp.y || r.y > vp.y + vp.h) continue;
        const int listening = (state->rebinding_slot == s);
        const char* key_text = listening ? i18n_get(lang, STR_CONTROLS_PRESS_KEY)
                                         : key_config_key_label(key_config_get_slot(bindings, (KeyBindSlot)s), lang);
        draw_labelled_pill_row(
            r, i18n_get(lang, slot_label_id((KeyBindSlot)s)), key_text, listening ? 0.54f : 0.40f,
            state->focus == CONTROLS_FOCUS_SLOT + s, listening, 1, m, vp_ptr
        );
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout->content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);

    ui_draw_button(
        layout->reset, i18n_get(lang, STR_CONTROLS_RESET), ui_text(m, UI_TEXT_LABEL), UI_BTN_SUBTLE,
        state->focus == CONTROLS_FOCUS_RESET, 1, pointer
    );
    if (layout->reset_hint.w > 0.0f) {
        const char* hint;
        if (state->saved_flash > 0 && state->rebinding_slot < 0) {
            const StringId message = state->write_status == WRITE_PENDING  ? STR_SAVING
                                     : state->write_status == WRITE_FAILED ? STR_SAVE_FAILED
                                                                           : STR_CONTROLS_SAVED;
            hint = i18n_get(lang, message);
        } else {
            hint = i18n_get(lang, state->rebinding_slot >= 0 ? STR_CONTROLS_LISTEN_HINT : STR_CONTROLS_REBIND_HINT);
        }
        ui_draw_hint(layout->reset_hint, hint, m);
    }
}

static float draw_role_rows_at(
    float x, float y, float w, const StringId values[CONTROLS_ROLE_ROWS], const UiMetrics* m, Language lang
)
{
    static const StringId ROLES[CONTROLS_ROLE_ROWS] = {
        STR_CONTROLS_ROLE_DIRECTIONS, STR_CONTROLS_ROW_ACTION, STR_CONTROLS_ROW_SECOND,
        STR_CONTROLS_ROLE_STRAFE,     STR_CONTROLS_ROW_PAUSE,
    };
    const float rh = role_row_height(w, m);
    for (int i = 0; i < CONTROLS_ROLE_ROWS; i++) {
        draw_labelled_pill_row(
            (UiRect){x, y, w, rh}, i18n_get(lang, ROLES[i]), i18n_get(lang, values[i]), 0.56f, 0, 0, 0, m, NULL
        );
        y += rh + 8.0f;
    }
    return y;
}

static void draw_gamepad_tab(
    const ControlsMenuState* state, const ControlsLayout* layout, const InputRouter* router, const UiMetrics* m,
    const ScreenGeometry* screen, Language lang, const PointerState* pointer
)
{
    const UiRect vp = layout->viewport;
    const float sb = layout->has_scrollbar ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
    const float avail_w = vp.w - sb;
    const float col_w = layout->wide ? (0.5f * (avail_w - CONTROLS_COL_GAP)) : avail_w;
    const float left_x = vp.x;
    const float right_x = layout->wide ? (vp.x + col_w + CONTROLS_COL_GAP) : vp.x;
    const float sy = layout->has_scrollbar ? state->scroll.scroll_y : 0.0f;
    const UiTextSize body_sz = ui_text(m, UI_TEXT_BODY);
    const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);

    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    float y = vp.y - sy;
    ui_draw_words_left(
        i18n_get(lang, STR_CONTROLS_TAB_GAMEPAD), left_x + 4.0f, y + 0.5f * CONTROLS_HEAD_H, col_w - 8.0f, body_sz, 0
    );
    y += CONTROLS_HEAD_H + 8.0f;

    static const StringId VALUES[CONTROLS_ROLE_ROWS] = {
        STR_CONTROLS_GP_DIRECTIONS, STR_CONTROLS_GP_ACTION, STR_CONTROLS_GP_SECOND,
        STR_CONTROLS_GP_STRAFE,     STR_CONTROLS_GP_PAUSE,
    };
    y = draw_role_rows_at(left_x, y, col_w, VALUES, m, lang) + 6.0f;

    const float note_lh = cap_sz.units * 1.35f;
    const char* n1 = i18n_get(lang, STR_CONTROLS_GP_LAYOUT_NOTE);
    draw_text_block_2d(n1, left_x + 4.0f, y, col_w - 8.0f, cap_sz, note_lh);
    y += measure_wrapped_height(n1, col_w - 8.0f, cap_sz, note_lh) + 8.0f;
    const char* n2 = i18n_get(lang, STR_CONTROLS_MENU_NOTE);
    draw_text_block_2d(n2, left_x + 4.0f, y, col_w - 8.0f, cap_sz, note_lh);
    y += measure_wrapped_height(n2, col_w - 8.0f, cap_sz, note_lh) + 20.0f;

    float ry = layout->wide ? (vp.y - sy) : y;
    if (layout->wide) {
        render_draw_rect_2d(
            left_x + col_w + 0.5f * CONTROLS_COL_GAP - 1.0f, vp.y, 2.0f, vp.h, 0.08f, 0.12f, 0.05f, 0.18f
        );
    }
    ui_draw_words_left(
        i18n_get(lang, STR_CONTROLS_GP_CONNECTED), right_x + 4.0f, ry + 0.5f * CONTROLS_HEAD_H, col_w - 8.0f, body_sz, 0
    );
    ry += CONTROLS_HEAD_H + 8.0f;
    const float slot_h = role_row_height(col_w, m);
    for (int slot = 0; slot < 4; slot++) {
        const InputSource src = (InputSource)(INPUT_SRC_GAMEPAD_0 + slot);
        const int present = (router != NULL && router->present[src]) ? 1 : 0;
        char name[48];
        input_source_format_label(src, NULL, lang, name, sizeof(name));
        draw_labelled_pill_row(
            (UiRect){right_x, ry, col_w, slot_h}, name,
            i18n_get(lang, present ? STR_CONTROLS_GP_SLOT_ON : STR_CONTROLS_GP_SLOT_OFF), 0.44f, 0, present, 0, m, NULL
        );
        ry += slot_h + 8.0f;
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout->content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);
}

static void draw_touch_tab(
    const ControlsMenuState* state, const ControlsLayout* layout, const UiMetrics* m, const ScreenGeometry* screen,
    Language lang, const PointerState* pointer
)
{
    const UiRect vp = layout->viewport;
    const float sb = layout->has_scrollbar ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
    const float avail_w = vp.w - sb;
    const float col_w = layout->wide ? (0.5f * (avail_w - CONTROLS_COL_GAP)) : avail_w;
    const float left_x = vp.x;
    const float right_x = layout->wide ? (vp.x + col_w + CONTROLS_COL_GAP) : vp.x;
    const float sy = layout->has_scrollbar ? state->scroll.scroll_y : 0.0f;
    const UiTextSize body_sz = ui_text(m, UI_TEXT_BODY);
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);

    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    float y = vp.y - sy;
    ui_draw_words_left(
        i18n_get(lang, STR_CONTROLS_TAB_TOUCH), left_x + 4.0f, y + 0.5f * CONTROLS_HEAD_H, col_w - 8.0f, body_sz, 0
    );
    y += CONTROLS_HEAD_H + 8.0f;

    static const StringId VALUES[CONTROLS_ROLE_ROWS] = {
        STR_CONTROLS_TOUCH_DIRECTIONS, STR_CONTROLS_TOUCH_ACTION, STR_CONTROLS_TOUCH_SECOND,
        STR_CONTROLS_TOUCH_STRAFE,     STR_CONTROLS_TOUCH_PAUSE,
    };
    y = draw_role_rows_at(left_x, y, col_w, VALUES, m, lang) + 14.0f;

    const float note_y = layout->wide ? (vp.y - sy + CONTROLS_HEAD_H + 8.0f) : y;
    if (layout->wide) {
        render_draw_rect_2d(
            left_x + col_w + 0.5f * CONTROLS_COL_GAP - 1.0f, vp.y, 2.0f, vp.h, 0.08f, 0.12f, 0.05f, 0.18f
        );
    }
    draw_text_block_2d(
        i18n_get(lang, STR_CONTROLS_TOUCH_NOTE), right_x + 4.0f, note_y, col_w - 8.0f, label_sz, label_sz.units * 1.4f
    );
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout->content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);
}

static void draw_diagnostics_tab(
    const ControlsMenuState* state, const ControlsLayout* layout, const InputRouter* router, const UiMetrics* m,
    const ScreenGeometry* screen, Language lang, const PointerState* pointer
)
{
    const UiRect vp = layout->viewport;
    const float sb = layout->has_scrollbar ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
    const float avail_w = vp.w - sb;
    const float col_w = layout->wide ? (0.5f * (avail_w - CONTROLS_COL_GAP)) : avail_w;
    const float left_x = vp.x;
    const float right_x = layout->wide ? (vp.x + col_w + CONTROLS_COL_GAP) : vp.x;
    const float sy = layout->has_scrollbar ? state->scroll.scroll_y : 0.0f;
    const UiTextSize body_sz = ui_text(m, UI_TEXT_BODY);
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);

    char display_buf[64];
    if (screen != NULL) {
        snprintf(
            display_buf, sizeof(display_buf), "%dx%d @ %.2fx", screen->surface.width_px, screen->surface.height_px,
            (double)screen->surface.px_per_reference
        );
    } else {
        snprintf(display_buf, sizeof(display_buf), "-");
    }

    char input_buf[128];
    if (router != NULL) {
        input_source_format_label(router->last_active_source, NULL, lang, input_buf, sizeof(input_buf));
    } else {
        snprintf(input_buf, sizeof(input_buf), "-");
    }

    char storage_buf[PATH_MAX + 64];
    char raw_root[PATH_MAX];
    if (platform_get_root_dir(raw_root, sizeof(raw_root)) != 0) {
        snprintf(storage_buf, sizeof(storage_buf), "-");
    } else if (!platform_path_for_people(raw_root, storage_buf, sizeof(storage_buf))) {
        snprintf(
            storage_buf, sizeof(storage_buf), "%s (%.48s)", i18n_get(lang, STR_CONTROLS_DIAG_BROWSER_STORAGE), raw_root
        );
    }

    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    float y = vp.y - sy;
    ui_draw_words_left(
        i18n_get(lang, STR_CONTROLS_TAB_DIAGNOSTICS), left_x + 4.0f, y + 0.5f * CONTROLS_HEAD_H, col_w - 8.0f, body_sz,
        0
    );
    y += CONTROLS_HEAD_H + 8.0f;

    const StringId labels[5] = {
        STR_CONTROLS_DIAG_VERSION, STR_CONTROLS_DIAG_PLATFORM, STR_CONTROLS_DIAG_DISPLAY,
        STR_CONTROLS_DIAG_INPUT,   STR_CONTROLS_DIAG_STORAGE,
    };
    const char* values[5] = {PNB_VERSION, pnb_platform_name(), display_buf, input_buf, storage_buf};
    const float rh = role_row_height(col_w, m);
    for (int i = 0; i < 5; i++) {
        draw_labelled_pill_row(
            (UiRect){left_x, y, col_w, rh}, i18n_get(lang, labels[i]), values[i], 0.56f, 0, 0, 0, m, NULL
        );
        y += rh + 8.0f;
    }

    float note_y = layout->wide ? (vp.y - sy + CONTROLS_HEAD_H + 8.0f) : (y + 14.0f);
    if (layout->wide) {
        render_draw_rect_2d(
            left_x + col_w + 0.5f * CONTROLS_COL_GAP - 1.0f, vp.y, 2.0f, vp.h, 0.08f, 0.12f, 0.05f, 0.18f
        );
    }
    const char* diag_note = i18n_get(lang, STR_CONTROLS_DIAG_NOTE);
    draw_text_block_2d(diag_note, right_x + 4.0f, note_y, col_w - 8.0f, label_sz, label_sz.units * 1.4f);

    if (state->diag_flash > 0) {
        char msg[256];
        if (state->diag_status_arg[0] != '\0') {
            snprintf(msg, sizeof(msg), i18n_get(lang, state->diag_status_id), state->diag_status_arg);
        } else {
            snprintf(msg, sizeof(msg), "%s", i18n_get(lang, state->diag_status_id));
        }
        const float status_y =
            note_y + measure_wrapped_height(diag_note, col_w - 8.0f, label_sz, label_sz.units * 1.4f) + 18.0f;
        draw_text_block_2d(
            msg, right_x + 4.0f, status_y, col_w - 8.0f, ui_text(m, UI_TEXT_CAPTION), label_sz.units * 1.25f
        );
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout->content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);

    ui_draw_button(
        layout->diag_export, i18n_get(lang, STR_DIAGNOSTICS_EXPORT), body_sz, UI_BTN_PRIMARY,
        state->focus == CONTROLS_FOCUS_DIAG_EXPORT, 1, pointer
    );
}

void draw_controls_menu(
    const ControlsMenuState* state, const InputRouter* router, const KeyBindings* bindings, const PointerState* pointer,
    const UiFrame* ui, const ScreenGeometry* screen, Language lang, ResourceManager* rm
)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const UiMetrics* m = &ui->metrics;
    const ControlsLayout layout = controls_layout(state, ui, lang);
    const char* tlabels[CONTROLS_TAB_COUNT];
    controls_tab_labels(lang, tlabels);
    ui_draw_tab_strip(
        &layout.tabs, tlabels, (int)state->tab, ui_text(m, UI_TEXT_LABEL), state->focus == CONTROLS_FOCUS_TABS, pointer
    );
    ui_draw_panel(layout.panel);

    switch (state->tab) {
    case CONTROLS_TAB_GAMEPAD:
        draw_gamepad_tab(state, &layout, router, m, screen, lang, pointer);
        break;
    case CONTROLS_TAB_TOUCH:
        draw_touch_tab(state, &layout, m, screen, lang, pointer);
        break;
    case CONTROLS_TAB_DIAGNOSTICS:
        draw_diagnostics_tab(state, &layout, router, m, screen, lang, pointer);
        break;
    case CONTROLS_TAB_KEYBOARD:
    default:
        draw_keyboard_tab(state, &layout, bindings, m, screen, lang, pointer);
        break;
    }
}
