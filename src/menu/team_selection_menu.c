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
#include "ui_draw.h"
#include "ui_layout.h"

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

static UiScrollListSpec team_list_spec(TeamSelectionStage stage, int num_teams)
{
    float x = (stage == TEAM_SELECTION_STAGE_TEAM_2) ? 1000.0f : 160.0f;
    return (UiScrollListSpec){
        .viewport = {x, 286.0f, 760.0f, 580.0f},
        .item_count = num_teams,
        .row_height = 64.0f,
        .row_gap = 8.0f,
        .scrollbar_w = 18.0f,
    };
}

static UiRect team_scout_card_rect(TeamSelectionStage stage)
{
    float x = (stage == TEAM_SELECTION_STAGE_TEAM_2) ? 160.0f : 1000.0f;
    return (UiRect){x, 344.0f, 760.0f, 424.0f};
}

static UiRect option_button_rect(TeamSelectionStage stage, int index)
{
    float col_x = ((float)VIRTUAL_WIDTH - 540.0f) * 0.5f;
    if (stage == TEAM_SELECTION_STAGE_CONTROL_1) {
        col_x = 270.0f;
    } else if (stage == TEAM_SELECTION_STAGE_CONTROL_2) {
        col_x = 1110.0f;
    }
    return (UiRect){col_x, 340.0f + (float)index * 96.0f, 540.0f, 76.0f};
}

static void reset_scroll(UiScrollState* scroll)
{
    memset(scroll, 0, sizeof(*scroll));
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
    reset_scroll(&state->scroll);
}

static MenuStage confirm_team_selection_choice(
    TeamSelectionState* state, const TeamControlMode control_options[3], int control_count, GameSetup* gameSetup
)
{
    switch (state->state) {
    case TEAM_SELECTION_STAGE_TEAM_1:
        state->state = TEAM_SELECTION_STAGE_CONTROL_1;
        state->team1 = state->pointer;
        state->rem = control_count;
        state->pointer = find_control_option_index(control_options, control_count, DEFAULT_CONTROLLED_1, 0);
        reset_scroll(&state->scroll);
        break;
    case TEAM_SELECTION_STAGE_CONTROL_1:
        state->state = TEAM_SELECTION_STAGE_TEAM_2;
        state->team1_controller = (int)control_options[state->pointer];
        state->pointer = (DEFAULT_TEAM_2 < state->num_teams) ? DEFAULT_TEAM_2 : 0;
        state->rem = state->num_teams;
        reset_scroll(&state->scroll);
        break;
    case TEAM_SELECTION_STAGE_TEAM_2:
        state->state = TEAM_SELECTION_STAGE_CONTROL_2;
        state->team2 = state->pointer;
        state->rem = control_count;
        state->pointer =
            find_control_option_index(control_options, control_count, DEFAULT_CONTROLLED_2, control_count - 1);
        state->pointer = clamp_control_pointer(control_options, control_count, state->pointer, state->team1_controller);
        reset_scroll(&state->scroll);
        break;
    case TEAM_SELECTION_STAGE_CONTROL_2:
        state->state = TEAM_SELECTION_STAGE_INNINGS;
        state->team2_controller = (int)control_options[state->pointer];
        state->pointer = 1;
        state->rem = 3;
        break;
    case TEAM_SELECTION_STAGE_INNINGS:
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
    }
    return MENU_STAGE_TEAM_SELECTION;
}

static MenuStage
step_back_team_selection(TeamSelectionState* state, const TeamControlMode control_options[3], int control_count)
{
    switch (state->state) {
    case TEAM_SELECTION_STAGE_TEAM_1:
        return MENU_STAGE_FRONT;
    case TEAM_SELECTION_STAGE_CONTROL_1:
        state->state = TEAM_SELECTION_STAGE_TEAM_1;
        state->pointer = state->team1;
        state->rem = state->num_teams;
        reset_scroll(&state->scroll);
        break;
    case TEAM_SELECTION_STAGE_TEAM_2:
        state->state = TEAM_SELECTION_STAGE_CONTROL_1;
        state->rem = control_count;
        state->pointer = find_control_option_index(control_options, control_count, state->team1_controller, 0);
        reset_scroll(&state->scroll);
        break;
    case TEAM_SELECTION_STAGE_CONTROL_2:
        state->state = TEAM_SELECTION_STAGE_TEAM_2;
        state->rem = state->num_teams;
        state->pointer = state->team2;
        reset_scroll(&state->scroll);
        break;
    case TEAM_SELECTION_STAGE_INNINGS:
        state->state = TEAM_SELECTION_STAGE_CONTROL_2;
        state->rem = control_count;
        state->pointer =
            find_control_option_index(control_options, control_count, state->team2_controller, control_count - 1);
        state->pointer = clamp_control_pointer(control_options, control_count, state->pointer, state->team1_controller);
        break;
    }
    return MENU_STAGE_TEAM_SELECTION;
}

MenuStage update_team_selection_menu(
    TeamSelectionState* state, const KeyStates* keyStates, const PointerState* pointer, GameSetup* gameSetup
)
{
    const InputProfile* profile = input_profile_get_active();
    TeamControlMode control_options[3];
    const int control_count = build_control_options(profile, control_options);

    if (state->state == TEAM_SELECTION_STAGE_CONTROL_1) {
        state->rem = control_count;
        state->pointer = clamp_control_pointer(control_options, control_count, state->pointer, -1);
    } else if (state->state == TEAM_SELECTION_STAGE_CONTROL_2) {
        state->rem = control_count;
        state->pointer = clamp_control_pointer(control_options, control_count, state->pointer, state->team1_controller);
    }

    // Back button takes precedence over stage body clicks
    if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
        return step_back_team_selection(state, control_options, control_count);
    }

    // Pointer interaction for active stage
    if (state->state == TEAM_SELECTION_STAGE_TEAM_1 || state->state == TEAM_SELECTION_STAGE_TEAM_2) {
        UiScrollListSpec spec = team_list_spec(state->state, state->num_teams);
        UiScrollListResult list_res = ui_scroll_list_update(&state->scroll, &spec, pointer);
        if (list_res.hovered_index >= 0) {
            state->pointer = list_res.hovered_index;
        }
        if (list_res.clicked_index >= 0) {
            state->pointer = list_res.clicked_index;
            return confirm_team_selection_choice(state, control_options, control_count, gameSetup);
        }
    } else if (pointer && pointer->active) {
        int count = (state->state == TEAM_SELECTION_STAGE_INNINGS) ? 3 : control_count;
        for (int i = 0; i < count; i++) {
            int enabled = 1;
            if (state->state == TEAM_SELECTION_STAGE_CONTROL_2 &&
                control_conflicts((int)control_options[i], state->team1_controller)) {
                enabled = 0;
            }
            UiButtonResult res = ui_button_interact(option_button_rect(state->state, i), pointer, enabled);
            if (res.hovered && pointer->moved) {
                state->pointer = i;
            }
            if (res.clicked) {
                state->pointer = i;
                return confirm_team_selection_choice(state, control_options, control_count, gameSetup);
            }
        }
    }

    // Keyboard navigation (KEY_1 exclusive precedence over KEY_2 preserved)
    if (keyStates->released[0][KEY_1]) {
        return step_back_team_selection(state, control_options, control_count);
    } else if (keyStates->released[0][KEY_2]) {
        return confirm_team_selection_choice(state, control_options, control_count, gameSetup);
    } else if (keyStates->released[0][KEY_DOWN]) {
        if (state->state == TEAM_SELECTION_STAGE_CONTROL_2) {
            state->pointer =
                step_non_conflicting_option(control_options, control_count, state->pointer, 1, state->team1_controller);
        } else {
            state->pointer = (state->pointer + 1) % state->rem;
            if (state->state == TEAM_SELECTION_STAGE_TEAM_1 || state->state == TEAM_SELECTION_STAGE_TEAM_2) {
                UiScrollListSpec spec = team_list_spec(state->state, state->num_teams);
                ui_scroll_list_ensure_visible(&state->scroll, &spec, state->pointer);
            }
        }
    } else if (keyStates->released[0][KEY_UP]) {
        if (state->state == TEAM_SELECTION_STAGE_CONTROL_2) {
            state->pointer = step_non_conflicting_option(
                control_options, control_count, state->pointer, -1, state->team1_controller
            );
        } else {
            state->pointer = (state->pointer - 1 + state->rem) % state->rem;
            if (state->state == TEAM_SELECTION_STAGE_TEAM_1 || state->state == TEAM_SELECTION_STAGE_TEAM_2) {
                UiScrollListSpec spec = team_list_spec(state->state, state->num_teams);
                ui_scroll_list_ensure_visible(&state->scroll, &spec, state->pointer);
            }
        }
    }
    return MENU_STAGE_TEAM_SELECTION;
}

static void draw_team_scroll_list(
    const TeamSelectionState* state, const TeamData* teamData, const PointerState* pointer, const RenderState* rs
)
{
    UiScrollListSpec spec = team_list_spec(state->state, state->num_teams);
    float content_h = ui_scroll_list_content_height(&spec);

    ui_draw_panel((UiRect){spec.viewport.x - 14.0f, spec.viewport.y - 14.0f, spec.viewport.w + 28.0f,
                           spec.viewport.h + 28.0f});

    render_set_scissor_2d(rs, spec.viewport.x, spec.viewport.y, spec.viewport.w, spec.viewport.h);
    for (int i = 0; i < state->num_teams; i++) {
        UiRect row = ui_scroll_list_row_rect(&spec, &state->scroll, i);
        if (row.y + row.h < spec.viewport.y || row.y > spec.viewport.y + spec.viewport.h) {
            continue;
        }
        UiButtonResult st = ui_button_interact(row, pointer, 1);
        int light = ui_draw_row_bg(row, state->pointer == i, 0, st.hovered, st.pressed, 0);
        float tr = light ? 0.95f : 0.0f;
        float tg = light ? 0.99f : 0.0f;
        float tb = light ? 0.86f : 0.0f;

        const float text_size = 36.0f;
        const float bars_w = 196.0f;
        const float name_x = row.x + 24.0f;
        const float name_max_w = row.w - bars_w - 44.0f;
        unsigned int len = (unsigned int)strlen(teamData[i].name);
        float fitted = font_atlas_fit_size(get_font_atlas(), teamData[i].name, len, name_max_w, text_size, 18.0f);
        print_text_2d_rgba(teamData[i].name, len, name_x, row.y + (row.h - fitted) * 0.5f, fitted, tr, tg, tb, 1.0f);

        float avg_speed = 0.0f;
        float avg_power = 0.0f;
        cup_team_stat_averages(&teamData[i], &avg_speed, &avg_power);
        float bx = row.x + row.w - bars_w - 14.0f;
        ui_draw_rating_bar(bx, row.y + 15.0f, 88.0f, 13.0f, avg_speed, 5.0f, 0);
        ui_draw_rating_bar(bx + 100.0f, row.y + 15.0f, 88.0f, 13.0f, avg_power, 5.0f, 1);

        char mini[32];
        snprintf(mini, sizeof(mini), "%.1f", avg_speed);
        print_text_2d_rgba(mini, (unsigned int)strlen(mini), bx + 26.0f, row.y + 34.0f, 19.0f, tr, tg, tb, 0.85f);
        snprintf(mini, sizeof(mini), "%.1f", avg_power);
        print_text_2d_rgba(mini, (unsigned int)strlen(mini), bx + 126.0f, row.y + 34.0f, 19.0f, tr, tg, tb, 0.85f);
    }
    render_clear_scissor_2d();

    ui_draw_scrollbar(spec.viewport, content_h, spec.scrollbar_w, &state->scroll, pointer);
}

void draw_team_selection_menu(
    const TeamSelectionState* state, const TeamData* teamData, const PointerState* pointer, const RenderState* rs,
    ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);
    ui_draw_back_button(pointer);

    const InputProfile* profile = input_profile_get_active();
    TeamControlMode control_options[3];
    const int control_count = build_control_options(profile, control_options);

    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = 66.0f;
    const float subtitle_y = 198.0f;
    const float title_size = 76.0f;
    const float subtitle_size = 52.0f;
    const float button_text_size = 42.0f;

    draw_text_2d(i18n_get(STR_SETUP_TITLE), center_x, title_y, title_size, TEXT_ALIGN_CENTER);

    switch (state->state) {
    case TEAM_SELECTION_STAGE_TEAM_1:
        draw_text_2d(i18n_get(STR_TEAM_1), 540.0f, subtitle_y, subtitle_size, TEXT_ALIGN_CENTER);
        draw_team_scroll_list(state, teamData, pointer, rs);
        if (state->pointer >= 0 && state->pointer < state->num_teams) {
            ui_draw_team_scout_card(team_scout_card_rect(state->state), &teamData[state->pointer]);
        }
        break;
    case TEAM_SELECTION_STAGE_CONTROL_1: {
        int ptr = clamp_control_pointer(control_options, control_count, state->pointer, -1);
        draw_text_2d(i18n_get(STR_CONTROLLED_BY), 540.0f, subtitle_y, subtitle_size, TEXT_ALIGN_CENTER);
        for (int i = 0; i < control_count; i++) {
            ui_draw_button(
                option_button_rect(state->state, i), control_option_label(control_options[i]), button_text_size,
                UI_BTN_NORMAL, ptr == i, 1, pointer
            );
        }
        if (state->team1 >= 0 && state->team1 < state->num_teams) {
            ui_draw_team_scout_card(team_scout_card_rect(TEAM_SELECTION_STAGE_TEAM_1), &teamData[state->team1]);
        }
        break;
    }
    case TEAM_SELECTION_STAGE_TEAM_2:
        draw_text_2d(i18n_get(STR_TEAM_2), 1380.0f, subtitle_y, subtitle_size, TEXT_ALIGN_CENTER);
        draw_team_scroll_list(state, teamData, pointer, rs);
        if (state->pointer >= 0 && state->pointer < state->num_teams) {
            ui_draw_team_scout_card(team_scout_card_rect(state->state), &teamData[state->pointer]);
        }
        break;
    case TEAM_SELECTION_STAGE_CONTROL_2: {
        int ptr = clamp_control_pointer(control_options, control_count, state->pointer, state->team1_controller);
        draw_text_2d(i18n_get(STR_CONTROLLED_BY), 1380.0f, subtitle_y, subtitle_size, TEXT_ALIGN_CENTER);
        for (int i = 0; i < control_count; i++) {
            int enabled = !control_conflicts((int)control_options[i], state->team1_controller);
            ui_draw_button(
                option_button_rect(state->state, i), control_option_label(control_options[i]), button_text_size,
                UI_BTN_NORMAL, enabled && ptr == i, enabled, pointer
            );
        }
        if (state->team2 >= 0 && state->team2 < state->num_teams) {
            ui_draw_team_scout_card(team_scout_card_rect(TEAM_SELECTION_STAGE_TEAM_2), &teamData[state->team2]);
        }
        break;
    }
    case TEAM_SELECTION_STAGE_INNINGS: {
        const char* opts[3] = {"1", "2", "4"};
        draw_text_2d(i18n_get(STR_INNINGS_PER_PERIOD), center_x, subtitle_y, subtitle_size, TEXT_ALIGN_CENTER);
        for (int i = 0; i < 3; i++) {
            ui_draw_button(
                option_button_rect(state->state, i), opts[i], button_text_size, UI_BTN_NORMAL, state->pointer == i, 1,
                pointer
            );
        }
        break;
    }
    }

    draw_menu_key_hint_2d(VIRTUAL_HEIGHT * 0.93f);
}
