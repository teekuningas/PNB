#include "batting_order_menu.h"
#include <stdio.h>
#include <string.h>
#include "render.h"
#include "display.h"
#include "player_utils.h"
#include "i18n.h"
#include "input_profile.h"
#include "key_config.h"
#include "key_states.h"
#include "session.h"
#include "menu_types.h"
#include "menu_helpers.h"

static int is_valid_batting_order(const int* order)
{
    if (order == NULL) return 0;
    const int n = PLAYERS_IN_TEAM + JOKER_COUNT;
    int seen[PLAYERS_IN_TEAM + JOKER_COUNT] = {0};
    for (int i = 0; i < n; i++) {
        if (order[i] < 0 || order[i] >= n || seen[order[i]]) {
            return 0;
        }
        seen[order[i]] = 1;
    }
    return 1;
}

static void copy_utf8_safe(char* dst, size_t dst_size, const char* src)
{
    if (dst == NULL || dst_size == 0) return;
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t len = strlen(src);
    if (len < dst_size) {
        memcpy(dst, src, len + 1);
        return;
    }
    size_t cut = dst_size - 1;
    // Step back past any incomplete multi-byte UTF-8 sequence at the truncation boundary.
    while (cut > 0 && ((unsigned char)src[cut] & 0xC0u) == 0x80u) {
        cut--;
    }
    memcpy(dst, src, cut);
    dst[cut] = '\0';
}

void init_batting_order_state(
    BattingOrderState* state, int team_index, TeamControlMode player_control, const StateInfo* stateInfo,
    const int* initial_order
)
{
    state->pointer = 0;
    state->rem = 13; // 12 players + "Continue"
    state->mark = 0;
    state->can_go_back = 0;
    state->team_index = team_index;
    state->player_control = player_control;
    int use_custom = is_valid_batting_order(initial_order);
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        state->batting_order[i] = use_custom ? initial_order[i] : i;
        copy_utf8_safe(
            state->players[i].name, sizeof(state->players[i].name), stateInfo->team_data[team_index].players[i].name
        );
        state->players[i].speed = stateInfo->team_data[team_index].players[i].speed;
        state->players[i].power = stateInfo->team_data[team_index].players[i].power;
    }
}

MenuStage update_batting_order_menu(
    BattingOrderState* state, const KeyStates* keyStates, MenuStage currentStage, MenuMode menuMode, int is_cup_game,
    GameSetup* gameSetup
)
{
    if (team_is_ai(state->player_control)) {
        if (currentStage == MENU_STAGE_BATTING_ORDER_1) {
            memcpy(gameSetup->team1_batting_order, state->batting_order, sizeof(state->batting_order));
            return MENU_STAGE_BATTING_ORDER_2;
        } else { // Batting order 2
            memcpy(gameSetup->team2_batting_order, state->batting_order, sizeof(state->batting_order));
            if (menuMode == MENU_ENTRY_NORMAL || menuMode == MENU_ENTRY_SUPER_INNING) {
                return MENU_STAGE_HUTUNKEITTO;
            } else { // MENU_ENTRY_INTER_PERIOD
                return MENU_STAGE_GO_TO_GAME;
            }
        }
    }

    if (keyStates->released[state->player_control][KEY_1]) {
        if (state->mark != 0) {
            state->mark = 0;
        } else if (currentStage == MENU_STAGE_BATTING_ORDER_2 && !team_is_ai(gameSetup->team1_control)) {
            return MENU_STAGE_BATTING_ORDER_1;
        } else if (menuMode == MENU_ENTRY_NORMAL) {
            return is_cup_game ? MENU_STAGE_CUP : MENU_STAGE_TEAM_SELECTION;
        }
    } else if (keyStates->released[state->player_control][KEY_2]) {
        if (state->pointer == 0) { // "Continue"
            if (currentStage == MENU_STAGE_BATTING_ORDER_1) {
                memcpy(gameSetup->team1_batting_order, state->batting_order, sizeof(state->batting_order));
                return MENU_STAGE_BATTING_ORDER_2;
            } else { // Batting order 2
                memcpy(gameSetup->team2_batting_order, state->batting_order, sizeof(state->batting_order));
                if (menuMode == MENU_ENTRY_NORMAL || menuMode == MENU_ENTRY_SUPER_INNING) {
                    return MENU_STAGE_HUTUNKEITTO;
                } else { // MENU_ENTRY_INTER_PERIOD
                    return MENU_STAGE_GO_TO_GAME;
                }
            }
        } else {
            if (state->mark == 0) {
                state->mark = state->pointer;
            } else {
                int temp = state->batting_order[state->pointer - 1];
                state->batting_order[state->pointer - 1] = state->batting_order[state->mark - 1];
                state->batting_order[state->mark - 1] = temp;
                state->mark = 0;
            }
        }
    } else if (keyStates->released[state->player_control][KEY_DOWN]) {
        state->pointer = (state->pointer + 1) % state->rem;
    } else if (keyStates->released[state->player_control][KEY_UP]) {
        state->pointer = (state->pointer + state->rem - 1) % state->rem;
    }

    return currentStage;
}

void draw_batting_order_menu(
    const BattingOrderState* state, MenuStage currentStage, const MatchTeams* teams, const RenderState* rs,
    ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    if (team_is_ai(
            state->player_control
        )) { // AI auto-advances on the next tick; keep backdrop instead of flashing black
        return;
    }

    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = VIRTUAL_HEIGHT * 0.05f;
    const float subtitle_y = VIRTUAL_HEIGHT * 0.135f;
    const float headers_y = VIRTUAL_HEIGHT * 0.23f;
    const float list_start_y = VIRTUAL_HEIGHT * 0.29f;
    const float option_spacing = VIRTUAL_HEIGHT * 0.044f;
    const float continue_y = VIRTUAL_HEIGHT * 0.855f;
    const float title_size = VIRTUAL_HEIGHT * 0.068f;
    const float subtitle_size = VIRTUAL_HEIGHT * 0.048f;
    const float text_size = VIRTUAL_HEIGHT * 0.035f;
    const float arrow_size = VIRTUAL_HEIGHT * 0.052f;
    const float col_number_x = VIRTUAL_WIDTH * 0.22f;
    const float col_name_x = VIRTUAL_WIDTH * 0.28f;
    const float col_speed_center_x = VIRTUAL_WIDTH * 0.63f;
    const float col_power_center_x = VIRTUAL_WIDTH * 0.74f;
    const float name_max_width = (col_speed_center_x - 80.0f) - col_name_x;

    draw_text_2d(i18n_get(STR_BATTING_ORDER_TITLE), center_x, title_y, title_size, TEXT_ALIGN_CENTER);

    char subtitle[128];
    const int slot = (currentStage == MENU_STAGE_BATTING_ORDER_1) ? 0 : 1;
    format_team_label(teams, slot, i18n_get_language(), subtitle, sizeof(subtitle));
    draw_text_2d_fit(subtitle, center_x, subtitle_y, VIRTUAL_WIDTH - 120.0f, subtitle_size, TEXT_ALIGN_CENTER);

    draw_text_2d(i18n_get(STR_COL_NAME), col_name_x, headers_y, text_size, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_SPEED), col_speed_center_x, headers_y, text_size, TEXT_ALIGN_CENTER);
    draw_text_2d(i18n_get(STR_COL_POWER), col_power_center_x, headers_y, text_size, TEXT_ALIGN_CENTER);

    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        float row_y = list_start_y + (float)i * option_spacing;
        char num_str[8];
        if (i < PLAYERS_IN_TEAM) {
            snprintf(num_str, sizeof(num_str), "%d.", i + 1);
        } else {
            snprintf(num_str, sizeof(num_str), "%s", i18n_get(STR_JOKER_SHORT));
        }
        int player_index = state->batting_order[i];
        draw_text_2d(num_str, col_number_x, row_y, text_size, TEXT_ALIGN_LEFT);
        draw_text_2d_fit(
            state->players[player_index].name, col_name_x, row_y, name_max_width, text_size, TEXT_ALIGN_LEFT
        );

        char stat_str[16];
        snprintf(stat_str, sizeof(stat_str), "%d", state->players[player_index].speed);
        draw_text_2d(stat_str, col_speed_center_x, row_y, text_size, TEXT_ALIGN_CENTER);
        snprintf(stat_str, sizeof(stat_str), "%d", state->players[player_index].power);
        draw_text_2d(stat_str, col_power_center_x, row_y, text_size, TEXT_ALIGN_CENTER);
    }

    const char* continue_label = i18n_get(STR_CONTINUE);
    draw_text_2d(continue_label, center_x, continue_y, subtitle_size, TEXT_ALIGN_CENTER);

    float arrow_y;
    float current_arrow_x;
    if (state->pointer == 0) {
        arrow_y = continue_y - (arrow_size - subtitle_size) * 0.5f;
        current_arrow_x = menu_arrow_x_for_centered(center_x, continue_label, subtitle_size, 30.0f);
    } else {
        arrow_y = list_start_y + (float)(state->pointer - 1) * option_spacing - (arrow_size - text_size) * 0.5f;
        current_arrow_x = col_power_center_x + VIRTUAL_WIDTH * 0.06f;
    }
    draw_menu_arrow_2d(rm, current_arrow_x, arrow_y, arrow_size);

    if (state->mark != 0) {
        float marked_arrow_y =
            list_start_y + (float)(state->mark - 1) * option_spacing - (arrow_size - text_size) * 0.5f;
        float marked_arrow_x = col_power_center_x + VIRTUAL_WIDTH * 0.06f;
        draw_menu_arrow_2d(rm, marked_arrow_x, marked_arrow_y, arrow_size);
    }

    const KeyBindings* bindings = key_config_get_active();
    const InputProfile* profile = input_profile_get_active();
    const Language lang = i18n_get_language();
    const int pad_idx = (state->player_control == CONTROL_PLAYER_2) ? 1 : 0;
    char dir_buf[64];
    char hint[192];
    input_profile_format_directions(profile, bindings, pad_idx, lang, 1, dir_buf, sizeof(dir_buf));
    if (state->can_go_back) {
        snprintf(
            hint, sizeof(hint), i18n_get(STR_BATTING_ORDER_BACK_HINT_FMT), dir_buf,
            input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_ACTION, lang),
            input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_SECOND_ACTION, lang)
        );
    } else {
        snprintf(
            hint, sizeof(hint), i18n_get(STR_BATTING_ORDER_HINT_FMT), dir_buf,
            input_profile_control_label(profile, bindings, pad_idx, INPUT_CONTROL_ACTION, lang)
        );
    }
    draw_text_2d_fit(hint, center_x, VIRTUAL_HEIGHT * 0.94f, VIRTUAL_WIDTH - 120.0f, 24.0f, TEXT_ALIGN_CENTER);
}
