#include "help_menu.h"
#include <stdio.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "menu_types.h"
#include "i18n.h"
#include "key_states.h"
#include "render.h"
#include "resource_manager.h"
#include "text_layout.h"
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

enum {
    HELP_FOCUS_TABS = 0, // the tab strip: one control, whose choice is the page shown
    HELP_FOCUS_BODY,
    HELP_FOCUS_PREV,
    HELP_FOCUS_NEXT,
    HELP_FOCUS_COUNT
};

static void help_focus_items(const HelpMenuState* state, UiFocusItem items[HELP_FOCUS_COUNT])
{
    const UiTabStripSpec tabs = help_tab_spec();
    const UiRect vp = help_body_viewport();
    items[HELP_FOCUS_TABS] = (UiFocusItem){tabs.bounds, 1};
    // The page takes focus only when it has something to scroll.
    items[HELP_FOCUS_BODY] =
        (UiFocusItem){vp, ui_scroll_max_offset(help_body_content_height(state->page), vp.h) > 0.0f};
    items[HELP_FOCUS_PREV] = (UiFocusItem){help_prev_rect(), state->page > 0};
    items[HELP_FOCUS_NEXT] = (UiFocusItem){help_next_rect(), 1};
}

static void help_show_page(HelpMenuState* state, int page)
{
    if (page < 0 || page >= HELP_PAGE_COUNT || page == state->page) return;
    state->page = page;
    memset(&state->scroll, 0, sizeof(state->scroll));
}

void init_help_menu(HelpMenuState* state)
{
    state->page = 0;
    state->focus = HELP_FOCUS_NEXT; // Action 1 reads on
    memset(&state->scroll, 0, sizeof(state->scroll));
}

// Next on the last page is "Main menu": reading is done.
static ScreenResult help_activate(HelpMenuState* state, int item)
{
    if (item == HELP_FOCUS_PREV) {
        help_show_page(state, state->page - 1);
        if (state->page == 0) state->focus = HELP_FOCUS_NEXT;
    } else if (item == HELP_FOCUS_NEXT) {
        if (state->page + 1 >= HELP_PAGE_COUNT) return SCREEN_DONE;
        help_show_page(state, state->page + 1);
    }
    return SCREEN_STAY;
}

ScreenResult update_help_menu(HelpMenuState* state, const KeyStates* keyStates, const PointerState* pointer)
{
    const UiRect vp = help_body_viewport();
    const float content_h = help_body_content_height(state->page);
    ui_scroll_pane_update(&state->scroll, vp, content_h, 18.0f, pointer);

    UiFocusItem items[HELP_FOCUS_COUNT];
    help_focus_items(state, items);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;

    // A click on a tab is the strip's own: it shows that page.
    const UiTabStripSpec tabs = help_tab_spec();
    const int clicked_tab = ui_tab_strip_update(&tabs, pointer);
    if (clicked_tab >= 0) {
        help_show_page(state, clicked_tab);
        state->focus = HELP_FOCUS_TABS;
        return SCREEN_STAY;
    }

    const int chosen = ui_focus_chosen(items, HELP_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return help_activate(state, chosen);

    const UiDir dir = ui_nav_dir(&nav);
    int page = state->page;
    if (nav.prev_tab || nav.next_tab) {
        // The tab keys turn the page from anywhere on the screen.
        ui_tabs_step(&page, HELP_PAGE_COUNT, nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        help_show_page(state, page);
    } else if (state->focus == HELP_FOCUS_TABS && ui_tabs_step(&page, HELP_PAGE_COUNT, dir)) {
        help_show_page(state, page);
    } else if (state->focus == HELP_FOCUS_BODY &&
               ui_scroll_pane_step(&state->scroll, vp.h, content_h, dir, HELP_SCROLL_STEP)) {
        // The page scrolled; focus leaves it only at its edge.
    } else {
        state->focus = ui_focus_neighbor(items, HELP_FOCUS_COUNT, state->focus, dir);
    }
    return SCREEN_STAY;
}

void draw_help_menu(const HelpMenuState* state, const PointerState* pointer, const RenderState* rs, ResourceManager* rm)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    const char* tab_labels[HELP_PAGE_COUNT] = {
        i18n_get(STR_HELP_CONTROLS_TITLE), i18n_get(STR_HELP_BATTING_TITLE),  i18n_get(STR_HELP_RUNNING_TITLE),
        i18n_get(STR_HELP_PITCHING_TITLE), i18n_get(STR_HELP_FIELDING_TITLE), i18n_get(STR_HELP_ABOUT_TITLE),
    };
    UiTabStripSpec tabs = help_tab_spec();
    const int tab_focused = (state->focus == HELP_FOCUS_TABS);
    ui_draw_tab_strip(&tabs, tab_labels, state->page, 26.0f, tab_focused, pointer);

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
    if (state->focus == HELP_FOCUS_BODY) ui_draw_focus_ring(vp);

    ui_draw_button(
        help_prev_rect(), i18n_get(STR_UI_PREV), 30.0f, UI_BTN_SUBTLE, state->focus == HELP_FOCUS_PREV, state->page > 0,
        pointer
    );
    const char* next_label = (state->page + 1 < HELP_PAGE_COUNT) ? i18n_get(STR_UI_NEXT) : i18n_get(STR_MAIN_MENU);
    ui_draw_button(help_next_rect(), next_label, 30.0f, UI_BTN_PRIMARY, state->focus == HELP_FOCUS_NEXT, 1, pointer);

    char page_num[32];
    snprintf(page_num, sizeof(page_num), i18n_get(STR_HELP_PAGE_NUM_FMT), state->page + 1, HELP_PAGE_COUNT);
    draw_text_2d(page_num, VIRTUAL_WIDTH * 0.5f, 926.0f, 28.0f, TEXT_ALIGN_CENTER);
}
