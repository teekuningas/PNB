#include "batting_order_menu.h"
#include <stdio.h>
#include <string.h>
#include "menu_helpers.h"
#include "ui_draw.h"
#include "render.h"
#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "ui_layout.h"

LineUpLayout batting_order_layout(const UiFrame* ui)
{
    return line_up_layout(ui, 0.0f);
}

static int is_valid_batting_order(const int* order)
{
    if (order == NULL) return 0;
    const int n = ROSTER_SIZE;
    int seen[ROSTER_SIZE] = {0};
    for (int i = 0; i < n; i++) {
        if (order[i] < 0 || order[i] >= n || seen[order[i]]) {
            return 0;
        }
        seen[order[i]] = 1;
    }
    return 1;
}

void enter_batting_order(BattingOrderState* state, int team, const GameSetup* setup, const TeamData* rosters)
{
    const GameSetupTeam* side = &setup->teams[team];
    const TeamData* club = &rosters[side->club];
    state->focus = LINE_UP_FOCUS_CONTINUE; // the order the team brings is ready to play
    state->mark = -1;
    state->scroll = (UiScrollState){0};
    state->team = team;
    state->control = side->control;
    const int use_setup = is_valid_batting_order(side->batting_order);
    for (int i = 0; i < ROSTER_SIZE; i++) {
        state->batting_order[i] = use_setup ? side->batting_order[i] : i;
        utf8_copy_prefix(state->players[i].name, sizeof(state->players[i].name), club->players[i].name, SIZE_MAX);
        state->players[i].speed = club->players[i].speed;
        state->players[i].power = club->players[i].power;
    }
}

void finish_batting_order(const BattingOrderState* state, GameSetup* setup)
{
    memcpy(setup->teams[state->team].batting_order, state->batting_order, sizeof(state->batting_order));
}

// Choosing a row marks it; choosing another row swaps the two, and choosing the marked row again unmarks it.
static void mark_or_swap(BattingOrderState* state, int row)
{
    if (state->mark < 0) {
        state->mark = row;
    } else if (state->mark == row) {
        state->mark = -1;
    } else {
        const int temp = state->batting_order[row];
        state->batting_order[row] = state->batting_order[state->mark];
        state->batting_order[state->mark] = temp;
        state->mark = -1;
    }
}

static ScreenResult batting_order_activate(BattingOrderState* state, int item)
{
    if (item == LINE_UP_FOCUS_CONTINUE) return SCREEN_DONE;
    mark_or_swap(state, item);
    return SCREEN_STAY;
}

// A marked row is the layer Back closes first.
static ScreenResult batting_order_back(BattingOrderState* state)
{
    if (state->mark >= 0) {
        state->mark = -1;
        return SCREEN_STAY;
    }
    return SCREEN_BACK;
}

ScreenResult update_batting_order_menu(
    BattingOrderState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui
)
{
    const LineUpLayout layout = batting_order_layout(ui);
    const UiGrid* rows = &layout.table.rows;
    ui_scroll_pane_update(&state->scroll, rows->viewport, ui_grid_content_height(rows), UI_SCROLLBAR_WIDTH, pointer);
    UiFocusItem items[LINE_UP_FOCUS_COUNT];
    line_up_focus_items(&layout, &state->scroll, state->focus, 1, items);

    const UiNav nav = ui_nav_from_pad(keyStates, state->control);
    if (nav.back) return batting_order_back(state);
    const int chosen = ui_focus_chosen(items, LINE_UP_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return batting_order_activate(state, chosen);
    ui_grid_move_focus(rows, &state->scroll, items, LINE_UP_FOCUS_COUNT, &state->focus, ui_nav_dir(&nav));
    return SCREEN_STAY;
}

void draw_batting_order_menu(
    const BattingOrderState* state, const MatchTeams* teams, const PointerState* pointer, const UiFrame* ui,
    const ScreenGeometry* screen, Language lang, ResourceManager* rm
)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const LineUpLayout layout = batting_order_layout(ui);
    const PlayerTable* table = &layout.table;
    const UiGrid* rows = &table->rows;
    char team_label[128];
    format_team_label(teams, state->team, lang, team_label, sizeof(team_label));
    ui_draw_heading(layout.at.heading, i18n_get(lang, STR_BATTING_ORDER_TITLE), team_label, &ui->metrics);

    ui_draw_panel(table->panel);
    draw_player_table_header(table, &ui->metrics, lang);
    render_set_scissor_2d(screen, table->panel.x, rows->viewport.y - 6.0f, table->panel.w, rows->viewport.h + 12.0f);
    for (int i = 0; i < ROSTER_SIZE; i++) {
        const UiRect row = ui_grid_item(rows, &state->scroll, i);
        const BattingOrderPlayer* player = &state->players[state->batting_order[i]];
        const int shown = ui_grid_shows(rows, &state->scroll, i);
        const UiButtonResult st = ui_button_interact(row, pointer, shown);
        const int light =
            ui_draw_row_bg(row, player->name, state->focus == i, state->mark == i, st.hovered, st.pressed, 0);
        const PlayerRow shown_player = {i, player->name, player->speed, player->power, NULL};
        draw_player_row(table, row, &shown_player, &ui->metrics, light, lang);
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(rows->viewport, ui_grid_content_height(rows), UI_SCROLLBAR_WIDTH, &state->scroll, pointer);

    ui_draw_hint(layout.at.hint, i18n_get(lang, STR_UI_TOUCH_SWAP_HINT), &ui->metrics);
    ui_draw_button(
        layout.at.way_on, i18n_get(lang, STR_CONTINUE), ui_text(&ui->metrics, UI_TEXT_BODY), UI_BTN_PRIMARY,
        state->focus == LINE_UP_FOCUS_CONTINUE, 1, pointer
    );
}
