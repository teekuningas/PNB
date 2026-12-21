#include "front_menu.h"
#include <string.h>
#include "display.h"
#include "font.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "version.h"
#include "render.h"
#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "resource_manager.h"
#include "ui_layout.h"

static UiRect front_menu_item_rect(int index)
{
    const float hero_w = 520.0f;
    const float hero_h = 66.0f;
    const float hero_gap = 14.0f;
    const float hero_x = ((float)VIRTUAL_WIDTH - hero_w) * 0.5f;
    const float hero_y0 = 286.0f;

    if (index < 4) {
        return (UiRect){hero_x, hero_y0 + (float)index * (hero_h + hero_gap), hero_w, hero_h};
    }

    // Compact 2x2 utility grid aligned directly beneath the primary mode stack.
    const int util = index - 4;
    const int row = util / 2;
    const int col = util % 2;
    const float util_gap = 16.0f;
    const float util_w = (hero_w - util_gap) * 0.5f;
    const float util_h = 60.0f;
    const float util_y0 = hero_y0 + 4.0f * (hero_h + hero_gap) + 28.0f;
    return (UiRect){hero_x + (float)col * (util_w + util_gap), util_y0 + (float)row * (util_h + util_gap), util_w,
                    util_h};
}

static void front_focus_items(UiFocusItem items[FRONT_ITEM_COUNT])
{
    for (int i = 0; i < FRONT_ITEM_COUNT; i++) {
        items[i] = (UiFocusItem){front_menu_item_rect(i), 1};
    }
}

void init_front_menu_state(FrontMenuState* state)
{
    state->focus = FRONT_ITEM_PLAY;
}

FrontItem front_menu_chosen(const FrontMenuState* state)
{
    return (FrontItem)state->focus;
}

// The language changes in place; every other item is the router's to open.
static ScreenResult front_activate(int item)
{
    if (item == FRONT_ITEM_LANGUAGE) {
        i18n_toggle_language();
        return SCREEN_STAY;
    }
    return SCREEN_DONE;
}

ScreenResult update_front_menu(FrontMenuState* state, const KeyStates* keyStates, const PointerState* pointer)
{
    UiFocusItem items[FRONT_ITEM_COUNT];
    front_focus_items(items);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    const int chosen = ui_focus_chosen(items, FRONT_ITEM_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return front_activate(chosen);
    state->focus = ui_focus_neighbor(items, FRONT_ITEM_COUNT, state->focus, ui_nav_dir(&nav));
    return SCREEN_STAY;
}

void draw_front_menu(
    const FrontMenuState* state, const PointerState* pointer, const ScreenGeometry* screen, ResourceManager* rm
)
{
    const float title_y = VIRTUAL_HEIGHT * 0.1f;
    const float title_fontsize = 110.0f;
    const float hint_fontsize = 28.0f;

    begin_2d_render(screen);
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
        i18n_get(STR_MENU_PLAY),     i18n_get(STR_MENU_SEASON),   i18n_get(STR_MENU_HOMERUN_CONTEST),
        i18n_get(STR_MENU_CLUBS),    i18n_get(STR_MENU_CONTROLS), i18n_get(STR_MENU_HELP),
        i18n_get(STR_MENU_LANGUAGE), i18n_get(STR_MENU_QUIT),
    };

    // Subtle divider between primary game modes and utility actions.
    render_draw_rect_2d(((float)VIRTUAL_WIDTH - 520.0f) * 0.5f, 614.0f, 520.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.22f);

    for (int i = 0; i < FRONT_ITEM_COUNT; i++) {
        UiButtonStyle style = (state->focus == i) ? UI_BTN_PRIMARY : ((i < 4) ? UI_BTN_NORMAL : UI_BTN_SUBTLE);
        float fsize = (i < 4) ? 40.0f : 30.0f;
        ui_draw_button(front_menu_item_rect(i), items[i], fsize, style, state->focus == i, 1, pointer);
    }

    const char* version_label = "v" PNB_VERSION;
    float ver_w = get_text_width_2d(version_label, (unsigned int)strlen(version_label), hint_fontsize);
    draw_text_2d(version_label, VIRTUAL_WIDTH - 40.0f - ver_w, VIRTUAL_HEIGHT * 0.93f, hint_fontsize, TEXT_ALIGN_LEFT);
}
