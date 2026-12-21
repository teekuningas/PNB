#include "season_entry_menu.h"

#include "ui_draw.h"
#include "i18n.h"
#include "ui_layout.h"

#define ENTRY_WIDTH 520.0f
#define ENTRY_GAP 18.0f

SeasonEntryLayout season_entry_layout(const Season* season, const UiFrame* ui)
{
    const UiScaffoldNeeds needs = {.most_w = ENTRY_WIDTH};
    SeasonEntryLayout layout = {.at = ui_scaffold(ui, &needs)};
    const float h = ui_control_height(&ui->metrics);
    const int first = season == NULL ? SEASON_ENTRY_NEW : SEASON_ENTRY_CONTINUE;
    const UiRect column = ui_rest(layout.at.body, ui_grid_height(SEASON_ENTRY_COUNT - first, 1, h, ENTRY_GAP));
    for (int i = first; i < SEASON_ENTRY_COUNT; i++)
        layout.item[i] = ui_grid_cell(column, 1, h, 0.0f, ENTRY_GAP, i - first);
    return layout;
}

static void entry_focus_items(const SeasonEntryLayout* layout, UiFocusItem items[SEASON_ENTRY_COUNT])
{
    for (int i = 0; i < SEASON_ENTRY_COUNT; i++) {
        items[i] = (UiFocusItem){layout->item[i], layout->item[i].w > 0.0f};
    }
}

void enter_season_entry(SeasonEntryState* state, const Season* season)
{
    state->focus = (season != NULL) ? SEASON_ENTRY_CONTINUE : SEASON_ENTRY_NEW;
}

ScreenResult update_season_entry(
    SeasonEntryState* state, const Season* season, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui
)
{
    if (state->focus == SEASON_ENTRY_CONTINUE && season == NULL) state->focus = SEASON_ENTRY_NEW;
    UiFocusItem items[SEASON_ENTRY_COUNT];
    const SeasonEntryLayout layout = season_entry_layout(season, ui);
    entry_focus_items(&layout, items);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    if (ui_focus_chosen(items, SEASON_ENTRY_COUNT, pointer, &nav, &state->focus) >= 0) return SCREEN_DONE;
    state->focus = ui_focus_neighbor(items, SEASON_ENTRY_COUNT, state->focus, ui_nav_dir(&nav));
    return SCREEN_STAY;
}

void draw_season_entry(
    const SeasonEntryState* state, const Season* season, const PointerState* pointer, const UiFrame* ui, Language lang
)
{
    static const StringId LABELS[SEASON_ENTRY_COUNT] = {
        [SEASON_ENTRY_CONTINUE] = STR_SEASON_RESUME,
        [SEASON_ENTRY_NEW] = STR_SEASON_NEW,
        [SEASON_ENTRY_LOAD] = STR_SEASON_LOAD,
        [SEASON_ENTRY_CHAMPIONS] = STR_SEASON_CHAMPIONS,
    };
    const SeasonEntryLayout layout = season_entry_layout(season, ui);
    ui_draw_heading(layout.at.heading, i18n_get(lang, STR_SEASON_TITLE), NULL, &ui->metrics);
    for (int i = 0; i < SEASON_ENTRY_COUNT; i++) {
        if (layout.item[i].w <= 0.0f) continue;
        const int focused = state->focus == i;
        ui_draw_button(
            layout.item[i], i18n_get(lang, LABELS[i]), ui_text(&ui->metrics, UI_TEXT_BODY),
            focused ? UI_BTN_PRIMARY : UI_BTN_NORMAL, focused, 1, pointer
        );
    }
}
