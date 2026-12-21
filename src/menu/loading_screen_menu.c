#include "loading_screen_menu.h"

#include "i18n.h"
#include "menu_helpers.h"
#include "render.h"
#include "resource_manager.h"
#include "ui_draw.h"
#include "ui_metrics.h"

// Render loading screen using 2D pipeline inside the readable safe frame.
void draw_loading_screen(ResourceManager* rm, const UiFrame* ui, const ScreenGeometry* screen, Language lang)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const UiRect safe = ui->safe;
    const UiMetrics* m = &ui->metrics;
    const float center_x = safe.x + safe.w * 0.5f;
    const float max_w = safe.w - 48.0f;

    ui_draw_words_fitted(
        i18n_get(lang, STR_LOADING_TITLE), center_x, safe.y + safe.h * 0.4f, max_w, ui_text(m, UI_TEXT_TITLE), 0.0f,
        0.0f, 0.0f, 1.0f
    );
    ui_draw_words_fitted(
        i18n_get(lang, STR_LOADING_SUBTITLE), center_x, safe.y + safe.h * 0.55f, max_w, ui_text(m, UI_TEXT_HEADING),
        0.0f, 0.0f, 0.0f, 1.0f
    );
    ui_draw_words_fitted(
        i18n_get(lang, STR_LOADING_CREDIT), center_x, safe.y + safe.h * 0.7f, max_w, ui_text(m, UI_TEXT_BODY), 0.0f,
        0.0f, 0.0f, 1.0f
    );
}
