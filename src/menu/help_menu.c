#include "help_menu.h"
#include <stdio.h>
#include "menu_types.h"
#include "display.h"
#include "i18n.h"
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
    }

    if (keyStates->released[0][KEY_LEFT] && state->page > 0) {
        state->page--;
    }

    if (keyStates->released[0][KEY_2] || keyStates->released[0][KEY_RIGHT]) {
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

    if (state->page == 0) {
        draw_text_2d(i18n_get(STR_HELP_CONTROLS_TITLE), left_margin, current_y, title_size, TEXT_ALIGN_LEFT);
        current_y += title_size + title_bottom_margin;

        draw_text_2d(i18n_get(STR_PAD_1), left_margin, current_y, subtitle_size, TEXT_ALIGN_LEFT);
        current_y += subtitle_size + 14.0f;
        draw_text_2d(i18n_get(STR_HELP_P1_DIR), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
        current_y += line_spacing;
        draw_text_2d(i18n_get(STR_HELP_P1_ACT1), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
        current_y += line_spacing;
        draw_text_2d(i18n_get(STR_HELP_P1_ACT2), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
        current_y += line_spacing;
        draw_text_2d(i18n_get(STR_HELP_P1_STRAFE_L), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
        current_y += line_spacing;
        draw_text_2d(i18n_get(STR_HELP_P1_STRAFE_R), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
        current_y += line_spacing;
        draw_text_2d(i18n_get(STR_HELP_P1_PAUSE), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
        current_y += section_spacing;

        draw_text_2d(i18n_get(STR_PAD_2), left_margin, current_y, subtitle_size, TEXT_ALIGN_LEFT);
        current_y += subtitle_size + 14.0f;
        draw_text_2d(i18n_get(STR_HELP_P2_DIR), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
        current_y += line_spacing;
        draw_text_2d(i18n_get(STR_HELP_P2_ACT1), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
        current_y += line_spacing;
        draw_text_2d(i18n_get(STR_HELP_P2_ACT2), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
        current_y += line_spacing;
        draw_text_2d(i18n_get(STR_HELP_P2_STRAFE_L), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
        current_y += line_spacing;
        draw_text_2d(i18n_get(STR_HELP_P2_STRAFE_R), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
        current_y += line_spacing;
        draw_text_2d(i18n_get(STR_HELP_P2_PAUSE), left_margin, current_y, text_size, TEXT_ALIGN_LEFT);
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
        default:
            break;
        }

        draw_text_2d(title, left_margin, current_y, title_size, TEXT_ALIGN_LEFT);
        draw_text_block_2d(
            content, left_margin, current_y + title_size + title_bottom_margin, block_width, text_size, line_spacing
        );
    }

    char footer[128];
    snprintf(footer, sizeof(footer), i18n_get(STR_HELP_PAGE_HINT_FMT), state->page + 1, HELP_PAGE_COUNT);
    draw_text_2d(footer, VIRTUAL_WIDTH * 0.5f, VIRTUAL_HEIGHT * 0.93f, 24.0f, TEXT_ALIGN_CENTER);
}
