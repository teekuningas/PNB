#include "contest_line_up_menu.h"
#include <stdio.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "i18n.h"
#include "key_states.h"
#include "team_data.h"
#include "render.h"
#include "ui_layout.h"

static UiRect contest_panel_rect(void)
{
    return (UiRect){140.0f, 198.0f, 1640.0f, 622.0f};
}

static UiRect contest_row_rect(int index)
{
    return (UiRect){164.0f, 260.0f + (float)index * 45.0f, 1592.0f, 41.0f};
}

static UiRect contest_continue_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 440.0f) * 0.5f, 842.0f, 440.0f, 68.0f};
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
    const int total_players = PLAYERS_IN_TEAM + JOKER_COUNT;
    int used[PLAYERS_IN_TEAM + JOKER_COUNT] = {0};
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
    int used[PLAYERS_IN_TEAM + JOKER_COUNT] = {0};
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < pairs; c++) {
            const int p = choices[r][c];
            if (p < 0 || p >= PLAYERS_IN_TEAM + JOKER_COUNT || used[p]) return 0;
            used[p] = 1;
        }
    }
    return pairs > 0;
}

static UiRect contest_item_rect(int item)
{
    return (item == CONTEST_LINE_UP_FOCUS_CONTINUE) ? contest_continue_rect() : contest_row_rect(item);
}

static void contest_focus_items(const ContestLineUpState* state, UiFocusItem items[CONTEST_LINE_UP_FOCUS_COUNT])
{
    for (int i = 0; i < CONTEST_LINE_UP_FOCUS_COUNT; i++) {
        items[i] = (UiFocusItem){contest_item_rect(i), 1};
    }
    // Continue waits for a full line-up.
    items[CONTEST_LINE_UP_FOCUS_CONTINUE].enabled = (free_slot_count(state, state->pairs) == 0);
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
    state->focus = CONTEST_LINE_UP_FOCUS_CONTINUE; // the suggested line-up is ready to play
}

void finish_contest_line_up(const ContestLineUpState* state, GameSetup* setup)
{
    memcpy(setup->teams[state->team].contest_line_up, state->choices, sizeof(state->choices));
}

static ScreenResult contest_activate(ContestLineUpState* state, int item)
{
    if (item == CONTEST_LINE_UP_FOCUS_CONTINUE) return SCREEN_DONE;
    toggle_player(state, item, state->pairs);
    // A finished line-up hands focus to Continue.
    if (free_slot_count(state, state->pairs) == 0) state->focus = CONTEST_LINE_UP_FOCUS_CONTINUE;
    return SCREEN_STAY;
}

// Players keep their jersey numbers from the match; the line-up only says who bats and who runs.
ScreenResult
update_contest_line_up_menu(ContestLineUpState* state, const KeyStates* keyStates, const PointerState* pointer)
{
    UiFocusItem items[CONTEST_LINE_UP_FOCUS_COUNT];
    contest_focus_items(state, items);

    const UiNav nav = ui_nav_from_pad(keyStates, state->control);
    if (nav.back) return SCREEN_BACK;
    const int chosen = ui_focus_chosen(items, CONTEST_LINE_UP_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return contest_activate(state, chosen);
    state->focus = ui_focus_neighbor(items, CONTEST_LINE_UP_FOCUS_COUNT, state->focus, ui_nav_dir(&nav));
    return SCREEN_STAY;
}

void draw_contest_line_up_menu(
    const ContestLineUpState* state, const MatchTeams* teams, const PointerState* pointer, const ScreenGeometry* screen,
    Language lang, ResourceManager* rm
)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = 44.0f;
    const float subtitle_y = 128.0f;
    const float headers_y = 216.0f;

    const float title_size = 64.0f;
    const float subtitle_size = 44.0f;
    const float header_size = 30.0f;
    const float text_size = 31.0f;

    const float col_number_x = 192.0f;
    const float col_name_x = 266.0f;
    const float col_speed_x = 800.0f;
    const float col_power_x = 1060.0f;
    const float col_choice_x = 1330.0f;
    const float name_max_width = (col_speed_x - 32.0f) - col_name_x;

    draw_text_2d(
        i18n_get(lang, STR_HOMERUN_CONTEST_TITLE), center_x, title_y, ui_text_unchecked(title_size), TEXT_ALIGN_CENTER
    );
    char team_label[96];
    format_team_label(teams, state->team, lang, team_label, sizeof(team_label));
    draw_text_2d_fit(
        team_label, center_x, subtitle_y, VIRTUAL_WIDTH - 360.0f, ui_text_unchecked(subtitle_size), TEXT_ALIGN_CENTER
    );
    const TeamData* team = &teams->team_data[state->club];

    ui_draw_panel(contest_panel_rect());

    draw_text_2d(i18n_get(lang, STR_COL_NAME), col_name_x, headers_y, ui_text_unchecked(header_size), TEXT_ALIGN_LEFT);
    draw_text_2d(
        i18n_get(lang, STR_COL_SPEED), col_speed_x, headers_y, ui_text_unchecked(header_size), TEXT_ALIGN_LEFT
    );
    draw_text_2d(
        i18n_get(lang, STR_COL_POWER), col_power_x, headers_y, ui_text_unchecked(header_size), TEXT_ALIGN_LEFT
    );
    draw_text_2d(
        i18n_get(lang, STR_COL_ROLE), col_choice_x, headers_y, ui_text_unchecked(header_size), TEXT_ALIGN_LEFT
    );

    int total_players = PLAYERS_IN_TEAM + JOKER_COUNT;
    for (int i = 0; i < total_players; i++) {
        UiRect row = contest_row_rect(i);
        UiButtonResult st = ui_button_interact(row, pointer, 1);

        int assigned_role = -1;
        int assigned_idx = -1;
        for (int r = 0; r < 2; r++) {
            for (int c = 0; c < state->pairs; c++) {
                if (state->choices[r][c] == i) {
                    assigned_role = r;
                    assigned_idx = c;
                }
            }
        }

        int light = ui_draw_row_bg(row, state->focus == i, assigned_role >= 0, st.hovered, st.pressed, 0);
        float tr = light ? 0.95f : 0.0f;
        float tg = light ? 0.99f : 0.0f;
        float tb = light ? 0.86f : 0.0f;
        float row_text_y = row.y + (row.h - text_size) * 0.5f;

        char num_str[8];
        if (i < PLAYERS_IN_TEAM) {
            snprintf(num_str, sizeof(num_str), "%d.", i + 1);
        } else {
            snprintf(num_str, sizeof(num_str), "%s", i18n_get(lang, STR_JOKER_SHORT));
        }
        print_text_2d_rgba(
            num_str, (unsigned int)strlen(num_str), col_number_x, row_text_y, ui_text_unchecked(text_size), tr, tg, tb,
            1.0f
        );

        const char* name = team->players[i].name;
        unsigned int nlen = (unsigned int)strlen(name);
        float fitted = font_atlas_fit_size(get_font_atlas(), name, nlen, name_max_width, text_size, 18.0f);
        print_text_2d_rgba(
            name, nlen, col_name_x, row.y + (row.h - fitted) * 0.5f, ui_text_unchecked(fitted), tr, tg, tb, 1.0f
        );

        char stat_str[16];
        int spd = team->players[i].speed;
        int pwr = team->players[i].power;
        snprintf(stat_str, sizeof(stat_str), "%d", spd);
        print_text_2d_rgba(
            stat_str, (unsigned int)strlen(stat_str), col_speed_x, row_text_y, ui_text_unchecked(text_size), tr, tg, tb,
            1.0f
        );
        ui_draw_rating_bar(col_speed_x + 36.0f, row.y + 12.0f, 146.0f, 17.0f, (float)spd, 5.0f, 0);

        snprintf(stat_str, sizeof(stat_str), "%d", pwr);
        print_text_2d_rgba(
            stat_str, (unsigned int)strlen(stat_str), col_power_x, row_text_y, ui_text_unchecked(text_size), tr, tg, tb,
            1.0f
        );
        ui_draw_rating_bar(col_power_x + 36.0f, row.y + 12.0f, 146.0f, 17.0f, (float)pwr, 5.0f, 1);

        if (assigned_role >= 0) {
            char role_str[48];
            const char* role_type =
                (assigned_role == 0) ? i18n_get(lang, STR_ROLE_BATTER) : i18n_get(lang, STR_ROLE_RUNNER);
            snprintf(role_str, sizeof(role_str), "%d. %s", assigned_idx + 1, role_type);
            print_text_2d_rgba(
                role_str, (unsigned int)strlen(role_str), col_choice_x, row_text_y, ui_text_unchecked(text_size), tr,
                tg, tb, 1.0f
            );
        }
    }

    const int can_continue = (free_slot_count(state, state->pairs) == 0);
    ui_draw_button(
        contest_continue_rect(), i18n_get(lang, STR_CONTINUE), ui_text_unchecked(40.0f), UI_BTN_PRIMARY,
        state->focus == CONTEST_LINE_UP_FOCUS_CONTINUE, can_continue, pointer
    );

    draw_text_2d_fit(
        i18n_get(lang, STR_CONTEST_LINE_UP_HINT), center_x, VIRTUAL_HEIGHT * 0.945f, VIRTUAL_WIDTH - 120.0f,
        ui_text_unchecked(24.0f), TEXT_ALIGN_CENTER
    );
}
