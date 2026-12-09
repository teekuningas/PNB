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

static UiRect homerun_undo_rect(void)
{
    return (UiRect){48.0f, 36.0f, 240.0f, 62.0f};
}

static void undo_last_choice(HomerunContestState* state, int pair_count)
{
    if (state->choice_counter > 0 && pair_count > 0) {
        int idx = state->choice_counter - 1;
        int row = idx / pair_count;
        int col = idx % pair_count;
        state->choices[row][col] = -1;
        state->choice_counter--;
    }
}

static void pick_player_slot(HomerunContestState* state, int player_slot, int pair_count)
{
    if (state->choice_counter >= state->choice_count || pair_count <= 0) return;
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < pair_count; c++) {
            if (state->choices[r][c] == player_slot) {
                return;
            }
        }
    }
    int idx = state->choice_counter;
    int row = idx / pair_count;
    int col = idx % pair_count;
    state->choices[row][col] = player_slot;
    state->choice_counter++;
}

void init_homerun_contest_state(
    HomerunContestState* state, int team_index, TeamControlMode player_control, int choiceCount
)
{
    state->team_index = team_index;
    state->player_control = player_control;
    state->pointer = 1; // start at first player slot
    state->rem = PLAYERS_IN_TEAM + JOKER_COUNT + 1; // slots + Continue
    state->can_go_back = 0;
    state->choice_count = choiceCount;
    state->choice_counter = 0;
    int pair_count = choiceCount / 2;
    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < pair_count; j++) {
            state->choices[i][j] = -1;
        }
    }
}

static void
finish_homerun_selection(const HomerunContestState* state, MenuStage currentStage, GameSetup* gameSetup, int pair_count)
{
    if (currentStage == MENU_STAGE_HOMERUN_CONTEST_1) {
        memcpy(gameSetup->homerun_choices1, state->choices, sizeof(state->choices));
    } else {
        memcpy(gameSetup->homerun_choices2, state->choices, sizeof(state->choices));
    }
    gameSetup->homerun_choice_count = pair_count;
}

// NOTE: This menu does NOT modify batter_order in gameSetup.
// Players keep their jersey assignments (1-9 for regulars, 0 for jokers)
// from the super inning. We only select which players bat/run using
// batter_runner_indices, not their jersey numbers.
MenuStage update_homerun_contest_menu(
    HomerunContestState* state, const KeyStates* keyStates, const PointerState* pointer, MenuStage currentStage,
    GameSetup* gameSetup, const TeamData* teamData
)
{
    int pair_count = state->choice_count / 2;
    if (pair_count > MAX_HOMERUN_PAIRS) pair_count = MAX_HOMERUN_PAIRS;

    // AI auto-selection
    if (team_is_ai(state->player_control)) {
        const int total_players = PLAYERS_IN_TEAM + JOKER_COUNT;
        int used[PLAYERS_IN_TEAM + JOKER_COUNT] = {0};

        for (int i = 0; i < 2; i++)
            for (int j = 0; j < MAX_HOMERUN_PAIRS; j++)
                state->choices[i][j] = -1;

        // Batters by descending power across full stat range (ties broken by roster order)
        for (int slot = 0; slot < pair_count; slot++) {
            int best = -1;
            for (int p = 0; p < total_players; p++) {
                if (used[p]) continue;
                if (best == -1 ||
                    teamData[state->team_index].players[p].power > teamData[state->team_index].players[best].power) {
                    best = p;
                }
            }
            if (best == -1) break;
            state->choices[0][slot] = best;
            used[best] = 1;
        }

        // Disjoint runners by descending speed across full stat range (ties broken by roster order)
        for (int slot = 0; slot < pair_count; slot++) {
            int best = -1;
            for (int p = 0; p < total_players; p++) {
                if (used[p]) continue;
                if (best == -1 ||
                    teamData[state->team_index].players[p].speed > teamData[state->team_index].players[best].speed) {
                    best = p;
                }
            }
            if (best == -1) break;
            state->choices[1][slot] = best;
            used[best] = 1;
        }

        finish_homerun_selection(state, currentStage, gameSetup, pair_count);
        return (currentStage == MENU_STAGE_HOMERUN_CONTEST_1) ? MENU_STAGE_HOMERUN_CONTEST_2 : MENU_STAGE_GO_TO_GAME;
    }

    if (pointer && pointer->active) {
        if (state->choice_counter > 0 && ui_button_interact(homerun_undo_rect(), pointer, 1).clicked) {
            undo_last_choice(state, pair_count);
            return currentStage;
        }
        if (state->choice_counter == 0 && state->can_go_back &&
            ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            return (currentStage == MENU_STAGE_HOMERUN_CONTEST_2) ? MENU_STAGE_HOMERUN_CONTEST_1
                                                                  : MENU_STAGE_TEAM_SELECTION;
        }

        const int can_continue = (state->choice_counter >= state->choice_count);
        UiButtonResult cont = ui_button_interact(homerun_continue_rect(), pointer, can_continue);
        if (cont.hovered && pointer->moved) {
            state->pointer = 0;
        }
        if (cont.clicked) {
            state->pointer = 0;
            finish_homerun_selection(state, currentStage, gameSetup, pair_count);
            return (currentStage == MENU_STAGE_HOMERUN_CONTEST_1) ? MENU_STAGE_HOMERUN_CONTEST_2
                                                                  : MENU_STAGE_GO_TO_GAME;
        }

        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            UiButtonResult row_res = ui_button_interact(homerun_row_rect(i), pointer, 1);
            if (row_res.hovered && pointer->moved) {
                state->pointer = i + 1;
            }
            if (row_res.clicked) {
                state->pointer = i + 1;
                pick_player_slot(state, i, pair_count);
                return currentStage;
            }
        }
    }

    // Human keyboard selection: undo last pick (or go back when empty), select/continue, or move cursor
    if (keyStates->released[state->player_control][KEY_1]) {
        if (state->choice_counter > 0) {
            undo_last_choice(state, pair_count);
        } else if (state->can_go_back) {
            return (currentStage == MENU_STAGE_HOMERUN_CONTEST_2) ? MENU_STAGE_HOMERUN_CONTEST_1
                                                                  : MENU_STAGE_TEAM_SELECTION;
        }
    } else if (keyStates->released[state->player_control][KEY_2]) {
        if (state->pointer == 0) {
            if (state->choice_counter >= state->choice_count) {
                finish_homerun_selection(state, currentStage, gameSetup, pair_count);
                return (currentStage == MENU_STAGE_HOMERUN_CONTEST_1) ? MENU_STAGE_HOMERUN_CONTEST_2
                                                                      : MENU_STAGE_GO_TO_GAME;
            }
        } else {
            pick_player_slot(state, state->pointer - 1, pair_count);
        }
    } else if (keyStates->released[state->player_control][KEY_DOWN]) {
        state->pointer = (state->pointer + 1) % state->rem;
    } else if (keyStates->released[state->player_control][KEY_UP]) {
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

    if (state->choice_counter > 0) {
        ui_draw_button(homerun_undo_rect(), i18n_get(STR_UI_UNDO), 30.0f, UI_BTN_SUBTLE, 0, 1, pointer);
    } else if (state->can_go_back) {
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

    const int can_continue = (state->choice_counter >= state->choice_count);
    ui_draw_button(
        homerun_continue_rect(), i18n_get(STR_CONTINUE), 40.0f, UI_BTN_PRIMARY, state->pointer == 0, can_continue,
        pointer
    );

    const InputProfile* profile = input_profile_get_active();
    if (profile->pad_device[0] == INPUT_DEVICE_TOUCH) {
        draw_text_2d_fit(
            i18n_get(STR_UI_TOUCH_CONTEST_HINT), center_x, VIRTUAL_HEIGHT * 0.945f, VIRTUAL_WIDTH - 120.0f, 24.0f,
            TEXT_ALIGN_CENTER
        );
    } else {
        const KeyBindings* bindings = key_config_get_active();
        const Language lang = i18n_get_language();
        const int pad_idx = (state->player_control == CONTROL_PLAYER_2) ? 1 : 0;
        char dir_buf[64];
        char hint[192];
        input_profile_format_directions(profile, bindings, pad_idx, lang, 1, dir_buf, sizeof(dir_buf));
        snprintf(
            hint, sizeof(hint), i18n_get(STR_HOMERUN_CONTEST_HINT_FMT), dir_buf,
            input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_ACTION, lang),
            input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_SECOND_ACTION, lang)
        );
        draw_text_2d_fit(hint, center_x, VIRTUAL_HEIGHT * 0.945f, VIRTUAL_WIDTH - 120.0f, 24.0f, TEXT_ALIGN_CENTER);
    }
}
