#include "display.h"
#include "render.h"
#include "i18n.h"
#include "menu_helpers.h"
#include "resource_manager.h"
#include "loading_screen_menu.h"

// Render loading screen using 2D pipeline
void draw_loading_screen(ResourceManager* rm, const ScreenGeometry* screen, Language lang)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const float center_x = VIRTUAL_WIDTH * 0.5f;

    draw_text_2d(
        i18n_get(lang, STR_LOADING_TITLE), center_x, VIRTUAL_HEIGHT * 0.4f, ui_text_unchecked(52.0f), TEXT_ALIGN_CENTER
    );
    draw_text_2d(
        i18n_get(lang, STR_LOADING_SUBTITLE), center_x, VIRTUAL_HEIGHT * 0.55f, ui_text_unchecked(40.0f),
        TEXT_ALIGN_CENTER
    );
    draw_text_2d(
        i18n_get(lang, STR_LOADING_CREDIT), center_x, VIRTUAL_HEIGHT * 0.7f, ui_text_unchecked(28.0f), TEXT_ALIGN_CENTER
    );
}
