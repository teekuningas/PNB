#include "help_menu.h"
#include <stdio.h>
#include <string.h>
#include "menu_types.h"
#include "display.h"
#include "font.h"
#include "i18n.h"
#include "input_profile.h"
#include "key_config.h"
#include "key_states.h"
#include "render.h"
#include "resource_manager.h"
#include "menu_helpers.h"
#include "text_layout.h"
#include "ui_draw.h"
#include "ui_layout.h"

#define HELP_MAX_WRAP_LINES 64

static UiTabStripSpec help_tab_spec(void)
{
    return (UiTabStripSpec){
        .bounds = {316.0f, 36.0f, 1556.0f, 62.0f},
        .count = HELP_PAGE_COUNT,
        .gap = 10.0f,
    };
}

static UiRect help_card_rect(void)
{
    return (UiRect){96.0f, 126.0f, 1728.0f, 756.0f};
}

static UiRect help_body_viewport(void)
{
    return (UiRect){142.0f, 224.0f, 1636.0f, 624.0f};
}

static UiRect help_prev_rect(void)
{
    return (UiRect){96.0f, 912.0f, 280.0f, 62.0f};
}

static UiRect help_next_rect(void)
{
    return (UiRect){1544.0f, 912.0f, 280.0f, 62.0f};
}

static const char* help_page_content(int page)
{
    switch (page) {
    case 1:
        return i18n_get(STR_HELP_BATTING_BODY);
    case 2:
        return i18n_get(STR_HELP_RUNNING_BODY);
    case 3:
        return i18n_get(STR_HELP_PITCHING_BODY);
    case 4:
        return i18n_get(STR_HELP_FIELDING_BODY);
    case 5:
        return i18n_get(STR_HELP_ABOUT_BODY);
    default:
        return "";
    }
}

static float help_body_content_height(int page)
{
    if (page == 0) {
        const InputProfile* profile = input_profile_get_active();
        const int single_pad = !input_profile_pad_available(profile, 1);
        return single_pad ? 360.0f : 560.0f;
    }
    UiRect vp = help_body_viewport();
    TextLine lines[HELP_MAX_WRAP_LINES];
    int count =
        text_layout_wrap(get_font_atlas(), help_page_content(page), vp.w - 32.0f, 28.0f, lines, HELP_MAX_WRAP_LINES);
    return (float)count * 42.0f + 16.0f;
}

void init_help_menu(HelpMenuState* state)
{
    state->page = 0;
    memset(&state->scroll, 0, sizeof(state->scroll));
}

MenuStage update_help_menu(HelpMenuState* state, const KeyStates* keyStates, const PointerState* pointer)
{
    UiTabStripSpec tabs = help_tab_spec();
    UiRect vp = help_body_viewport();
    ui_scroll_pane_update(&state->scroll, vp, help_body_content_height(state->page), 18.0f, pointer);

    if (pointer && pointer->active) {
        if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            return MENU_STAGE_FRONT;
        }
        int clicked_tab = ui_tab_strip_update(&tabs, pointer);
        if (clicked_tab >= 0 && clicked_tab < HELP_PAGE_COUNT) {
            state->page = clicked_tab;
            memset(&state->scroll, 0, sizeof(state->scroll));
            return MENU_STAGE_HELP;
        }
        if (state->page > 0 && ui_button_interact(help_prev_rect(), pointer, 1).clicked) {
            state->page--;
            memset(&state->scroll, 0, sizeof(state->scroll));
            return MENU_STAGE_HELP;
        }
        if (ui_button_interact(help_next_rect(), pointer, 1).clicked) {
            state->page++;
            memset(&state->scroll, 0, sizeof(state->scroll));
            if (state->page >= HELP_PAGE_COUNT) {
                return MENU_STAGE_FRONT;
            }
            return MENU_STAGE_HELP;
        }
    }

    if (keyStates->released[0][KEY_1]) {
        return MENU_STAGE_FRONT;
    } else if (keyStates->released[0][KEY_LEFT]) {
        if (state->page > 0) {
            state->page--;
            memset(&state->scroll, 0, sizeof(state->scroll));
        }
    } else if (keyStates->released[0][KEY_2] || keyStates->released[0][KEY_RIGHT]) {
        state->page++;
        memset(&state->scroll, 0, sizeof(state->scroll));
        if (state->page >= HELP_PAGE_COUNT) {
            return MENU_STAGE_FRONT;
        }
    }

    return MENU_STAGE_HELP;
}

void draw_help_menu(const HelpMenuState* state, const PointerState* pointer, const RenderState* rs, ResourceManager* rm)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    ui_draw_back_button(pointer);

    const char* tab_labels[HELP_PAGE_COUNT] = {
        i18n_get(STR_HELP_CONTROLS_TITLE), i18n_get(STR_HELP_BATTING_TITLE),  i18n_get(STR_HELP_RUNNING_TITLE),
        i18n_get(STR_HELP_PITCHING_TITLE), i18n_get(STR_HELP_FIELDING_TITLE), i18n_get(STR_HELP_ABOUT_TITLE),
    };
    UiTabStripSpec tabs = help_tab_spec();
    ui_draw_tab_strip(&tabs, tab_labels, state->page, 26.0f, pointer);

    UiRect card = help_card_rect();
    ui_draw_panel(card);

    const UiRect vp = help_body_viewport();
    const float title_size = 44.0f;
    const float subtitle_size = 34.0f;
    const float text_size = 28.0f;
    const float line_spacing = 42.0f;

    const char* page_title = (state->page >= 0 && state->page < HELP_PAGE_COUNT) ? tab_labels[state->page] : "";
    draw_text_2d(page_title, vp.x, card.y + 28.0f, title_size, TEXT_ALIGN_LEFT);
    render_draw_rect_2d(vp.x, card.y + 84.0f, vp.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

    const KeyBindings* bindings = key_config_get_active();
    const InputProfile* profile = input_profile_get_active();
    const Language lang = i18n_get_language();

    float content_h = help_body_content_height(state->page);
    float body_w = (ui_scroll_max_offset(content_h, vp.h) > 0.0f) ? (vp.w - 30.0f) : vp.w;

    render_set_scissor_2d(rs, vp.x, vp.y, vp.w, vp.h);
    float current_y = vp.y - state->scroll.scroll_y;

    if (state->page == 0) {
        char line[128];
        char dir_buf[64];
        const int single_pad = !input_profile_pad_available(profile, 1);
        const float p0_sub = single_pad ? 40.0f : subtitle_size;
        const float p0_text = single_pad ? 34.0f : text_size;
        const float p0_spacing = single_pad ? 48.0f : 38.0f;
        const float section_spacing = single_pad ? 28.0f : 24.0f;

        const StringId pad_titles[HUMAN_PAD_COUNT] = {STR_PAD_1, STR_PAD_2};
        for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
            if (!input_profile_pad_available(profile, pad)) continue;
            const char* pad_header = (profile->pad_device[pad] == INPUT_DEVICE_TOUCH) ? i18n_get(STR_TOUCH_CONTROLS)
                                                                                      : i18n_get(pad_titles[pad]);
            draw_text_2d(pad_header, vp.x, current_y, p0_sub, TEXT_ALIGN_LEFT);
            current_y += p0_sub + 14.0f;

            input_profile_format_directions(profile, bindings, pad, lang, 0, dir_buf, sizeof(dir_buf));
            snprintf(line, sizeof(line), i18n_get(STR_HELP_CTRL_DIR_FMT), dir_buf);
            draw_text_2d(line, vp.x, current_y, p0_text, TEXT_ALIGN_LEFT);
            current_y += p0_spacing;

            snprintf(
                line, sizeof(line), i18n_get(STR_HELP_CTRL_ACT1_FMT),
                input_profile_control_label(profile, bindings, pad, INPUT_CONTROL_ACTION, lang)
            );
            draw_text_2d(line, vp.x, current_y, p0_text, TEXT_ALIGN_LEFT);
            current_y += p0_spacing;

            snprintf(
                line, sizeof(line), i18n_get(STR_HELP_CTRL_ACT2_FMT),
                input_profile_control_label(profile, bindings, pad, INPUT_CONTROL_SECOND_ACTION, lang)
            );
            draw_text_2d(line, vp.x, current_y, p0_text, TEXT_ALIGN_LEFT);
            current_y += p0_spacing;

            snprintf(
                line, sizeof(line), i18n_get(STR_HELP_CTRL_STRAFE_L_FMT),
                input_profile_control_label(profile, bindings, pad, INPUT_CONTROL_STRAFE_LEFT, lang)
            );
            draw_text_2d(line, vp.x, current_y, p0_text, TEXT_ALIGN_LEFT);
            current_y += p0_spacing;

            snprintf(
                line, sizeof(line), i18n_get(STR_HELP_CTRL_STRAFE_R_FMT),
                input_profile_control_label(profile, bindings, pad, INPUT_CONTROL_STRAFE_RIGHT, lang)
            );
            draw_text_2d(line, vp.x, current_y, p0_text, TEXT_ALIGN_LEFT);
            current_y += p0_spacing;

            current_y += section_spacing;
        }

        snprintf(
            line, sizeof(line), i18n_get(STR_HELP_CTRL_PAUSE_FMT),
            input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_PAUSE, lang)
        );
        draw_text_2d(line, vp.x, current_y, p0_text, TEXT_ALIGN_LEFT);
    } else {
        draw_text_block_2d(help_page_content(state->page), vp.x, current_y, body_w, text_size, line_spacing);
    }
    render_clear_scissor_2d();

    ui_draw_scrollbar(vp, content_h, 18.0f, &state->scroll, pointer);

    ui_draw_button(help_prev_rect(), i18n_get(STR_UI_PREV), 30.0f, UI_BTN_SUBTLE, 0, state->page > 0, pointer);
    const char* next_label = (state->page + 1 < HELP_PAGE_COUNT) ? i18n_get(STR_UI_NEXT) : i18n_get(STR_MAIN_MENU);
    ui_draw_button(help_next_rect(), next_label, 30.0f, UI_BTN_PRIMARY, 0, 1, pointer);

    if (profile->pad_device[0] != INPUT_DEVICE_TOUCH) {
        char footer[192];
        snprintf(
            footer, sizeof(footer), i18n_get(STR_HELP_PAGE_HINT_FMT), state->page + 1, HELP_PAGE_COUNT,
            input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_LEFT, lang),
            input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_RIGHT, lang),
            input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_SECOND_ACTION, lang)
        );
        draw_text_2d_fit(footer, VIRTUAL_WIDTH * 0.5f, 928.0f, 1080.0f, 26.0f, TEXT_ALIGN_CENTER);
    }
}
