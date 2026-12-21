#include "contest_line_up_menu.h"
#include <stdio.h>
#include <string.h>
#include "menu_helpers.h"
#include "ui_draw.h"
#include "i18n.h"
#include "key_states.h"
#include "team_data.h"
#include "render.h"
#include "ui_layout.h"

// A slot's name beside the player who fills it: "3. Etenijä".
#define CONTEST_ROLE_WIDTH 124.0f

LineUpLayout contest_line_up_layout(const UiFrame* ui)
{
    return line_up_layout(ui, CONTEST_ROLE_WIDTH);
}

// The line-up as two rows of slots, batters then runners, where -1 is a free slot. A player holds at most
// one slot. Picking a player who holds a slot frees it; picking anyone else fills the first free slot,
// batters before runners, so changing one pick is two presses and never disturbs the others.
static int find_player_slot(const ContestLineUpState* state, int pair_count, int player, int* row, int* col)
{
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < pair_count; c++) {
            if (state->choices[r][c] == player) {
                *row = r;
                *col = c;
                return 1;
            }
        }
    }
    return 0;
}

static int free_slot_count(const ContestLineUpState* state, int pair_count)
{
    int free_slots = 0;
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < pair_count; c++) {
            if (state->choices[r][c] < 0) free_slots++;
        }
    }
    return free_slots;
}

static void toggle_player(ContestLineUpState* state, int player, int pair_count)
{
    int row = 0;
    int col = 0;
    if (find_player_slot(state, pair_count, player, &row, &col)) {
        state->choices[row][col] = -1;
        return;
    }
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < pair_count; c++) {
            if (state->choices[r][c] < 0) {
                state->choices[r][c] = player;
                return;
            }
        }
    }
}

// The strongest hitters bat and the fastest of the rest run: the AI's line-up, and the one a human starts
// from, so a contest is one confirm away unless the player wants to change it.
static void suggest_line_up(const TeamData* team, int pair_count, int choices[2][MAX_HOMERUN_PAIRS])
{
    const int total_players = ROSTER_SIZE;
    int used[ROSTER_SIZE] = {0};
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < MAX_HOMERUN_PAIRS; c++)
            choices[r][c] = -1;
    }
    if (team == NULL || team->players == NULL) return;
    for (int r = 0; r < 2; r++) {
        // Ties keep roster order.
        for (int c = 0; c < pair_count; c++) {
            int best = -1;
            for (int p = 0; p < total_players; p++) {
                if (used[p]) continue;
                const int value = (r == 0) ? team->players[p].power : team->players[p].speed;
                const int best_value = (best < 0) ? -1
                                       : (r == 0) ? team->players[best].power
                                                  : team->players[best].speed;
                if (value > best_value) best = p;
            }
            if (best < 0) return;
            choices[r][c] = best;
            used[best] = 1;
        }
    }
}

static int clamped_pair_count(int pairs)
{
    if (pairs < 0) return 0;
    return (pairs > MAX_HOMERUN_PAIRS) ? MAX_HOMERUN_PAIRS : pairs;
}

// A line-up the setup already holds is kept when it fills every slot with distinct players.
static int is_complete_line_up(const int choices[2][MAX_HOMERUN_PAIRS], int pairs)
{
    int used[ROSTER_SIZE] = {0};
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < pairs; c++) {
            const int p = choices[r][c];
            if (p < 0 || p >= ROSTER_SIZE || used[p]) return 0;
            used[p] = 1;
        }
    }
    return pairs > 0;
}

void enter_contest_line_up(ContestLineUpState* state, int team, const GameSetup* setup, const TeamData* rosters)
{
    const GameSetupTeam* side = &setup->teams[team];
    state->team = team;
    state->club = side->club;
    state->control = side->control;
    state->pairs = clamped_pair_count(setup->contest_pairs);
    if (is_complete_line_up(side->contest_line_up, state->pairs)) {
        memcpy(state->choices, side->contest_line_up, sizeof(state->choices));
    } else {
        suggest_line_up(&rosters[side->club], state->pairs, state->choices);
    }
    state->scroll = (UiScrollState){0};
    state->focus = LINE_UP_FOCUS_CONTINUE; // the suggested line-up is ready to play
}

void finish_contest_line_up(const ContestLineUpState* state, GameSetup* setup)
{
    memcpy(setup->teams[state->team].contest_line_up, state->choices, sizeof(state->choices));
}

static ScreenResult contest_activate(ContestLineUpState* state, int item)
{
    if (item == LINE_UP_FOCUS_CONTINUE) return SCREEN_DONE;
    toggle_player(state, item, state->pairs);
    // A finished line-up hands focus to Continue.
    if (free_slot_count(state, state->pairs) == 0) state->focus = LINE_UP_FOCUS_CONTINUE;
    return SCREEN_STAY;
}

// Players keep their jersey numbers from the match; the line-up only says who bats and who runs.
ScreenResult update_contest_line_up_menu(
    ContestLineUpState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui
)
{
    const LineUpLayout layout = contest_line_up_layout(ui);
    const UiGrid* rows = &layout.table.rows;
    ui_scroll_pane_update(&state->scroll, rows->viewport, ui_grid_content_height(rows), UI_SCROLLBAR_WIDTH, pointer);
    // Continue waits for a full line-up.
    UiFocusItem items[LINE_UP_FOCUS_COUNT];
    line_up_focus_items(&layout, &state->scroll, state->focus, free_slot_count(state, state->pairs) == 0, items);

    const UiNav nav = ui_nav_from_pad(keyStates, state->control);
    if (nav.back) return SCREEN_BACK;
    const int chosen = ui_focus_chosen(items, LINE_UP_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return contest_activate(state, chosen);
    ui_grid_move_focus(rows, &state->scroll, items, LINE_UP_FOCUS_COUNT, &state->focus, ui_nav_dir(&nav));
    return SCREEN_STAY;
}

void draw_contest_line_up_menu(
    const ContestLineUpState* state, const MatchTeams* teams, const PointerState* pointer, const UiFrame* ui,
    const ScreenGeometry* screen, Language lang, ResourceManager* rm
)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const LineUpLayout layout = contest_line_up_layout(ui);
    const PlayerTable* table = &layout.table;
    const UiGrid* rows = &table->rows;
    char team_label[96];
    format_team_label(teams, state->team, lang, team_label, sizeof(team_label));
    ui_draw_heading(layout.at.heading, i18n_get(lang, STR_HOMERUN_CONTEST_TITLE), team_label, &ui->metrics);

    ui_draw_panel(table->panel);
    draw_player_table_header(table, &ui->metrics, lang);
    const TeamData* team = &teams->team_data[state->club];
    render_set_scissor_2d(screen, table->panel.x, rows->viewport.y - 6.0f, table->panel.w, rows->viewport.h + 12.0f);
    for (int i = 0; i < ROSTER_SIZE; i++) {
        const UiRect row = ui_grid_item(rows, &state->scroll, i);
        const PlayerData* player = &team->players[i];
        const int shown = ui_grid_shows(rows, &state->scroll, i);
        const UiButtonResult st = ui_button_interact(row, pointer, shown);
        int role = 0;
        int pair = 0;
        const int chosen = find_player_slot(state, state->pairs, i, &role, &pair);
        char role_label[48] = "";
        if (chosen) {
            const char* name = i18n_get(lang, role == 0 ? STR_ROLE_BATTER : STR_ROLE_RUNNER);
            snprintf(role_label, sizeof(role_label), "%d. %s", pair + 1, name);
        }
        const int light = ui_draw_row_bg(row, player->name, state->focus == i, chosen, st.hovered, st.pressed, 0);
        const PlayerRow shown_player = {i, player->name, player->speed, player->power, chosen ? role_label : NULL};
        draw_player_row(table, row, &shown_player, &ui->metrics, light, lang);
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(rows->viewport, ui_grid_content_height(rows), UI_SCROLLBAR_WIDTH, &state->scroll, pointer);

    ui_draw_hint(layout.at.hint, i18n_get(lang, STR_CONTEST_LINE_UP_HINT), &ui->metrics);
    ui_draw_button(
        layout.at.way_on, i18n_get(lang, STR_CONTINUE), ui_text(&ui->metrics, UI_TEXT_BODY), UI_BTN_PRIMARY,
        state->focus == LINE_UP_FOCUS_CONTINUE, free_slot_count(state, state->pairs) == 0, pointer
    );
}
