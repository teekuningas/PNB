#include "team_selection_menu.h"
#include <stdio.h>
#include <string.h>
#include "cup.h"
#include "display.h"
#include "font.h"
#include "i18n.h"
#include "input_profile.h"
#include "key_states.h"
#include "team_data.h"
#include "render.h"
#include "menu_types.h"
#include "menu_helpers.h"

#define DEFAULT_CONTROLLED_1 CONTROL_PLAYER_1
#define DEFAULT_CONTROLLED_2 CONTROL_AI

// Two teams may both be AI, but they cannot share the same human pad — one
// keyboard/gamepad can't drive both sides at once. So a controller choice
// conflicts only when it matches the other team's controller AND that
// controller is a human pad. AI-vs-AI (CONTROL_AI on both) is allowed.
static int control_conflicts(int candidate, int other_controller)
{
    return candidate == other_controller && candidate != CONTROL_AI;
}

static int build_control_options(const InputProfile* profile, TeamControlMode options[3])
{
    int count = 0;
    if (input_profile_pad_available(profile, 0)) {
        options[count++] = CONTROL_PLAYER_1;
    }
    if (input_profile_pad_available(profile, 1)) {
        options[count++] = CONTROL_PLAYER_2;
    }
    options[count++] = CONTROL_AI;
    return count;
}

static const char* control_option_label(TeamControlMode mode)
{
    switch (mode) {
    case CONTROL_PLAYER_1:
        return i18n_get(STR_PAD_1);
    case CONTROL_PLAYER_2:
        return i18n_get(STR_PAD_2);
    case CONTROL_AI:
    default:
        return i18n_get(STR_AI);
    }
}

static int find_control_option_index(const TeamControlMode options[3], int count, int mode, int fallback)
{
    for (int i = 0; i < count; i++) {
        if ((int)options[i] == mode) return i;
    }
    if (fallback >= 0 && fallback < count) return fallback;
    return 0;
}

static int step_non_conflicting_option(
    const TeamControlMode options[3], int count, int start_index, int delta, int other_controller
)
{
    if (count <= 0) return 0;
    int idx = start_index % count;
    if (idx < 0) idx += count;
    for (int step = 0; step < count; step++) {
        idx = (idx + delta + count) % count;
        if (!control_conflicts((int)options[idx], other_controller)) {
            return idx;
        }
    }
    return find_control_option_index(options, count, CONTROL_AI, count - 1);
}

static int clamp_control_pointer(const TeamControlMode options[3], int count, int pointer, int other_controller)
{
    if (count <= 0) return 0;
    int idx = (pointer >= 0 && pointer < count) ? pointer : (count - 1);
    if (other_controller >= 0 && control_conflicts((int)options[idx], other_controller)) {
        return step_non_conflicting_option(options, count, idx, 1, other_controller);
    }
    return idx;
}

void init_team_selection_state(TeamSelectionState* state, int numTeams)
{
    int safe_teams = (numTeams > 0) ? numTeams : 1;
    int default_team1 = (DEFAULT_TEAM_1 < safe_teams) ? DEFAULT_TEAM_1 : 0;
    int default_team2 = (DEFAULT_TEAM_2 < safe_teams) ? DEFAULT_TEAM_2 : 0;
    state->state = TEAM_SELECTION_STAGE_TEAM_1;
    state->pointer = default_team1;
    state->team1 = default_team1;
    state->team2 = default_team2;
    state->team1_controller = DEFAULT_CONTROLLED_1;
    state->team2_controller = DEFAULT_CONTROLLED_2;
    state->innings = 2; // Default innings
    state->rem = safe_teams;
    state->num_teams = safe_teams;
}

MenuStage update_team_selection_menu(TeamSelectionState* state, const KeyStates* keyStates, GameSetup* gameSetup)
{
    const InputProfile* profile = input_profile_get_active();
    TeamControlMode control_options[3];
    const int control_count = build_control_options(profile, control_options);

    switch (state->state) {
    case TEAM_SELECTION_STAGE_TEAM_1:
        if (keyStates->released[0][KEY_1]) {
            return MENU_STAGE_FRONT;
        } else if (keyStates->released[0][KEY_2]) {
            state->state = TEAM_SELECTION_STAGE_CONTROL_1;
            state->team1 = state->pointer;
            state->rem = control_count;
            state->pointer = find_control_option_index(control_options, control_count, DEFAULT_CONTROLLED_1, 0);
        } else if (keyStates->released[0][KEY_DOWN]) {
            state->pointer = (state->pointer + 1) % state->rem;
        } else if (keyStates->released[0][KEY_UP]) {
            state->pointer = (state->pointer - 1 + state->rem) % state->rem;
        }
        break;
    case TEAM_SELECTION_STAGE_CONTROL_1:
        state->rem = control_count;
        state->pointer = clamp_control_pointer(control_options, control_count, state->pointer, -1);
        if (keyStates->released[0][KEY_1]) {
            state->state = TEAM_SELECTION_STAGE_TEAM_1;
            state->pointer = state->team1;
            state->rem = state->num_teams;
        } else if (keyStates->released[0][KEY_2]) {
            state->state = TEAM_SELECTION_STAGE_TEAM_2;
            state->team1_controller = (int)control_options[state->pointer];
            state->pointer = (DEFAULT_TEAM_2 < state->num_teams) ? DEFAULT_TEAM_2 : 0;
            state->rem = state->num_teams;
        } else if (keyStates->released[0][KEY_DOWN]) {
            state->pointer = (state->pointer + 1) % state->rem;
        } else if (keyStates->released[0][KEY_UP]) {
            state->pointer = (state->pointer - 1 + state->rem) % state->rem;
        }
        break;
    case TEAM_SELECTION_STAGE_TEAM_2:
        if (keyStates->released[0][KEY_1]) {
            state->state = TEAM_SELECTION_STAGE_CONTROL_1;
            state->rem = control_count;
            state->pointer = find_control_option_index(control_options, control_count, state->team1_controller, 0);
        } else if (keyStates->released[0][KEY_2]) {
            state->state = TEAM_SELECTION_STAGE_CONTROL_2;
            state->team2 = state->pointer;
            state->rem = control_count;
            state->pointer =
                find_control_option_index(control_options, control_count, DEFAULT_CONTROLLED_2, control_count - 1);
            state->pointer =
                clamp_control_pointer(control_options, control_count, state->pointer, state->team1_controller);
        } else if (keyStates->released[0][KEY_DOWN]) {
            state->pointer = (state->pointer + 1) % state->rem;
        } else if (keyStates->released[0][KEY_UP]) {
            state->pointer = (state->pointer - 1 + state->rem) % state->rem;
        }
        break;
    case TEAM_SELECTION_STAGE_CONTROL_2:
        state->rem = control_count;
        state->pointer = clamp_control_pointer(control_options, control_count, state->pointer, state->team1_controller);
        if (keyStates->released[0][KEY_1]) {
            state->state = TEAM_SELECTION_STAGE_TEAM_2;
            state->rem = state->num_teams;
            state->pointer = state->team2;
        } else if (keyStates->released[0][KEY_2]) {
            state->state = TEAM_SELECTION_STAGE_INNINGS;
            state->team2_controller = (int)control_options[state->pointer];
            state->pointer = 1;
            state->rem = 3;
        } else if (keyStates->released[0][KEY_DOWN]) {
            state->pointer =
                step_non_conflicting_option(control_options, control_count, state->pointer, 1, state->team1_controller);
        } else if (keyStates->released[0][KEY_UP]) {
            state->pointer = step_non_conflicting_option(
                control_options, control_count, state->pointer, -1, state->team1_controller
            );
        }
        break;
    case TEAM_SELECTION_STAGE_INNINGS:
        if (keyStates->released[0][KEY_1]) {
            state->state = TEAM_SELECTION_STAGE_CONTROL_2;
            state->rem = control_count;
            state->pointer =
                find_control_option_index(control_options, control_count, state->team2_controller, control_count - 1);
            state->pointer =
                clamp_control_pointer(control_options, control_count, state->pointer, state->team1_controller);
        } else if (keyStates->released[0][KEY_2]) {
            if (state->pointer == 0)
                state->innings = 2;
            else if (state->pointer == 1)
                state->innings = 4;
            else if (state->pointer == 2)
                state->innings = 8;

            gameSetup->team1 = state->team1;
            gameSetup->team2 = state->team2;
            gameSetup->team1_control = (TeamControlMode)state->team1_controller;
            gameSetup->team2_control = (TeamControlMode)state->team2_controller;
            gameSetup->half_innings_in_period = state->innings;

            return MENU_STAGE_BATTING_ORDER_1;
        } else if (keyStates->released[0][KEY_DOWN]) {
            state->pointer = (state->pointer + 1) % state->rem;
        } else if (keyStates->released[0][KEY_UP]) {
            state->pointer = (state->pointer - 1 + state->rem) % state->rem;
        }
        break;
    }
    return MENU_STAGE_TEAM_SELECTION;
}

static float max_team_name_width(const TeamData* teamData, int num_teams, float text_size)
{
    float max_w = 0.0f;
    for (int i = 0; i < num_teams; i++) {
        float w = get_text_width_2d(teamData[i].name, (unsigned int)strlen(teamData[i].name), text_size);
        if (w > max_w) max_w = w;
    }
    return max_w;
}

static float max_controller_label_width(const TeamControlMode options[3], int count, float text_size)
{
    float max_w = 0.0f;
    for (int i = 0; i < count; i++) {
        const char* label = control_option_label(options[i]);
        float w = get_text_width_2d(label, (unsigned int)strlen(label), text_size);
        if (w > max_w) max_w = w;
    }
    return max_w;
}

// The highlighted team's average rating as one plain line beside the list, worded as on the New Cup screen.
static void draw_team_rating_line(const TeamData* team, float x, float y)
{
    if (!team) return;
    float avg_speed = 0.0f;
    float avg_power = 0.0f;
    cup_team_stat_averages(team, &avg_speed, &avg_power);
    char rating[96];
    snprintf(rating, sizeof(rating), i18n_get(STR_TEAM_RATING_FMT), avg_speed, avg_power);
    draw_text_2d_fit(rating, x, y, VIRTUAL_WIDTH * 0.4f, 30.0f, TEXT_ALIGN_CENTER);
}

void draw_team_selection_menu(
    const TeamSelectionState* state, const TeamData* teamData, const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    const InputProfile* profile = input_profile_get_active();
    TeamControlMode control_options[3];
    const int control_count = build_control_options(profile, control_options);

    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = VIRTUAL_HEIGHT * 0.09f;
    const float team_name_y = VIRTUAL_HEIGHT * 0.23f;
    const float options_start_y = VIRTUAL_HEIGHT * 0.34f;
    const float option_spacing = VIRTUAL_HEIGHT * 0.068f;
    const float arrow_size = VIRTUAL_HEIGHT * 0.055f;
    const float rating_y = options_start_y + 3.5f * option_spacing; // level with the middle of the list

    const float column_1_x = VIRTUAL_WIDTH * 0.35f;
    const float column_2_x = VIRTUAL_WIDTH * 0.65f;

    const float title_size = VIRTUAL_HEIGHT * 0.075f;
    const float subtitle_size = VIRTUAL_HEIGHT * 0.055f;
    const float text_size = VIRTUAL_HEIGHT * 0.042f;
    const float arrow_gap = 30.0f;

    draw_text_2d(i18n_get(STR_SETUP_TITLE), center_x, title_y, title_size, TEXT_ALIGN_CENTER);

    float arrow_col_x = center_x;
    float arrow_col_width = 0.0f;
    int draw_pointer = state->pointer;

    switch (state->state) {
    case TEAM_SELECTION_STAGE_TEAM_1:
        draw_text_2d(i18n_get(STR_TEAM_1), column_1_x, team_name_y, subtitle_size, TEXT_ALIGN_CENTER);
        for (int i = 0; i < state->num_teams; i++) {
            draw_text_2d_fit(
                teamData[i].name, column_1_x, options_start_y + (float)i * option_spacing, VIRTUAL_WIDTH * 0.36f,
                text_size, TEXT_ALIGN_CENTER
            );
        }
        arrow_col_x = column_1_x;
        arrow_col_width = max_team_name_width(teamData, state->num_teams, text_size);
        if (arrow_col_width > VIRTUAL_WIDTH * 0.36f) arrow_col_width = VIRTUAL_WIDTH * 0.36f;
        if (state->pointer >= 0 && state->pointer < state->num_teams) {
            draw_team_rating_line(&teamData[state->pointer], column_2_x, rating_y);
        }
        break;
    case TEAM_SELECTION_STAGE_CONTROL_1:
        draw_pointer = clamp_control_pointer(control_options, control_count, state->pointer, -1);
        draw_text_2d(i18n_get(STR_CONTROLLED_BY), column_1_x, team_name_y, subtitle_size, TEXT_ALIGN_CENTER);
        for (int i = 0; i < control_count; i++) {
            draw_text_2d(
                control_option_label(control_options[i]), column_1_x, options_start_y + (float)i * option_spacing,
                text_size, TEXT_ALIGN_CENTER
            );
        }
        arrow_col_x = column_1_x;
        arrow_col_width = max_controller_label_width(control_options, control_count, text_size);
        break;
    case TEAM_SELECTION_STAGE_TEAM_2:
        draw_text_2d(i18n_get(STR_TEAM_2), column_2_x, team_name_y, subtitle_size, TEXT_ALIGN_CENTER);
        for (int i = 0; i < state->num_teams; i++) {
            draw_text_2d_fit(
                teamData[i].name, column_2_x, options_start_y + (float)i * option_spacing, VIRTUAL_WIDTH * 0.36f,
                text_size, TEXT_ALIGN_CENTER
            );
        }
        arrow_col_x = column_2_x;
        arrow_col_width = max_team_name_width(teamData, state->num_teams, text_size);
        if (arrow_col_width > VIRTUAL_WIDTH * 0.36f) arrow_col_width = VIRTUAL_WIDTH * 0.36f;
        if (state->pointer >= 0 && state->pointer < state->num_teams) {
            draw_team_rating_line(&teamData[state->pointer], column_1_x, rating_y);
        }
        break;
    case TEAM_SELECTION_STAGE_CONTROL_2:
        draw_pointer = clamp_control_pointer(control_options, control_count, state->pointer, state->team1_controller);
        draw_text_2d(i18n_get(STR_CONTROLLED_BY), column_2_x, team_name_y, subtitle_size, TEXT_ALIGN_CENTER);
        for (int i = 0; i < control_count; i++) {
            float alpha = control_conflicts((int)control_options[i], state->team1_controller) ? 0.35f : 1.0f;
            draw_text_2d_alpha(
                control_option_label(control_options[i]), column_2_x, options_start_y + (float)i * option_spacing,
                text_size, TEXT_ALIGN_CENTER, alpha
            );
        }
        arrow_col_x = column_2_x;
        arrow_col_width = max_controller_label_width(control_options, control_count, text_size);
        break;
    case TEAM_SELECTION_STAGE_INNINGS:
        draw_text_2d(i18n_get(STR_INNINGS_PER_PERIOD), center_x, team_name_y, subtitle_size, TEXT_ALIGN_CENTER);
        draw_text_2d("1", center_x, options_start_y, text_size, TEXT_ALIGN_CENTER);
        draw_text_2d("2", center_x, options_start_y + option_spacing, text_size, TEXT_ALIGN_CENTER);
        draw_text_2d("4", center_x, options_start_y + 2.0f * option_spacing, text_size, TEXT_ALIGN_CENTER);
        arrow_col_x = center_x;
        arrow_col_width = get_text_width_2d("4", 1, text_size) + 40.0f;
        break;
    }

    float arrow_x = arrow_col_x + arrow_col_width * 0.5f + arrow_gap;
    float arrow_y = options_start_y + (float)draw_pointer * option_spacing - (arrow_size - text_size) * 0.5f;
    draw_menu_arrow_2d(rm, arrow_x, arrow_y, arrow_size);

    draw_menu_key_hint_2d(VIRTUAL_HEIGHT * 0.93f);
}
