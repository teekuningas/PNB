#include "homerun_contest_menu.h"
#include <stdio.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "i18n.h"
#include "input_profile.h"
#include "key_config.h"
#include "key_states.h"
#include "team_data.h"
#include "render.h"
#include "menu_helpers.h"
#include "player_utils.h"
#include "ui_draw.h"
#include "ui_layout.h"

static UiRect homerun_panel_rect(void)
{
    return (UiRect){140.0f, 198.0f, 1640.0f, 622.0f};
}

static UiRect homerun_row_rect(int index)
{
    return (UiRect){164.0f, 260.0f + (float)index * 45.0f, 1592.0f, 41.0f};
}

static UiRect homerun_continue_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 440.0f) * 0.5f, 842.0f, 440.0f, 68.0f};
}

// The line-up as two rows of slots, batters then runners, where -1 is a free slot. A player holds at most
// one slot. Picking a player who holds a slot frees it; picking anyone else fills the first free slot,
// batters before runners, so changing one pick is two presses and never disturbs the others.
static int find_player_slot(const HomerunContestState* state, int pair_count, int player, int* row, int* col)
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

static int free_slot_count(const HomerunContestState* state, int pair_count)
{
    int free_slots = 0;
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < pair_count; c++) {
            if (state->choices[r][c] < 0) free_slots++;
        }
    }
    return free_slots;
}

static void toggle_player(HomerunContestState* state, int player, int pair_count)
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

static int clamped_pair_count(int choice_count)
{
    const int pair_count = choice_count / 2;
    return (pair_count > MAX_HOMERUN_PAIRS) ? MAX_HOMERUN_PAIRS : pair_count;
}

void init_homerun_contest_state(
    HomerunContestState* state, const TeamData* team, int team_index, TeamControlMode player_control, int choiceCount
)
{
    state->team_index = team_index;
    state->player_control = player_control;
    state->pointer = 0; // Continue: the suggested line-up is ready to play
    state->rem = PLAYERS_IN_TEAM + JOKER_COUNT + 1; // slots + Continue
    state->can_go_back = 0;
    state->choice_count = choiceCount;
    suggest_line_up(team, clamped_pair_count(choiceCount), state->choices);
}

static MenuStage
finish_homerun_selection(const HomerunContestState* state, MenuStage currentStage, GameSetup* gameSetup, int pair_count)
{
    if (currentStage == MENU_STAGE_HOMERUN_CONTEST_1) {
        memcpy(gameSetup->homerun_choices1, state->choices, sizeof(state->choices));
    } else {
        memcpy(gameSetup->homerun_choices2, state->choices, sizeof(state->choices));
    }
    gameSetup->homerun_choice_count = pair_count;
    return (currentStage == MENU_STAGE_HOMERUN_CONTEST_1) ? MENU_STAGE_HOMERUN_CONTEST_2 : MENU_STAGE_GO_TO_GAME;
}

static MenuStage step_back(const HomerunContestState* state, MenuStage currentStage)
{
    if (!state->can_go_back) return currentStage;
    return (currentStage == MENU_STAGE_HOMERUN_CONTEST_2) ? MENU_STAGE_HOMERUN_CONTEST_1 : MENU_STAGE_TEAM_SELECTION;
}

// NOTE: This menu does NOT modify batter_order in gameSetup.
// Players keep their jersey assignments (1-9 for regulars, 0 for jokers)
// from the super inning. We only select which players bat/run using
// batter_runner_indices, not their jersey numbers.
MenuStage update_homerun_contest_menu(
    HomerunContestState* state, const KeyStates* keyStates, const PointerState* pointer, MenuStage currentStage,
    GameSetup* gameSetup
)
{
    const int pair_count = clamped_pair_count(state->choice_count);

    // The AI plays the suggested line-up it was given at init.
    if (team_is_ai(state->player_control)) {
        return finish_homerun_selection(state, currentStage, gameSetup, pair_count);
    }

    const int complete = (free_slot_count(state, pair_count) == 0);

    if (pointer && pointer->active) {
        if (state->can_go_back && ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            return step_back(state, currentStage);
        }

        UiButtonResult cont = ui_button_interact(homerun_continue_rect(), pointer, complete);
        if (cont.hovered && pointer->moved) {
            state->pointer = 0;
        }
        if (cont.clicked) {
            state->pointer = 0;
            return finish_homerun_selection(state, currentStage, gameSetup, pair_count);
        }

        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            UiButtonResult row_res = ui_button_interact(homerun_row_rect(i), pointer, 1);
            if (row_res.hovered && pointer->moved) {
                state->pointer = i + 1;
            }
            if (row_res.clicked) {
                state->pointer = i + 1;
                toggle_player(state, i, pair_count);
                return currentStage;
            }
        }
    }

    // Keyboard / gamepad: Up/Down walk the players and Continue, Action 1 picks or frees a player (or
    // continues), Action 2 steps back.
    const UiNav nav = ui_nav_from_pad(keyStates, state->player_control);
    if (nav.back) {
        return step_back(state, currentStage);
    } else if (nav.confirm) {
        if (state->pointer == 0) {
            if (complete) return finish_homerun_selection(state, currentStage, gameSetup, pair_count);
        } else {
            toggle_player(state, state->pointer - 1, pair_count);
            // A finished line-up hands focus to Continue.
            if (free_slot_count(state, pair_count) == 0) state->pointer = 0;
        }
    } else if (nav.down) {
        state->pointer = (state->pointer + 1) % state->rem;
    } else if (nav.up) {
        state->pointer = (state->pointer + state->rem - 1) % state->rem;
    }

    return currentStage;
}

void draw_homerun_contest_menu(
    const HomerunContestState* state, int slot, const MatchTeams* teams, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    if (team_is_ai(state->player_control)) return;

    if (state->can_go_back) {
        ui_draw_back_button(pointer);
    }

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

    draw_text_2d(i18n_get(STR_HOMERUN_CONTEST_TITLE), center_x, title_y, title_size, TEXT_ALIGN_CENTER);
    char team_label[96];
    format_team_label(teams, slot, i18n_get_language(), team_label, sizeof(team_label));
    draw_text_2d_fit(team_label, center_x, subtitle_y, VIRTUAL_WIDTH - 360.0f, subtitle_size, TEXT_ALIGN_CENTER);
    const TeamData* team = &teams->team_data[state->team_index];

    ui_draw_panel(homerun_panel_rect());

    draw_text_2d(i18n_get(STR_COL_NAME), col_name_x, headers_y, header_size, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_SPEED), col_speed_x, headers_y, header_size, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_POWER), col_power_x, headers_y, header_size, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_ROLE), col_choice_x, headers_y, header_size, TEXT_ALIGN_LEFT);

    int total_players = PLAYERS_IN_TEAM + JOKER_COUNT;
    for (int i = 0; i < total_players; i++) {
        UiRect row = homerun_row_rect(i);
        UiButtonResult st = ui_button_interact(row, pointer, 1);

        int assigned_role = -1;
        int assigned_idx = -1;
        for (int r = 0; r < 2; r++) {
            for (int c = 0; c < state->choice_count / 2; c++) {
                if (state->choices[r][c] == i) {
                    assigned_role = r;
                    assigned_idx = c;
                }
            }
        }

        int light = ui_draw_row_bg(row, state->pointer == i + 1, assigned_role >= 0, st.hovered, st.pressed, 0);
        float tr = light ? 0.95f : 0.0f;
        float tg = light ? 0.99f : 0.0f;
        float tb = light ? 0.86f : 0.0f;
        float row_text_y = row.y + (row.h - text_size) * 0.5f;

        char num_str[8];
        if (i < PLAYERS_IN_TEAM) {
            snprintf(num_str, sizeof(num_str), "%d.", i + 1);
        } else {
            snprintf(num_str, sizeof(num_str), "%s", i18n_get(STR_JOKER_SHORT));
        }
        print_text_2d_rgba(
            num_str, (unsigned int)strlen(num_str), col_number_x, row_text_y, text_size, tr, tg, tb, 1.0f
        );

        const char* name = team->players[i].name;
        unsigned int nlen = (unsigned int)strlen(name);
        float fitted = font_atlas_fit_size(get_font_atlas(), name, nlen, name_max_width, text_size, 18.0f);
        print_text_2d_rgba(name, nlen, col_name_x, row.y + (row.h - fitted) * 0.5f, fitted, tr, tg, tb, 1.0f);

        char stat_str[16];
        int spd = team->players[i].speed;
        int pwr = team->players[i].power;
        snprintf(stat_str, sizeof(stat_str), "%d", spd);
        print_text_2d_rgba(
            stat_str, (unsigned int)strlen(stat_str), col_speed_x, row_text_y, text_size, tr, tg, tb, 1.0f
        );
        ui_draw_rating_bar(col_speed_x + 36.0f, row.y + 12.0f, 146.0f, 17.0f, (float)spd, 5.0f, 0);

        snprintf(stat_str, sizeof(stat_str), "%d", pwr);
        print_text_2d_rgba(
            stat_str, (unsigned int)strlen(stat_str), col_power_x, row_text_y, text_size, tr, tg, tb, 1.0f
        );
        ui_draw_rating_bar(col_power_x + 36.0f, row.y + 12.0f, 146.0f, 17.0f, (float)pwr, 5.0f, 1);

        if (assigned_role >= 0) {
            char role_str[48];
            const char* role_type = (assigned_role == 0) ? i18n_get(STR_ROLE_BATTER) : i18n_get(STR_ROLE_RUNNER);
            snprintf(role_str, sizeof(role_str), "%d. %s", assigned_idx + 1, role_type);
            print_text_2d_rgba(
                role_str, (unsigned int)strlen(role_str), col_choice_x, row_text_y, text_size, tr, tg, tb, 1.0f
            );
        }
    }

    const int can_continue = (free_slot_count(state, clamped_pair_count(state->choice_count)) == 0);
    ui_draw_button(
        homerun_continue_rect(), i18n_get(STR_CONTINUE), 40.0f, UI_BTN_PRIMARY, state->pointer == 0, can_continue,
        pointer
    );

    draw_text_2d_fit(
        i18n_get(STR_CONTEST_LINE_UP_HINT), center_x, VIRTUAL_HEIGHT * 0.945f, VIRTUAL_WIDTH - 120.0f, 24.0f,
        TEXT_ALIGN_CENTER
    );
}
