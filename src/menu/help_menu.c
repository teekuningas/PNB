#include "help_menu.h"
#include <stdio.h>
#include "menu_types.h"
#include "display.h"
#include "i18n.h"
#include "input_profile.h"
#include "key_config.h"
#include "key_states.h"
#include "render.h"
#include "resource_manager.h"
#include "menu_helpers.h"

void init_help_menu(HelpMenuState* state)
{
    state->page = 0;
}

MenuStage update_help_menu(HelpMenuState* state, const KeyStates* keyStates)
{
    if (keyStates->released[0][KEY_1]) {
        return MENU_STAGE_FRONT;
    } else if (keyStates->released[0][KEY_LEFT]) {
        if (state->page > 0) {
            state->page--;
        }
    } else if (keyStates->released[0][KEY_2] || keyStates->released[0][KEY_RIGHT]) {
        state->page++;
        if (state->page >= HELP_PAGE_COUNT) {
            return MENU_STAGE_FRONT;
        }
    }

    return MENU_STAGE_HELP;
}

void draw_help_menu(const HelpMenuState* state, const RenderState* rs, ResourceManager* rm)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    const float left_margin = VIRTUAL_WIDTH * 0.08f;
    const float block_width = VIRTUAL_WIDTH * 0.84f;
    const float top_margin = VIRTUAL_HEIGHT * 0.08f;
    const float title_size = 48.0f;
    const float subtitle_size = 36.0f;
    const float text_size = 28.0f;
    const float line_spacing = 40.0f;
    const float title_bottom_margin = 55.0f;
    const float section_spacing = 36.0f;

    float current_y = top_margin;

    const KeyBindings* bindings = key_config_get_active();
    const InputProfile* profile = input_profile_get_active();
    const Language lang = i18n_get_language();

    if (state->page == 0) {
        char line[128];
        char dir_buf[64];
        const int single_pad = !input_profile_pad_available(profile, 1);
        const float p0_title = single_pad ? 56.0f : title_size;
        const float p0_sub = single_pad ? 44.0f : subtitle_size;
        const float p0_text = single_pad ? 36.0f : text_size;
        const float p0_spacing = single_pad ? 52.0f : line_spacing;

        draw_text_2d(i18n_get(STR_HELP_CONTROLS_TITLE), left_margin, current_y, p0_title, TEXT_ALIGN_LEFT);
        current_y += p0_title + title_bottom_margin;

        const StringId pad_titles[HUMAN_PAD_COUNT] = {STR_PAD_1, STR_PAD_2};
        for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
            if (!input_profile_pad_available(profile, pad)) continue;
            const char* pad_header = (profile->pad_device[pad] == INPUT_DEVICE_TOUCH) ? i18n_get(STR_TOUCH_CONTROLS)
                                                                                      : i18n_get(pad_titles[pad]);
            draw_text_2d(pad_header, left_margin, current_y, p0_sub, TEXT_ALIGN_LEFT);
            current_y += p0_sub + 16.0f;

            input_profile_format_directions(profile, bindings, pad, lang, 0, dir_buf, sizeof(dir_buf));
            snprintf(line, sizeof(line), i18n_get(STR_HELP_CTRL_DIR_FMT), dir_buf);
            draw_text_2d(line, left_margin, current_y, p0_text, TEXT_ALIGN_LEFT);
            current_y += p0_spacing;

            snprintf(
                line, sizeof(line), i18n_get(STR_HELP_CTRL_ACT1_FMT),
                input_profile_control_label(profile, bindings, pad, INPUT_CONTROL_ACTION, lang)
            );
            draw_text_2d(line, left_margin, current_y, p0_text, TEXT_ALIGN_LEFT);
            current_y += p0_spacing;

            snprintf(
                line, sizeof(line), i18n_get(STR_HELP_CTRL_ACT2_FMT),
                input_profile_control_label(profile, bindings, pad, INPUT_CONTROL_SECOND_ACTION, lang)
            );
            draw_text_2d(line, left_margin, current_y, p0_text, TEXT_ALIGN_LEFT);
            current_y += p0_spacing;

            snprintf(
                line, sizeof(line), i18n_get(STR_HELP_CTRL_STRAFE_L_FMT),
                input_profile_control_label(profile, bindings, pad, INPUT_CONTROL_STRAFE_LEFT, lang)
            );
            draw_text_2d(line, left_margin, current_y, p0_text, TEXT_ALIGN_LEFT);
            current_y += p0_spacing;

            snprintf(
                line, sizeof(line), i18n_get(STR_HELP_CTRL_STRAFE_R_FMT),
                input_profile_control_label(profile, bindings, pad, INPUT_CONTROL_STRAFE_RIGHT, lang)
            );
            draw_text_2d(line, left_margin, current_y, p0_text, TEXT_ALIGN_LEFT);
            current_y += p0_spacing;

            current_y += section_spacing;
        }

        snprintf(
            line, sizeof(line), i18n_get(STR_HELP_CTRL_PAUSE_FMT),
            input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_PAUSE, lang)
        );
        draw_text_2d(line, left_margin, current_y, p0_text, TEXT_ALIGN_LEFT);
    } else {
        const char* title = "";
        const char* content = "";

        switch (state->page) {
        case 1:
            title = i18n_get(STR_HELP_BATTING_TITLE);
            content = i18n_get(STR_HELP_BATTING_BODY);
            break;
        case 2:
            title = i18n_get(STR_HELP_RUNNING_TITLE);
            content = i18n_get(STR_HELP_RUNNING_BODY);
            break;
        case 3:
            title = i18n_get(STR_HELP_PITCHING_TITLE);
            content = i18n_get(STR_HELP_PITCHING_BODY);
            break;
        case 4:
            title = i18n_get(STR_HELP_FIELDING_TITLE);
            content = i18n_get(STR_HELP_FIELDING_BODY);
            break;
        case 5:
            title = i18n_get(STR_HELP_ABOUT_TITLE);
            content = i18n_get(STR_HELP_ABOUT_BODY);
            break;
        default:
            break;
        }

        draw_text_2d(title, left_margin, current_y, title_size, TEXT_ALIGN_LEFT);
        draw_text_block_2d(
            content, left_margin, current_y + title_size + title_bottom_margin, block_width, text_size, line_spacing
        );
    }

    char footer[192];
    snprintf(
        footer, sizeof(footer), i18n_get(STR_HELP_PAGE_HINT_FMT), state->page + 1, HELP_PAGE_COUNT,
        input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_LEFT, lang),
        input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_RIGHT, lang),
        input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_SECOND_ACTION, lang)
    );
    draw_text_2d_fit(
        footer, VIRTUAL_WIDTH * 0.5f, VIRTUAL_HEIGHT * 0.925f, VIRTUAL_WIDTH - 120.0f, 28.0f, TEXT_ALIGN_CENTER
    );
}
