#include "front_menu.h"
#include <stdio.h>
#include <string.h>
#include "render.h"
#include "display.h"
#include "font.h"
#include "i18n.h"
#include "input_profile.h"
#include "key_config.h"
#include "key_states.h"
#include "menu_types.h"
#include "resource_manager.h"
#include "menu_helpers.h"
#include "version.h"

enum {
    FRONT_ITEM_PLAY = 0,
    FRONT_ITEM_CUP = 1,
    FRONT_ITEM_HELP = 2,
    FRONT_ITEM_LANGUAGE = 3,
    FRONT_ITEM_QUIT = 4,
    FRONT_ITEM_COUNT = 5
};

void init_front_menu_state(FrontMenuState* state)
{
    state->pointer = 0;
    state->rem = FRONT_ITEM_COUNT;
}

MenuStage update_front_menu(FrontMenuState* state, const KeyStates* keyStates)
{
    if (keyStates->released[0][KEY_2]) {
        switch (state->pointer) {
        case FRONT_ITEM_PLAY:
            return MENU_STAGE_TEAM_SELECTION;
        case FRONT_ITEM_CUP:
            return MENU_STAGE_CUP;
        case FRONT_ITEM_HELP:
            return MENU_STAGE_HELP;
        case FRONT_ITEM_LANGUAGE:
            i18n_toggle_language();
            break;
        case FRONT_ITEM_QUIT:
            return MENU_STAGE_QUIT;
        default:
            break;
        }
    } else if (state->pointer == FRONT_ITEM_LANGUAGE &&
               (keyStates->released[0][KEY_LEFT] || keyStates->released[0][KEY_RIGHT])) {
        i18n_toggle_language();
    } else if (keyStates->released[0][KEY_DOWN]) {
        state->pointer = (state->pointer + 1) % state->rem;
    } else if (keyStates->released[0][KEY_UP]) {
        state->pointer = (state->pointer - 1 + state->rem) % state->rem;
    }
    return MENU_STAGE_FRONT;
}

void draw_front_menu(const FrontMenuState* state, const RenderState* rs, ResourceManager* rm)
{
    const float title_y = VIRTUAL_HEIGHT * 0.1f;
    const float menu_start_y = VIRTUAL_HEIGHT * 0.36f;
    const float menu_spacing = VIRTUAL_HEIGHT * 0.09f;
    const float title_fontsize = 110.0f;
    const float menu_fontsize = 52.0f;
    const float hint_fontsize = 28.0f;

    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    // Batter (left) and Catcher (right) artwork
    float img_height = VIRTUAL_HEIGHT * 0.8f;
    float y_pos = VIRTUAL_HEIGHT - img_height - (VIRTUAL_HEIGHT * 0.10f);

    float batter_img_width = img_height * 0.5f;
    float batter_x = VIRTUAL_WIDTH * 0.1f;
    draw_texture_2d(
        resource_manager_get_texture(rm, "data/textures/batter.png"), batter_x, y_pos, batter_img_width, img_height
    );

    float catcher_img_width = img_height * 0.8f;
    float catcher_x = VIRTUAL_WIDTH * 1.05f - catcher_img_width;
    draw_texture_2d(
        resource_manager_get_texture(rm, "data/textures/catcher.png"), catcher_x, y_pos, catcher_img_width, img_height
    );

    const float center_x = VIRTUAL_WIDTH / 2.0f;
    draw_text_2d(i18n_get(STR_GAME_TITLE), center_x, title_y, title_fontsize, TEXT_ALIGN_CENTER);

    const char* items[FRONT_ITEM_COUNT] = {
        i18n_get(STR_MENU_PLAY),     i18n_get(STR_MENU_CUP),  i18n_get(STR_MENU_HELP),
        i18n_get(STR_MENU_LANGUAGE), i18n_get(STR_MENU_QUIT),
    };

    float max_width = 0.0f;
    for (int i = 0; i < FRONT_ITEM_COUNT; i++) {
        draw_text_2d(items[i], center_x, menu_start_y + (float)i * menu_spacing, menu_fontsize, TEXT_ALIGN_CENTER);
        float w = get_text_width_2d(items[i], (unsigned int)strlen(items[i]), menu_fontsize);
        if (w > max_width) max_width = w;
    }

    float arrow_size = 70.0f;
    float arrow_x = center_x + max_width * 0.5f + 30.0f;
    float arrow_y = menu_start_y + ((float)state->pointer * menu_spacing) - (arrow_size - menu_fontsize) * 0.5f;
    draw_menu_arrow_2d(rm, arrow_x, arrow_y, arrow_size);

    const KeyBindings* bindings = key_config_get_active();
    const InputProfile* profile = input_profile_get_active();
    const Language lang = i18n_get_language();
    char dir_buf[64];
    char hint[160];
    input_profile_format_directions(profile, bindings, 0, lang, 1, dir_buf, sizeof(dir_buf));
    snprintf(
        hint, sizeof(hint), i18n_get(STR_FRONT_MENU_KEY_HINT_FMT), dir_buf,
        input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_ACTION, lang)
    );
    draw_text_2d_fit(hint, center_x, VIRTUAL_HEIGHT * 0.93f, VIRTUAL_WIDTH - 160.0f, hint_fontsize, TEXT_ALIGN_CENTER);

    const char* version_label = "v" PNB_VERSION;
    float ver_w = get_text_width_2d(version_label, (unsigned int)strlen(version_label), hint_fontsize);
    draw_text_2d(version_label, VIRTUAL_WIDTH - 40.0f - ver_w, VIRTUAL_HEIGHT * 0.93f, hint_fontsize, TEXT_ALIGN_LEFT);
}
