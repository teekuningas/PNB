#include "season_entry_menu.h"

#include "display.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "i18n.h"
#include "ui_layout.h"

static UiRect entry_btn_rect(int idx)
{
    const float w = 520.0f;
    const float h = 76.0f;
    return (UiRect){((float)VIRTUAL_WIDTH - w) * 0.5f, 360.0f + (float)idx * 98.0f, w, h};
}

// Continue shows only while a season is under way; the buttons below it close up when it is absent.
static UiRect entry_item_rect(int item, const Season* season)
{
    if (season == NULL) return (item == SEASON_ENTRY_CONTINUE) ? (UiRect){0} : entry_btn_rect(item - 1);
    return entry_btn_rect(item);
}

static void entry_focus_items(const Season* season, UiFocusItem items[SEASON_ENTRY_COUNT])
{
    for (int i = 0; i < SEASON_ENTRY_COUNT; i++) {
        items[i] = (UiFocusItem){entry_item_rect(i, season), i != SEASON_ENTRY_CONTINUE || season != NULL};
    }
}

void enter_season_entry(SeasonEntryState* state, const Season* season)
{
    state->focus = (season != NULL) ? SEASON_ENTRY_CONTINUE : SEASON_ENTRY_NEW;
}

ScreenResult update_season_entry(
    SeasonEntryState* state, const Season* season, const KeyStates* keyStates, const PointerState* pointer
)
{
    if (state->focus == SEASON_ENTRY_CONTINUE && season == NULL) state->focus = SEASON_ENTRY_NEW;
    UiFocusItem items[SEASON_ENTRY_COUNT];
    entry_focus_items(season, items);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    if (ui_focus_chosen(items, SEASON_ENTRY_COUNT, pointer, &nav, &state->focus) >= 0) return SCREEN_DONE;
    state->focus = ui_focus_neighbor(items, SEASON_ENTRY_COUNT, state->focus, ui_nav_dir(&nav));
    return SCREEN_STAY;
}

void draw_season_entry(const SeasonEntryState* state, const Season* season, const PointerState* pointer, Language lang)
{
    draw_text_2d(
        i18n_get(lang, STR_SEASON_TITLE), VIRTUAL_WIDTH * 0.5f, 110.0f, ui_text_unchecked(84.0f), TEXT_ALIGN_CENTER
    );

    const char* labels[SEASON_ENTRY_COUNT] = {
        i18n_get(lang, STR_SEASON_RESUME),
        i18n_get(lang, STR_SEASON_NEW),
        i18n_get(lang, STR_SEASON_LOAD),
        i18n_get(lang, STR_SEASON_CHAMPIONS),
    };
    for (int i = 0; i < SEASON_ENTRY_COUNT; i++) {
        if (i == SEASON_ENTRY_CONTINUE && season == NULL) continue;
        UiButtonStyle style = (state->focus == i) ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(
            entry_item_rect(i, season), labels[i], ui_text_unchecked(40.0f), style, state->focus == i, 1, pointer
        );
    }
}
