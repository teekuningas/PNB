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
#include "settings.h"
#include "ui_layout.h"

// Where everything on the front menu goes on one frame. The four modes stand in a column and the four utilities two to
// a row beneath, at the desktop's sizes raised to the frame's floors. Raised buttons that make the stack too tall for
// the frame fold it into two columns, so a phone keeps its buttons large rather than its stack tall; utilities fill
// their rows, four to a row when their words fit, and every mode is wide enough for the longest mode's words; words
// may shrink to fit, as far as their floor, and words that need more room widen the menu before anything stacks. The
// batter and the catcher flank the menu and step outward when it widens, past the screen's edge if they must, never
// under it.
typedef struct {
    UiRect items[FRONT_ITEM_COUNT];
    UiRect divider;
    UiRect batter;
    UiRect catcher;
    float version_y;
    UiTextSize mode_text;
    UiTextSize utility_text;
    UiTextSize title_text;
    UiTextSize version_text;
} FrontLayout;

#define FRONT_MODE_COUNT 4
#define FRONT_UTILITY_COUNT (FRONT_ITEM_COUNT - FRONT_MODE_COUNT)
#define FRONT_STACK_TOP 286.0f
#define FRONT_MODE_WIDTH 520.0f
#define FRONT_MODE_GAP 14.0f
#define FRONT_UTILITY_GAP 16.0f
// The utilities sit this far below the modes' last gap, with the divider between.
#define FRONT_SECTION_GAP 28.0f
#define FRONT_DIVIDER_ABOVE_UTILITIES 20.0f
// The version line stands this far down the frame, and the stack ends this far above it.
#define FRONT_VERSION_AT 0.93f
#define FRONT_STACK_ABOVE_VERSION 24.0f
// The figures keep this far from the menu.
#define FRONT_FIGURE_CLEARANCE 48.0f
// The menu may widen for its words up to the frame less this on each side.
#define FRONT_SIDE_MARGIN 120.0f

static const char* front_label(Language lang, FrontItem item)
{
    static const StringId LABELS[FRONT_ITEM_COUNT] = {
        STR_MENU_PLAY,     STR_MENU_SEASON, STR_MENU_HOMERUN_CONTEST, STR_MENU_CLUBS,
        STR_MENU_CONTROLS, STR_MENU_HELP,   STR_MENU_LANGUAGE,        STR_MENU_QUIT,
    };
    return i18n_get(lang, LABELS[item]);
}

// The widest of these labels at the smallest their size may shrink to: the room their buttons must leave them.
static float widest_label(const FontAtlas* atlas, Language lang, int first, int count, UiTextSize size)
{
    float widest = 0.0f;
    for (int i = first; i < first + count; i++) {
        const char* label = front_label(lang, (FrontItem)i);
        const float w = font_atlas_measure_width(atlas, label, (unsigned int)strlen(label), size.least);
        if (w > widest) widest = w;
    }
    return widest;
}

static FrontLayout front_layout(const UiFrame* ui, const FontAtlas* atlas, Language lang)
{
    const UiMetrics* m = &ui->metrics;
    FrontLayout layout;
    layout.mode_text = ui_text_size(m, UI_TEXT_BODY, 40.0f);
    layout.utility_text = ui_text_size(m, UI_TEXT_LABEL, 30.0f);
    layout.title_text = ui_text_size(m, UI_TEXT_TITLE, 110.0f);
    layout.version_text = ui_text_size(m, UI_TEXT_CAPTION, 28.0f);
    layout.version_y = ui->rect.y + ui->rect.h * FRONT_VERSION_AT;

    const float mode_h = ui_target_size(m, 66.0f);
    const float utility_h = ui_target_size(m, 60.0f);
    const float mode_needs = widest_label(atlas, lang, 0, FRONT_MODE_COUNT, layout.mode_text) + UI_BUTTON_TEXT_INSET;
    const float utility_needs =
        widest_label(atlas, lang, FRONT_MODE_COUNT, FRONT_UTILITY_COUNT, layout.utility_text) + UI_BUTTON_TEXT_INSET;
    const float mode_w = mode_needs > FRONT_MODE_WIDTH ? mode_needs : FRONT_MODE_WIDTH;
    const float stack_bottom = layout.version_y - FRONT_STACK_ABOVE_VERSION;

    // Words that need room widen the menu before anything stacks; modes and utilities share one width.
    const float widest = (float)VIRTUAL_WIDTH - 2.0f * FRONT_SIDE_MARGIN;
    int columns = 1;
    int utility_columns = 2;
    float width = mode_w;
    for (columns = 1; columns <= 2; columns++) {
        const float modes_w = (float)columns * mode_w + (float)(columns - 1) * FRONT_MODE_GAP;
        // Rows of utilities are full: as many columns as divide them evenly and still hold their words.
        utility_columns = 2 * columns;
        while (utility_columns > 1 &&
               (FRONT_UTILITY_COUNT % utility_columns != 0 ||
                (float)utility_columns * utility_needs + FRONT_UTILITY_GAP * (float)(utility_columns - 1) > widest)) {
            utility_columns--;
        }
        const float utilities_w =
            (float)utility_columns * utility_needs + FRONT_UTILITY_GAP * (float)(utility_columns - 1);
        width = utilities_w > modes_w ? utilities_w : modes_w;
        const float bottom = FRONT_STACK_TOP + ui_grid_height(FRONT_MODE_COUNT, columns, mode_h, FRONT_MODE_GAP) +
                             FRONT_MODE_GAP + FRONT_SECTION_GAP +
                             ui_grid_height(FRONT_UTILITY_COUNT, utility_columns, utility_h, FRONT_UTILITY_GAP);
        if (bottom <= stack_bottom || columns == 2) break;
    }

    const float x = ((float)VIRTUAL_WIDTH - width) * 0.5f;
    const UiRect modes = {x, FRONT_STACK_TOP, width, 0.0f};
    const float utilities_top = FRONT_STACK_TOP + ui_grid_height(FRONT_MODE_COUNT, columns, mode_h, FRONT_MODE_GAP) +
                                FRONT_MODE_GAP + FRONT_SECTION_GAP;
    const UiRect utilities = {x, utilities_top, width, 0.0f};
    for (int i = 0; i < FRONT_MODE_COUNT; i++) {
        layout.items[i] = ui_grid_cell(modes, columns, mode_h, FRONT_MODE_GAP, FRONT_MODE_GAP, i);
    }
    for (int i = 0; i < FRONT_UTILITY_COUNT; i++) {
        layout.items[FRONT_MODE_COUNT + i] =
            ui_grid_cell(utilities, utility_columns, utility_h, FRONT_UTILITY_GAP, FRONT_UTILITY_GAP, i);
    }
    layout.divider = (UiRect){x, utilities_top - FRONT_DIVIDER_ABOVE_UTILITIES, width, 2.0f};

    // The figures as drawn on a desktop, each moved outward only as far as the menu needs.
    const float figure_h = VIRTUAL_HEIGHT * 0.8f;
    const float figure_y = VIRTUAL_HEIGHT - figure_h - (VIRTUAL_HEIGHT * 0.10f);
    layout.batter = (UiRect){VIRTUAL_WIDTH * 0.1f, figure_y, figure_h * 0.5f, figure_h};
    const float catcher_w = figure_h * 0.8f;
    layout.catcher = (UiRect){VIRTUAL_WIDTH * 1.05f - catcher_w, figure_y, catcher_w, figure_h};
    const float batter_limit = x - FRONT_FIGURE_CLEARANCE;
    if (layout.batter.x + layout.batter.w > batter_limit) layout.batter.x = batter_limit - layout.batter.w;
    const float catcher_limit = x + width + FRONT_FIGURE_CLEARANCE;
    if (layout.catcher.x < catcher_limit) layout.catcher.x = catcher_limit;
    return layout;
}

UiRect front_menu_item_rect(const UiFrame* ui, Language lang, FrontItem item)
{
    return front_layout(ui, get_font_atlas(), lang).items[item];
}

static void front_focus_items(const FrontLayout* layout, UiFocusItem items[FRONT_ITEM_COUNT])
{
    for (int i = 0; i < FRONT_ITEM_COUNT; i++) {
        items[i] = (UiFocusItem){layout->items[i], 1};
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

// The language changes in place and persists to device settings; every other item is the router's to open.
static ScreenResult front_activate(int item, Language* lang)
{
    if (item == FRONT_ITEM_LANGUAGE) {
        if (lang) {
            *lang = i18n_next_language(*lang);
            settings_persist_language(*lang);
        }
        return SCREEN_STAY;
    }
    return SCREEN_DONE;
}

ScreenResult update_front_menu(
    FrontMenuState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui, Language* lang
)
{
    const Language cur_lang = lang ? *lang : LANG_FI;
    const FrontLayout layout = front_layout(ui, get_font_atlas(), cur_lang);
    UiFocusItem items[FRONT_ITEM_COUNT];
    front_focus_items(&layout, items);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    const int chosen = ui_focus_chosen(items, FRONT_ITEM_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return front_activate(chosen, lang);
    state->focus = ui_focus_neighbor(items, FRONT_ITEM_COUNT, state->focus, ui_nav_dir(&nav));
    return SCREEN_STAY;
}

void draw_front_menu(
    const FrontMenuState* state, const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen,
    Language lang, ResourceManager* rm
)
{
    const FrontLayout layout = front_layout(ui, get_font_atlas(), lang);
    const float title_y = VIRTUAL_HEIGHT * 0.1f;

    begin_2d_render(screen);
    draw_menu_layout_2d(rm);

    const UiRect batter = layout.batter;
    const UiRect catcher = layout.catcher;
    draw_texture_2d(
        resource_manager_get_texture(rm, "data/textures/batter.png"), batter.x, batter.y, batter.w, batter.h
    );
    draw_texture_2d(
        resource_manager_get_texture(rm, "data/textures/catcher.png"), catcher.x, catcher.y, catcher.w, catcher.h
    );

    const float center_x = VIRTUAL_WIDTH / 2.0f;
    draw_text_2d(i18n_get(lang, STR_GAME_TITLE), center_x, title_y, layout.title_text, TEXT_ALIGN_CENTER);

    // Subtle divider between primary game modes and utility actions.
    const UiRect divider = layout.divider;
    render_draw_rect_2d(divider.x, divider.y, divider.w, divider.h, 0.08f, 0.12f, 0.05f, 0.22f);

    for (int i = 0; i < FRONT_ITEM_COUNT; i++) {
        const int mode = i < FRONT_MODE_COUNT;
        UiButtonStyle style = (state->focus == i) ? UI_BTN_PRIMARY : (mode ? UI_BTN_NORMAL : UI_BTN_SUBTLE);
        ui_draw_button(
            layout.items[i], front_label(lang, (FrontItem)i), mode ? layout.mode_text : layout.utility_text, style,
            state->focus == i, 1, pointer
        );
    }

    const char* version_label = "v" PNB_VERSION;
    float ver_w = get_text_width_2d(version_label, (unsigned int)strlen(version_label), layout.version_text);
    draw_text_2d(version_label, VIRTUAL_WIDTH - 40.0f - ver_w, layout.version_y, layout.version_text, TEXT_ALIGN_LEFT);
}
