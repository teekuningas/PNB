#include "front_menu.h"
#include <string.h>
#include "font.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "version.h"
#include "render.h"
#include "i18n.h"
#include "log.h"
#include "key_states.h"
#include "menu_types.h"
#include "resource_manager.h"
#include "settings.h"
#include "ui_layout.h"

// Where everything on the front menu goes on one frame. The four modes stand in a column and the four utilities two to
// a row beneath. A stack too tall for the frame folds into two columns, so a phone held sideways keeps its buttons
// large rather than its stack tall; utilities fill their rows, four to a row when their words fit, and every mode is
// wide enough for the longest mode's words; words that need more room widen the menu before anything stacks. The batter
// and the catcher flank the menu, stepping outward when it widens, past the screen's edge if they must, never under it;
// where there is no room beside it but there is beneath it, they stand there. On a frame too low for even the folded
// stack (a phone held sideways in a browser's bars), the title and the stack rise toward the top first; if the stack
// still reaches the version line, the version steps beneath the stack, or, with no room there, beside the title.
typedef struct {
    UiRect items[FRONT_ITEM_COUNT];
    UiRect divider;
    UiRect batter;
    UiRect catcher;
    UiRect version;
    float title_y;
    float version_y;
    UiTextSize mode_text;
    UiTextSize utility_text;
    UiTextSize title_text;
    UiTextSize version_text;
} FrontLayout;

#define FRONT_MODE_COUNT 4
#define FRONT_UTILITY_COUNT (FRONT_ITEM_COUNT - FRONT_MODE_COUNT)
// The title and the figures stand a tenth of the way down; the title is a tenth of the frame tall, and the stack begins
// this share of the title beneath it.
#define FRONT_TOP_AT 0.1f
#define FRONT_TITLE_SIZE 110.0f
#define FRONT_TITLE_LEAST 56.0f
#define FRONT_BENEATH_TITLE (68.0f / 110.0f)
#define FRONT_MODE_WIDTH 520.0f
#define FRONT_MODE_GAP 14.0f
#define FRONT_UTILITY_GAP 16.0f
// The utilities sit this far below the modes' last gap, with the divider between.
#define FRONT_SECTION_GAP 28.0f
#define FRONT_DIVIDER_ABOVE_UTILITIES 20.0f
// The version line stands this far down the frame, and the stack ends this far above it.
#define FRONT_VERSION_AT 0.93f
#define FRONT_STACK_ABOVE_VERSION 24.0f
// Risen on a low frame, the title keeps half a margin from the top and this much above the stack; a version line that
// cannot stand at its place keeps this much beneath the stack and above the frame's bottom.
#define FRONT_TITLE_ABOVE_STACK_LEAST 16.0f
#define FRONT_VERSION_BENEATH_STACK 8.0f
#define FRONT_VERSION_ABOVE_EDGE 4.0f
// The menu keeps this far from the frame's sides, and the figures this far from the menu.
#define FRONT_SIDE_MARGIN 24.0f
#define FRONT_FIGURE_CLEARANCE 48.0f
// Figures as tall as this share of the frame, or of its width where that is less, the batter half as wide and the
// catcher four fifths; beside a menu that leaves them less than this, they move beneath it if there is this much room
// there.
#define FRONT_FIGURE_AT 0.8f
#define FRONT_FIGURE_OF_WIDTH 0.45f
#define FRONT_BESIDE_LEAST 300.0f
#define FRONT_BENEATH_LEAST 240.0f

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

static float held_between(float v, float least, float most)
{
    return v < least ? least : (v > most ? most : v);
}

static void place_figures(FrontLayout* layout, UiRect safe, UiRect menu)
{
    const float cx = safe.x + 0.5f * safe.w;
    const float beside = 0.5f * (safe.w - menu.w) - FRONT_FIGURE_CLEARANCE;
    const float beneath_top = menu.y + menu.h + FRONT_STACK_ABOVE_VERSION;
    const float beneath = layout->version_y - beneath_top;
    if (beside < FRONT_BESIDE_LEAST && beneath >= FRONT_BENEATH_LEAST) {
        // Side by side, as tall as the room is or as their widths together allow.
        const float h = held_between(safe.w * 0.95f / 1.3f, 0.0f, beneath);
        const float x = cx - 0.65f * h;
        const float y = beneath_top + 0.5f * (beneath - h);
        layout->batter = (UiRect){x, y, 0.5f * h, h};
        layout->catcher = (UiRect){x + 0.5f * h, y, 0.8f * h, h};
        return;
    }
    if (beside < 180.0f) {
        layout->batter = (UiRect){0};
        layout->catcher = (UiRect){0};
        return;
    }
    const float h = held_between(safe.h * FRONT_FIGURE_AT, 0.0f, safe.w * FRONT_FIGURE_OF_WIDTH);
    const float y = safe.y + safe.h * FRONT_TOP_AT;
    const float scale = h / 864.0f; // of the 1080p design, where the batter stands 768 left of the middle
    layout->batter = (UiRect){cx - 768.0f * scale, y, 0.5f * h, h};
    layout->catcher = (UiRect){cx + 364.8f * scale, y, 0.8f * h, h};
    const float batter_limit = menu.x - FRONT_FIGURE_CLEARANCE;
    if (layout->batter.x + layout->batter.w > batter_limit) layout->batter.x = batter_limit - layout->batter.w;
    const float catcher_limit = menu.x + menu.w + FRONT_FIGURE_CLEARANCE;
    if (layout->catcher.x < catcher_limit) layout->catcher.x = catcher_limit;
}

static FrontLayout front_layout(const UiFrame* ui, const FontAtlas* atlas, Language lang)
{
    const UiMetrics* m = &ui->metrics;
    const UiRect safe = ui->safe;
    FrontLayout layout;
    layout.mode_text = ui_text_size(m, UI_TEXT_BODY, 40.0f);
    layout.utility_text = ui_text_size(m, UI_TEXT_LABEL, 30.0f);
    layout.title_text = ui_text_size(
        m, UI_TEXT_TITLE, held_between(safe.h * FRONT_TITLE_SIZE / 1080.0f, FRONT_TITLE_LEAST, FRONT_TITLE_SIZE)
    );
    layout.version_text = ui_text_size(m, UI_TEXT_CAPTION, 28.0f);
    layout.title_y = safe.y + safe.h * FRONT_TOP_AT;
    layout.version_y = safe.y + safe.h * FRONT_VERSION_AT;

    const float mode_h = ui_target_size(m, 66.0f);
    const float utility_h = ui_target_size(m, 60.0f);
    const float mode_needs = widest_label(atlas, lang, 0, FRONT_MODE_COUNT, layout.mode_text) + UI_BUTTON_TEXT_INSET;
    const float utility_needs =
        widest_label(atlas, lang, FRONT_MODE_COUNT, FRONT_UTILITY_COUNT, layout.utility_text) + UI_BUTTON_TEXT_INSET;
    const float widest = safe.w - 2.0f * FRONT_SIDE_MARGIN;
    const float mode_w = held_between(FRONT_MODE_WIDTH, mode_needs, widest);
    float stack_top = layout.title_y + layout.title_text.units * (1.0f + FRONT_BENEATH_TITLE);
    const float stack_bottom = layout.version_y - FRONT_STACK_ABOVE_VERSION;

    // Words that need room widen the menu before anything stacks; modes and utilities share one width.
    const int most_columns = 2.0f * mode_needs + FRONT_MODE_GAP <= widest ? 2 : 1;
    int columns = 1;
    int utility_columns = 2;
    float width = mode_w;
    float bottom = stack_top;
    for (columns = 1; columns <= most_columns; columns++) {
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
        width = held_between(utilities_w > modes_w ? utilities_w : modes_w, 0.0f, widest);
        bottom = stack_top + ui_grid_height(FRONT_MODE_COUNT, columns, mode_h, FRONT_MODE_GAP) + FRONT_MODE_GAP +
                 FRONT_SECTION_GAP + ui_grid_height(FRONT_UTILITY_COUNT, utility_columns, utility_h, FRONT_UTILITY_GAP);
        if (bottom <= stack_bottom || columns == most_columns) break;
    }

    // Too low even folded: the stack rises by what it overruns, as far as the title can rise above it. Every frame the
    // stack fits keeps its places.
    const float margin = ui_margin(ui);
    if (bottom > stack_bottom) {
        const float stack_h = bottom - stack_top;
        const float highest_title = safe.y + 0.5f * margin;
        const float highest_stack = highest_title + layout.title_text.units + FRONT_TITLE_ABOVE_STACK_LEAST;
        float risen = stack_top - (bottom - stack_bottom);
        if (risen < highest_stack) risen = highest_stack;
        if (risen < stack_top) stack_top = risen;
        // The stack never stands above highest_stack, so the title rising with it never passes highest_title.
        const float title_beneath = stack_top - layout.title_text.units - FRONT_TITLE_ABOVE_STACK_LEAST;
        if (title_beneath < layout.title_y) layout.title_y = title_beneath;
        bottom = stack_top + stack_h;
    }

    const float x = safe.x + (safe.w - width) * 0.5f;
    const UiRect modes = {x, stack_top, width, 0.0f};
    const float utilities_top = stack_top + ui_grid_height(FRONT_MODE_COUNT, columns, mode_h, FRONT_MODE_GAP) +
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

    // The version stands at the bottom right; where the stack still reaches it, beneath the stack if there is room,
    // else at the left, level with the title.
    const char* version_label = "v" PNB_VERSION;
    const float max_ver_w = safe.w - 2.0f * margin;
    float ver_w =
        font_atlas_measure_width(atlas, version_label, (unsigned int)strlen(version_label), layout.version_text.units);
    if (ver_w > max_ver_w) ver_w = max_ver_w;
    const float ver_h = layout.version_text.units;
    float ver_x = safe.x + safe.w - margin - ver_w;
    float ver_y = layout.version_y;
    if (bottom + FRONT_VERSION_BENEATH_STACK > ver_y) {
        if (bottom + FRONT_VERSION_BENEATH_STACK + ver_h <= safe.y + safe.h - FRONT_VERSION_ABOVE_EDGE) {
            ver_y = bottom + FRONT_VERSION_BENEATH_STACK;
        } else {
            ver_x = safe.x + margin;
            ver_y = layout.title_y + 0.5f * (layout.title_text.units - ver_h);
        }
    }
    layout.version = (UiRect){ver_x, ver_y, ver_w, ver_h};
    layout.version_y = ver_y;

    place_figures(&layout, safe, (UiRect){x, stack_top, width, bottom - stack_top});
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
            if (settings_persist_language(*lang) == WRITE_FAILED) {
                pnb_log(LOG_WARN, "Failed to persist language setting");
            }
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

    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const UiRect batter = layout.batter;
    const UiRect catcher = layout.catcher;
    if (batter.w > 0.0f && batter.h > 0.0f) {
        draw_texture_2d(
            resource_manager_get_texture(rm, "data/textures/batter.png"), batter.x, batter.y, batter.w, batter.h
        );
    }
    if (catcher.w > 0.0f && catcher.h > 0.0f) {
        draw_texture_2d(
            resource_manager_get_texture(rm, "data/textures/catcher.png"), catcher.x, catcher.y, catcher.w, catcher.h
        );
    }

    ui_draw_words_fitted(
        i18n_get(lang, STR_GAME_TITLE), ui->safe.x + 0.5f * ui->safe.w, layout.title_y + 0.5f * layout.title_text.units,
        ui->safe.w - 2.0f * FRONT_SIDE_MARGIN, layout.title_text, 0.0f, 0.0f, 0.0f, 1.0f
    );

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
    const UiRect ver = layout.version;
    ui_draw_words_fitted(
        version_label, ver.x + 0.5f * ver.w, ver.y + 0.5f * ver.h, ver.w + 1.0f, layout.version_text, 0.0f, 0.0f, 0.0f,
        1.0f
    );
}
