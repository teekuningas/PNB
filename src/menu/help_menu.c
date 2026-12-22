#include "help_menu.h"
#include <string.h>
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
#define HELP_MOST_WIDTH 1240.0f
#define HELP_PAD 28.0f
#define HELP_LEAST_LINES 6.0f

static void help_tab_labels(Language lang, const char* labels[HELP_PAGE_COUNT])
{
    static const StringId TITLES[HELP_PAGE_COUNT] = {
        STR_HELP_CONTROLS_TITLE, STR_HELP_BATTING_TITLE,  STR_HELP_RUNNING_TITLE,
        STR_HELP_PITCHING_TITLE, STR_HELP_FIELDING_TITLE, STR_HELP_ABOUT_TITLE,
    };
    for (int i = 0; i < HELP_PAGE_COUNT; i++)
        labels[i] = i18n_get(lang, TITLES[i]);
}

static const char* help_page_content(int page, Language lang)
{
    switch (page) {
    case 0:
        return i18n_get(lang, STR_HELP_CONTROLS_BODY);
    case 1:
        return i18n_get(lang, STR_HELP_BATTING_BODY);
    case 2:
        return i18n_get(lang, STR_HELP_RUNNING_BODY);
    case 3:
        return i18n_get(lang, STR_HELP_PITCHING_BODY);
    case 4:
        return i18n_get(lang, STR_HELP_FIELDING_BODY);
    case 5:
        return i18n_get(lang, STR_HELP_ABOUT_BODY);
    default:
        return "";
    }
}

// The text wraps short of the scrollbar's place whether or not the page has one, so it never reflows.
static float help_text_width(UiRect page)
{
    return page.w - UI_SCROLLBAR_WIDTH - UI_GAP;
}

HelpLayout help_layout(int page, const UiFrame* ui, Language lang)
{
    const char* labels[HELP_PAGE_COUNT];
    help_tab_labels(lang, labels);
    const UiTabs tabs = ui_tabs(ui, get_font_atlas(), labels, HELP_PAGE_COUNT);
    const UiTextSize text = ui_text(&ui->metrics, UI_TEXT_BODY);
    const float line_h = 1.25f * text.units;
    const UiScaffoldNeeds needs = {
        .tabs = &tabs,
        .most_w = HELP_MOST_WIDTH,
        .body_h = HELP_LEAST_LINES * line_h + 2.0f * HELP_PAD,
        .dock_rows = 1,
        .beside_w = UI_LESSER_WIDTH,
    };
    HelpLayout layout = {.at = ui_scaffold(ui, &needs), .text = text, .line_h = line_h};
    layout.tabs = ui_tabs_spec(&tabs, &layout.at);
    layout.page = ui_inset(layout.at.body, HELP_PAD);
    TextLine lines[HELP_MAX_WRAP_LINES];
    const int count = text_layout_wrap(
        get_font_atlas(), help_page_content(page, lang), help_text_width(layout.page), layout.text.units, lines,
        HELP_MAX_WRAP_LINES
    );
    layout.content_h = (float)count * layout.line_h;
    layout.prev = layout.at.beside;
    if (layout.prev.w > UI_LESSER_WIDTH) layout.prev.w = UI_LESSER_WIDTH;
    return layout;
}

enum {
    HELP_FOCUS_TABS = 0, // the tab strip: one control, whose choice is the page shown
    HELP_FOCUS_BODY,
    HELP_FOCUS_PREV,
    HELP_FOCUS_NEXT,
    HELP_FOCUS_COUNT
};

static int help_page_scrolls(const HelpLayout* layout)
{
    return ui_scroll_max_offset(layout->content_h, layout->page.h) > 0.0f;
}

static void help_focus_items(const HelpMenuState* state, const HelpLayout* layout, UiFocusItem items[HELP_FOCUS_COUNT])
{
    items[HELP_FOCUS_TABS] = (UiFocusItem){layout->tabs.bounds, 1};
    // The page takes focus only when it has something to scroll.
    items[HELP_FOCUS_BODY] = (UiFocusItem){layout->page, help_page_scrolls(layout)};
    items[HELP_FOCUS_PREV] = (UiFocusItem){layout->prev, state->page > 0};
    items[HELP_FOCUS_NEXT] = (UiFocusItem){layout->at.way_on, 1};
}

static void help_show_page(HelpMenuState* state, int page, const UiFrame* ui, Language lang)
{
    if (page < 0 || page >= HELP_PAGE_COUNT || page == state->page) return;
    state->page = page;
    memset(&state->scroll, 0, sizeof(state->scroll));
    if (state->focus == HELP_FOCUS_PREV && page == 0) state->focus = HELP_FOCUS_NEXT;
    if (state->focus == HELP_FOCUS_BODY) {
        const HelpLayout layout = help_layout(page, ui, lang);
        if (!help_page_scrolls(&layout)) state->focus = HELP_FOCUS_TABS;
    }
}

void init_help_menu(HelpMenuState* state)
{
    memset(state, 0, sizeof(*state));
    state->page = 0;
    state->focus = HELP_FOCUS_NEXT; // Action 1 reads on
}

// Next on the last page is "Main menu": reading is done.
static ScreenResult help_activate(HelpMenuState* state, int item, const UiFrame* ui, Language lang)
{
    if (item == HELP_FOCUS_PREV) {
        help_show_page(state, state->page - 1, ui, lang);
    } else if (item == HELP_FOCUS_NEXT) {
        if (state->page + 1 >= HELP_PAGE_COUNT) return SCREEN_DONE;
        help_show_page(state, state->page + 1, ui, lang);
    }
    return SCREEN_STAY;
}

ScreenResult update_help_menu(
    HelpMenuState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui, Language lang
)
{
    const HelpLayout layout = help_layout(state->page, ui, lang);
    ui_scroll_pane_update(&state->scroll, layout.page, layout.content_h, UI_SCROLLBAR_WIDTH, pointer);
    // A turned phone may leave nothing to scroll: focus never rests on what is not offered.
    if (state->focus == HELP_FOCUS_BODY && !help_page_scrolls(&layout)) state->focus = HELP_FOCUS_NEXT;

    UiFocusItem items[HELP_FOCUS_COUNT];
    help_focus_items(state, &layout, items);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;

    // A click on a tab is the strip's own: it shows that page.
    const int clicked_tab = ui_tab_strip_update(&layout.tabs, pointer);
    if (clicked_tab >= 0) {
        help_show_page(state, clicked_tab, ui, lang);
        state->focus = HELP_FOCUS_TABS;
        return SCREEN_STAY;
    }

    const int chosen = ui_focus_chosen(items, HELP_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return help_activate(state, chosen, ui, lang);

    const UiDir dir = ui_nav_dir(&nav);
    int page = state->page;
    if (nav.prev_tab || nav.next_tab) {
        // The tab keys turn the page from anywhere on the screen.
        ui_tabs_step(&page, HELP_PAGE_COUNT, nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        help_show_page(state, page, ui, lang);
    } else if (state->focus == HELP_FOCUS_TABS &&
               !(layout.at.dock_in_bar && dir == UI_DIR_RIGHT && page + 1 >= HELP_PAGE_COUNT) &&
               ui_tabs_step(&page, HELP_PAGE_COUNT, dir)) {
        help_show_page(state, page, ui, lang);
    } else if (state->focus == HELP_FOCUS_BODY &&
               ui_scroll_pane_step(&state->scroll, layout.page.h, layout.content_h, dir, layout.line_h * 3.0f)) {
        // The page scrolled; focus leaves it only at its edge.
    } else {
        state->focus = ui_focus_neighbor(items, HELP_FOCUS_COUNT, state->focus, dir);
    }
    return SCREEN_STAY;
}

void draw_help_menu(
    const HelpMenuState* state, const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen,
    Language lang, ResourceManager* rm
)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const HelpLayout layout = help_layout(state->page, ui, lang);
    const char* labels[HELP_PAGE_COUNT];
    help_tab_labels(lang, labels);
    ui_draw_tab_strip(
        &layout.tabs, labels, state->page, ui_text(&ui->metrics, UI_TEXT_LABEL), state->focus == HELP_FOCUS_TABS,
        pointer
    );

    const UiRect page = layout.page;
    ui_draw_panel(layout.at.body);
    render_set_scissor_2d(screen, page.x, page.y, page.w, page.h);
    draw_text_block_2d(
        help_page_content(state->page, lang), page.x, page.y - state->scroll.scroll_y, help_text_width(page),
        layout.text, layout.line_h
    );
    render_clear_scissor_2d();
    ui_draw_scrollbar(page, layout.content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);
    if (state->focus == HELP_FOCUS_BODY) ui_draw_focus_ring(page);

    const UiTextSize words = ui_text(&ui->metrics, UI_TEXT_BODY);
    ui_draw_button(
        layout.prev, i18n_get(lang, STR_UI_PREV), words, UI_BTN_SUBTLE, state->focus == HELP_FOCUS_PREV,
        state->page > 0, pointer
    );
    const int last = state->page + 1 >= HELP_PAGE_COUNT;
    ui_draw_button(
        layout.at.way_on, i18n_get(lang, last ? STR_MAIN_MENU : STR_UI_NEXT), words, UI_BTN_PRIMARY,
        state->focus == HELP_FOCUS_NEXT, 1, pointer
    );
}
