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
#define HELP_BODY_SIZE 56.0f
#define HELP_LINE_SPACING 68.0f
#define HELP_SCROLLBAR_WIDTH 24.0f

static UiTabStripSpec help_tab_spec(void)
{
    return (UiTabStripSpec){
        .bounds = {316.0f, 36.0f, 1556.0f, 76.0f},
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

static UiRect help_diag_rect(void)
{
    UiRect card = help_card_rect();
    return (UiRect){card.x + card.w - 406.0f, card.y + 14.0f, 360.0f, 58.0f};
}

static UiRect help_prev_rect(void)
{
    return (UiRect){96.0f, 906.0f, 320.0f, 82.0f};
}

static UiRect help_next_rect(void)
{
    return (UiRect){1504.0f, 906.0f, 320.0f, 82.0f};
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

static float help_body_width(UiRect vp)
{
    return vp.w - HELP_SCROLLBAR_WIDTH - 14.0f;
}

static float help_body_content_height(int page, UiRect vp, Language lang)
{
    TextLine lines[HELP_MAX_WRAP_LINES];
    int count = text_layout_wrap(
        get_font_atlas(), help_page_content(page, lang), help_body_width(vp), HELP_BODY_SIZE, lines, HELP_MAX_WRAP_LINES
    );
    return (float)count * HELP_LINE_SPACING;
}

enum {
    HELP_FOCUS_TABS = 0, // the tab strip: one control, whose choice is the page shown
    HELP_FOCUS_DIAGNOSTICS, // About page only: export a profile-free diagnostics report
    HELP_FOCUS_BODY,
    HELP_FOCUS_PREV,
    HELP_FOCUS_NEXT,
    HELP_FOCUS_COUNT
};

static void
help_focus_items(const HelpMenuState* state, UiRect vp, float content_h, UiFocusItem items[HELP_FOCUS_COUNT])
{
    const UiTabStripSpec tabs = help_tab_spec();
    items[HELP_FOCUS_TABS] = (UiFocusItem){tabs.bounds, 1};
    items[HELP_FOCUS_DIAGNOSTICS] = (UiFocusItem){help_diag_rect(), state->page == HELP_PAGE_COUNT - 1};
    // The page takes focus only when it has something to scroll.
    items[HELP_FOCUS_BODY] = (UiFocusItem){vp, ui_scroll_max_offset(content_h, vp.h) > 0.0f};
    items[HELP_FOCUS_PREV] = (UiFocusItem){help_prev_rect(), state->page > 0};
    items[HELP_FOCUS_NEXT] = (UiFocusItem){help_next_rect(), 1};
}

static void help_show_page(HelpMenuState* state, int page, Language lang)
{
    if (page < 0 || page >= HELP_PAGE_COUNT || page == state->page) return;
    state->page = page;
    memset(&state->scroll, 0, sizeof(state->scroll));
    if (state->focus == HELP_FOCUS_PREV && page == 0) state->focus = HELP_FOCUS_NEXT;
    if (state->focus == HELP_FOCUS_DIAGNOSTICS && page != HELP_PAGE_COUNT - 1) state->focus = HELP_FOCUS_TABS;
    if (state->focus == HELP_FOCUS_BODY) {
        const UiRect vp = help_body_viewport();
        if (help_body_content_height(page, vp, lang) <= vp.h) state->focus = HELP_FOCUS_TABS;
    }
}

void init_help_menu(HelpMenuState* state)
{
    memset(state, 0, sizeof(*state));
    state->page = 0;
    state->focus = HELP_FOCUS_NEXT; // Action 1 reads on
}

int help_menu_take_diagnostics_request(HelpMenuState* state)
{
    if (!state || !state->diag_requested) return 0;
    state->diag_requested = 0;
    return 1;
}

void help_menu_set_diagnostics_result(HelpMenuState* state, int ok, const char* exported_path)
{
    if (!state) return;
    state->diag_status_id = ok ? STR_HELP_DIAGNOSTICS_SAVED_FMT : STR_SAVE_FAILED;
    if (ok && exported_path) {
        size_t len = strlen(exported_path);
        if (len >= sizeof(state->diag_status_arg)) len = sizeof(state->diag_status_arg) - 1u;
        memcpy(state->diag_status_arg, exported_path, len);
        state->diag_status_arg[len] = '\0';
    } else {
        state->diag_status_arg[0] = '\0';
    }
    state->diag_flash = 240;
}

// Next on the last page is "Main menu": reading is done.
static ScreenResult help_activate(HelpMenuState* state, int item, Language lang)
{
    if (item == HELP_FOCUS_DIAGNOSTICS) {
        state->diag_requested = 1;
    } else if (item == HELP_FOCUS_PREV) {
        help_show_page(state, state->page - 1, lang);
    } else if (item == HELP_FOCUS_NEXT) {
        if (state->page + 1 >= HELP_PAGE_COUNT) return SCREEN_DONE;
        help_show_page(state, state->page + 1, lang);
    }
    return SCREEN_STAY;
}

ScreenResult
update_help_menu(HelpMenuState* state, const KeyStates* keyStates, const PointerState* pointer, Language lang)
{
    if (state->diag_flash > 0) state->diag_flash--;
    const UiRect vp = help_body_viewport();
    const float content_h = help_body_content_height(state->page, vp, lang);
    ui_scroll_pane_update(&state->scroll, vp, content_h, HELP_SCROLLBAR_WIDTH, pointer);

    UiFocusItem items[HELP_FOCUS_COUNT];
    help_focus_items(state, vp, content_h, items);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;

    // A click on a tab is the strip's own: it shows that page.
    const UiTabStripSpec tabs = help_tab_spec();
    const int clicked_tab = ui_tab_strip_update(&tabs, pointer);
    if (clicked_tab >= 0) {
        help_show_page(state, clicked_tab, lang);
        state->focus = HELP_FOCUS_TABS;
        return SCREEN_STAY;
    }

    const int chosen = ui_focus_chosen(items, HELP_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return help_activate(state, chosen, lang);

    const UiDir dir = ui_nav_dir(&nav);
    int page = state->page;
    if (nav.prev_tab || nav.next_tab) {
        // The tab keys turn the page from anywhere on the screen.
        ui_tabs_step(&page, HELP_PAGE_COUNT, nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        help_show_page(state, page, lang);
    } else if (state->focus == HELP_FOCUS_TABS && ui_tabs_step(&page, HELP_PAGE_COUNT, dir)) {
        help_show_page(state, page, lang);
    } else if (state->focus == HELP_FOCUS_BODY &&
               ui_scroll_pane_step(&state->scroll, vp.h, content_h, dir, HELP_LINE_SPACING * 3.0f)) {
        // The page scrolled; focus leaves it only at its edge.
    } else {
        state->focus = ui_focus_neighbor(items, HELP_FOCUS_COUNT, state->focus, dir);
    }
    return SCREEN_STAY;
}

void draw_help_menu(
    const HelpMenuState* state, const PointerState* pointer, const ScreenGeometry* screen, Language lang,
    ResourceManager* rm
)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const char* tab_labels[HELP_PAGE_COUNT] = {
        i18n_get(lang, STR_HELP_CONTROLS_TITLE), i18n_get(lang, STR_HELP_BATTING_TITLE),
        i18n_get(lang, STR_HELP_RUNNING_TITLE),  i18n_get(lang, STR_HELP_PITCHING_TITLE),
        i18n_get(lang, STR_HELP_FIELDING_TITLE), i18n_get(lang, STR_HELP_ABOUT_TITLE),
    };
    const UiTextSize label_text = ui_text_unchecked(38.0f);
    const UiTextSize nav_btn_text = ui_text_unchecked(42.0f);
    const UiTextSize diag_text = ui_text_unchecked(26.0f);

    UiTabStripSpec tabs = help_tab_spec();
    const int tab_focused = (state->focus == HELP_FOCUS_TABS);
    ui_draw_tab_strip(&tabs, tab_labels, state->page, label_text, tab_focused, pointer);

    UiRect card = help_card_rect();
    ui_draw_panel(card);

    const UiRect vp = help_body_viewport();
    const char* page_title = (state->page >= 0 && state->page < HELP_PAGE_COUNT) ? tab_labels[state->page] : "";
    draw_text_2d(page_title, vp.x, card.y + 20.0f, ui_text_unchecked(54.0f), TEXT_ALIGN_LEFT);
    if (state->page == HELP_PAGE_COUNT - 1) {
        ui_draw_button(
            help_diag_rect(), i18n_get(lang, STR_HELP_COPY_DIAGNOSTICS), diag_text, UI_BTN_SUBTLE,
            state->focus == HELP_FOCUS_DIAGNOSTICS, 1, pointer
        );
    }
    render_draw_rect_2d(vp.x, card.y + 84.0f, vp.w, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

    float content_h = help_body_content_height(state->page, vp, lang);

    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    float current_y = vp.y - state->scroll.scroll_y;
    draw_text_block_2d(
        help_page_content(state->page, lang), vp.x, current_y, help_body_width(vp), ui_text_unchecked(HELP_BODY_SIZE),
        HELP_LINE_SPACING
    );
    render_clear_scissor_2d();

    ui_draw_scrollbar(vp, content_h, HELP_SCROLLBAR_WIDTH, &state->scroll, pointer);
    if (state->focus == HELP_FOCUS_BODY) ui_draw_focus_ring(vp);

    ui_draw_button(
        help_prev_rect(), i18n_get(lang, STR_UI_PREV), nav_btn_text, UI_BTN_SUBTLE, state->focus == HELP_FOCUS_PREV,
        state->page > 0, pointer
    );
    const char* next_label =
        (state->page + 1 < HELP_PAGE_COUNT) ? i18n_get(lang, STR_UI_NEXT) : i18n_get(lang, STR_MAIN_MENU);
    ui_draw_button(
        help_next_rect(), next_label, nav_btn_text, UI_BTN_PRIMARY, state->focus == HELP_FOCUS_NEXT, 1, pointer
    );

    char page_num[32];
    snprintf(page_num, sizeof(page_num), i18n_get(lang, STR_HELP_PAGE_NUM_FMT), state->page + 1, HELP_PAGE_COUNT);
    draw_text_2d(page_num, VIRTUAL_WIDTH * 0.5f, 925.0f, label_text, TEXT_ALIGN_CENTER);

    if (state->page == HELP_PAGE_COUNT - 1 && state->diag_flash > 0) {
        char msg[256];
        if (state->diag_status_arg[0] != '\0') {
            snprintf(msg, sizeof(msg), i18n_get(lang, state->diag_status_id), state->diag_status_arg);
        } else {
            snprintf(msg, sizeof(msg), "%s", i18n_get(lang, state->diag_status_id));
        }
        draw_text_2d_fit(msg, VIRTUAL_WIDTH * 0.5f, 1004.0f, 1600.0f, diag_text, TEXT_ALIGN_CENTER);
    }
}
