#include "homerun_contest_menu.h"
#include <stdio.h>
#include <string.h>
#include "display.h"
#include "i18n.h"
#include "input_profile.h"
#include "key_config.h"
#include "key_states.h"
#include "team_data.h"
#include "render.h"
#include "menu_helpers.h"
#include "player_utils.h"

void init_homerun_contest_state(
    HomerunContestState* state, int team_index, TeamControlMode player_control, int choiceCount
)
{
    state->team_index = team_index;
    state->player_control = player_control;
    state->pointer = 1; // start at first player slot
    state->rem = PLAYERS_IN_TEAM + JOKER_COUNT + 1; // slots + Continue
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
    HomerunContestState* state, const KeyStates* keyStates, MenuStage currentStage, GameSetup* gameSetup,
    const TeamData* teamData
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

    // Human selection: undo last pick, select/continue, or move cursor (mutually exclusive)
    if (keyStates->released[state->player_control][KEY_1]) {
        if (state->choice_counter > 0) {
            int idx = state->choice_counter - 1;
            int row = idx / pair_count;
            int col = idx % pair_count;
            state->choices[row][col] = -1;
            state->choice_counter--;
        }
    } else if (keyStates->released[state->player_control][KEY_2]) {
        if (state->pointer == 0) {
            if (state->choice_counter >= state->choice_count) {
                finish_homerun_selection(state, currentStage, gameSetup, pair_count);
                return (currentStage == MENU_STAGE_HOMERUN_CONTEST_1) ? MENU_STAGE_HOMERUN_CONTEST_2
                                                                      : MENU_STAGE_GO_TO_GAME;
            }
        } else if (state->choice_counter < state->choice_count) {
            int valid = 1;
            for (int r = 0; r < 2; r++) {
                for (int c = 0; c < pair_count; c++) {
                    if (state->choices[r][c] == state->pointer - 1) {
                        valid = 0;
                        break;
                    }
                }
                if (!valid) break;
            }
            if (valid) {
                int idx = state->choice_counter;
                int row = idx / pair_count;
                int col = idx % pair_count;
                state->choices[row][col] = state->pointer - 1;
                state->choice_counter++;
            }
        }
    } else if (keyStates->released[state->player_control][KEY_DOWN]) {
        state->pointer = (state->pointer + 1) % state->rem;
    } else if (keyStates->released[state->player_control][KEY_UP]) {
        state->pointer = (state->pointer + state->rem - 1) % state->rem;
    }

    return currentStage;
}

void draw_homerun_contest_menu(
    const HomerunContestState* state, int slot, const MatchTeams* teams, const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    if (team_is_ai(state->player_control)) return;

    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = VIRTUAL_HEIGHT * 0.05f;
    const float subtitle_y = VIRTUAL_HEIGHT * 0.13f;
    const float headers_y = VIRTUAL_HEIGHT * 0.22f;
    const float list_start_y = VIRTUAL_HEIGHT * 0.28f;
    const float option_spacing = VIRTUAL_HEIGHT * 0.044f;
    const float continue_y = VIRTUAL_HEIGHT * 0.855f;

    const float title_size = VIRTUAL_HEIGHT * 0.06f;
    const float subtitle_size = VIRTUAL_HEIGHT * 0.048f;
    const float text_size = VIRTUAL_HEIGHT * 0.035f;
    const float arrow_size = VIRTUAL_HEIGHT * 0.05f;

    const float col_number_x = VIRTUAL_WIDTH * 0.12f;
    const float col_name_x = VIRTUAL_WIDTH * 0.18f;
    const float col_speed_center_x = VIRTUAL_WIDTH * 0.50f;
    const float col_power_center_x = VIRTUAL_WIDTH * 0.61f;
    const float col_choice_x = VIRTUAL_WIDTH * 0.70f;
    const float name_max_width = (col_speed_center_x - 80.0f) - col_name_x;

    draw_text_2d(i18n_get(STR_HOMERUN_CONTEST_TITLE), center_x, title_y, title_size, TEXT_ALIGN_CENTER);
    char team_label[96];
    format_team_label(teams, slot, i18n_get_language(), team_label, sizeof(team_label));
    draw_text_2d_fit(team_label, center_x, subtitle_y, VIRTUAL_WIDTH - 120.0f, subtitle_size, TEXT_ALIGN_CENTER);
    const TeamData* team = &teams->team_data[state->team_index];

    draw_text_2d(i18n_get(STR_COL_NAME), col_name_x, headers_y, text_size, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_SPEED), col_speed_center_x, headers_y, text_size, TEXT_ALIGN_CENTER);
    draw_text_2d(i18n_get(STR_COL_POWER), col_power_center_x, headers_y, text_size, TEXT_ALIGN_CENTER);
    draw_text_2d(i18n_get(STR_COL_ROLE), col_choice_x, headers_y, text_size, TEXT_ALIGN_LEFT);

    int total_players = PLAYERS_IN_TEAM + JOKER_COUNT;
    for (int i = 0; i < total_players; i++) {
        float current_y = list_start_y + (float)i * option_spacing;

        char num_str[8];
        if (i < PLAYERS_IN_TEAM) {
            snprintf(num_str, sizeof(num_str), "%d.", i + 1);
        } else {
            snprintf(num_str, sizeof(num_str), "%s", i18n_get(STR_JOKER_SHORT));
        }
        draw_text_2d(num_str, col_number_x, current_y, text_size, TEXT_ALIGN_LEFT);

        const char* name = team->players[i].name;
        draw_text_2d_fit(name, col_name_x, current_y, name_max_width, text_size, TEXT_ALIGN_LEFT);

        char stat_str[16];
        snprintf(stat_str, sizeof(stat_str), "%d", team->players[i].speed);
        draw_text_2d(stat_str, col_speed_center_x, current_y, text_size, TEXT_ALIGN_CENTER);

        snprintf(stat_str, sizeof(stat_str), "%d", team->players[i].power);
        draw_text_2d(stat_str, col_power_center_x, current_y, text_size, TEXT_ALIGN_CENTER);

        for (int r = 0; r < 2; r++) {
            for (int c = 0; c < state->choice_count / 2; c++) {
                if (state->choices[r][c] == i) {
                    char role_str[48];
                    const char* role_type = (r == 0) ? i18n_get(STR_ROLE_BATTER) : i18n_get(STR_ROLE_RUNNER);
                    snprintf(role_str, sizeof(role_str), "%d. %s", c + 1, role_type);
                    draw_text_2d(role_str, col_choice_x, current_y, text_size, TEXT_ALIGN_LEFT);
                }
            }
        }
    }

    const char* continue_label = i18n_get(STR_CONTINUE);
    const float continue_alpha = (state->choice_counter >= state->choice_count) ? 1.0f : 0.35f;
    draw_text_2d_alpha(continue_label, center_x, continue_y, subtitle_size, TEXT_ALIGN_CENTER, continue_alpha);

    float arrow_y;
    float arrow_x;
    if (state->pointer == 0) {
        arrow_y = continue_y - (arrow_size - subtitle_size) * 0.5f;
        arrow_x = menu_arrow_x_for_centered(center_x, continue_label, subtitle_size, 30.0f);
    } else {
        arrow_y = list_start_y + (float)(state->pointer - 1) * option_spacing - (arrow_size - text_size) * 0.5f;
        arrow_x = VIRTUAL_WIDTH * 0.87f; // Right of the role column so left-pointing '<' points at the row
    }
    draw_menu_arrow_2d(rm, arrow_x, arrow_y, arrow_size);

    const KeyBindings* bindings = key_config_get_active();
    const InputProfile* profile = input_profile_get_active();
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
    draw_text_2d_fit(hint, center_x, VIRTUAL_HEIGHT * 0.94f, VIRTUAL_WIDTH - 120.0f, 24.0f, TEXT_ALIGN_CENTER);
}
