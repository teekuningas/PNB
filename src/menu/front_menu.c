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
#include "ui_draw.h"
#include "ui_layout.h"
#include "version.h"

enum {
    FRONT_ITEM_PLAY = 0,
    FRONT_ITEM_CONTEST = 1,
    FRONT_ITEM_CUP = 2,
    FRONT_ITEM_HELP = 3,
    FRONT_ITEM_LANGUAGE = 4,
    FRONT_ITEM_QUIT = 5,
    FRONT_ITEM_COUNT = 6
};

static UiRect front_menu_item_rect(int index)
{
    const float btn_w = 520.0f;
    const float btn_h = 68.0f;
    const float spacing = 84.0f;
    const float start_y = 310.0f;
    return (UiRect){((float)VIRTUAL_WIDTH - btn_w) * 0.5f, start_y + (float)index * spacing, btn_w, btn_h};
}

static MenuStage activate_front_item(int index)
{
    switch (index) {
    case FRONT_ITEM_PLAY:
        return MENU_STAGE_TEAM_SELECTION;
    case FRONT_ITEM_CONTEST:
        return MENU_STAGE_CONTEST_SELECTION;
    case FRONT_ITEM_CUP:
        return MENU_STAGE_CUP;
    case FRONT_ITEM_HELP:
        return MENU_STAGE_HELP;
    case FRONT_ITEM_LANGUAGE:
        i18n_toggle_language();
        return MENU_STAGE_FRONT;
    case FRONT_ITEM_QUIT:
        return MENU_STAGE_QUIT;
    default:
        return MENU_STAGE_FRONT;
    }
}

void init_front_menu_state(FrontMenuState* state)
{
    state->pointer = 0;
    state->rem = FRONT_ITEM_COUNT;
}

MenuStage update_front_menu(FrontMenuState* state, const KeyStates* keyStates, const PointerState* pointer)
{
    if (pointer && pointer->active) {
        for (int i = 0; i < FRONT_ITEM_COUNT; i++) {
            UiButtonResult res = ui_button_interact(front_menu_item_rect(i), pointer, 1);
            if (res.hovered && pointer->moved) {
                state->pointer = i;
            }
            if (res.clicked) {
                state->pointer = i;
                return activate_front_item(i);
            }
        }
    }

    if (keyStates->released[0][KEY_2]) {
        return activate_front_item(state->pointer);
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

void draw_front_menu(
    const FrontMenuState* state, const PointerState* pointer, const RenderState* rs, ResourceManager* rm
)
{
    const float title_y = VIRTUAL_HEIGHT * 0.1f;
    const float title_fontsize = 110.0f;
    const float menu_fontsize = 44.0f;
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
        i18n_get(STR_MENU_PLAY), i18n_get(STR_MENU_HOMERUN_CONTEST), i18n_get(STR_MENU_CUP),
        i18n_get(STR_MENU_HELP), i18n_get(STR_MENU_LANGUAGE),        i18n_get(STR_MENU_QUIT),
    };

    for (int i = 0; i < FRONT_ITEM_COUNT; i++) {
        UiButtonStyle style = (state->pointer == i) ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(front_menu_item_rect(i), items[i], menu_fontsize, style, state->pointer == i, 1, pointer);
    }

    const InputProfile* profile = input_profile_get_active();
    if (profile->pad_device[0] == INPUT_DEVICE_TOUCH) {
        draw_text_2d_fit(
            i18n_get(STR_UI_TOUCH_TAP_HINT), center_x, VIRTUAL_HEIGHT * 0.93f, VIRTUAL_WIDTH - 240.0f, hint_fontsize,
            TEXT_ALIGN_CENTER
        );
    } else {
        const KeyBindings* bindings = key_config_get_active();
        const Language lang = i18n_get_language();
        char dir_buf[64];
        char hint[160];
        input_profile_format_directions(profile, bindings, 0, lang, 1, dir_buf, sizeof(dir_buf));
        snprintf(
            hint, sizeof(hint), i18n_get(STR_FRONT_MENU_KEY_HINT_FMT), dir_buf,
            input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_ACTION, lang)
        );
        draw_text_2d_fit(
            hint, center_x, VIRTUAL_HEIGHT * 0.93f, VIRTUAL_WIDTH - 240.0f, hint_fontsize, TEXT_ALIGN_CENTER
        );
    }

    const char* version_label = "v" PNB_VERSION;
    float ver_w = get_text_width_2d(version_label, (unsigned int)strlen(version_label), hint_fontsize);
    draw_text_2d(version_label, VIRTUAL_WIDTH - 40.0f - ver_w, VIRTUAL_HEIGHT * 0.93f, hint_fontsize, TEXT_ALIGN_LEFT);
}
