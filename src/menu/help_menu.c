#include "help_menu.h"
#include <stdio.h>
#include <string.h>
#include "menu_types.h"
#include "display.h"
#include "font.h"
#include "i18n.h"
#include "key_states.h"
#include "render.h"
#include "resource_manager.h"
#include "menu_helpers.h"
#include "text_layout.h"
#include "ui_draw.h"
#include "ui_layout.h"

#define HELP_MAX_WRAP_LINES 64
#define HELP_SCROLL_STEP 126.0f // three lines of body text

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
    case 0:
        return i18n_get(STR_HELP_CONTROLS_BODY);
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

    // Reading screen: Up/Down scroll the page, Left/Right (or the tab keys) turn it, Action 1 reads on.
    const UiNav nav = ui_nav_from_any(keyStates);
    const UiDir dir = ui_nav_dir(&nav);
    if (nav.back) {
        return MENU_STAGE_FRONT;
    } else if (dir == UI_DIR_UP || dir == UI_DIR_DOWN) {
        ui_scroll_pane_step(&state->scroll, vp.h, help_body_content_height(state->page), dir, HELP_SCROLL_STEP);
    } else if (dir == UI_DIR_LEFT || nav.prev_tab) {
        if (state->page > 0) {
            state->page--;
            memset(&state->scroll, 0, sizeof(state->scroll));
        }
    } else if (nav.confirm || dir == UI_DIR_RIGHT || nav.next_tab) {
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
    ui_draw_tab_strip(&tabs, tab_labels, state->page, 26.0f, 0, pointer);

    UiRect card = help_card_rect();
    ui_draw_panel(card);

    const UiRect vp = help_body_viewport();
    const float title_size = 44.0f;
    const float text_size = 28.0f;
    const float line_spacing = 42.0f;

    const char* page_title = (state->page >= 0 && state->page < HELP_PAGE_COUNT) ? tab_labels[state->page] : "";
    draw_text_2d(page_title, vp.x, card.y + 28.0f, title_size, TEXT_ALIGN_LEFT);
    render_draw_rect_2d(vp.x, card.y + 84.0f, vp.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

    float content_h = help_body_content_height(state->page);
    float body_w = (ui_scroll_max_offset(content_h, vp.h) > 0.0f) ? (vp.w - 30.0f) : vp.w;

    render_set_scissor_2d(rs, vp.x, vp.y, vp.w, vp.h);
    float current_y = vp.y - state->scroll.scroll_y;
    draw_text_block_2d(help_page_content(state->page), vp.x, current_y, body_w, text_size, line_spacing);
    render_clear_scissor_2d();

    ui_draw_scrollbar(vp, content_h, 18.0f, &state->scroll, pointer);

    ui_draw_button(help_prev_rect(), i18n_get(STR_UI_PREV), 30.0f, UI_BTN_SUBTLE, 0, state->page > 0, pointer);
    const char* next_label = (state->page + 1 < HELP_PAGE_COUNT) ? i18n_get(STR_UI_NEXT) : i18n_get(STR_MAIN_MENU);
    ui_draw_button(help_next_rect(), next_label, 30.0f, UI_BTN_PRIMARY, 0, 1, pointer);

    char page_num[32];
    snprintf(page_num, sizeof(page_num), i18n_get(STR_HELP_PAGE_NUM_FMT), state->page + 1, HELP_PAGE_COUNT);
    draw_text_2d(page_num, VIRTUAL_WIDTH * 0.5f, 926.0f, 28.0f, TEXT_ALIGN_CENTER);
}
