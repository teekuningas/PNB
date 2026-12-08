#include "batting_order_menu.h"
#include <stdio.h>
#include <string.h>
#include "render.h"
#include "display.h"
#include "font.h"
#include "player_utils.h"
#include "i18n.h"
#include "input_profile.h"
#include "key_config.h"
#include "key_states.h"
#include "session.h"
#include "menu_types.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "ui_layout.h"

static UiRect batting_order_panel_rect(void)
{
    return (UiRect){210.0f, 198.0f, 1500.0f, 622.0f};
}

static UiRect batting_order_row_rect(int index)
{
    return (UiRect){234.0f, 260.0f + (float)index * 45.0f, 1452.0f, 41.0f};
}

static UiRect batting_order_continue_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 440.0f) * 0.5f, 842.0f, 440.0f, 68.0f};
}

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

static MenuStage
confirm_batting_order(const BattingOrderState* state, MenuStage currentStage, MenuMode menuMode, GameSetup* gameSetup)
{
    if (currentStage == MENU_STAGE_BATTING_ORDER_1) {
        memcpy(gameSetup->team1_batting_order, state->batting_order, sizeof(state->batting_order));
        return MENU_STAGE_BATTING_ORDER_2;
    }
    memcpy(gameSetup->team2_batting_order, state->batting_order, sizeof(state->batting_order));
    if (menuMode == MENU_ENTRY_NORMAL || menuMode == MENU_ENTRY_SUPER_INNING) {
        return MENU_STAGE_HUTUNKEITTO;
    }
    return MENU_STAGE_GO_TO_GAME;
}

static MenuStage handle_batting_order_back(
    BattingOrderState* state, MenuStage currentStage, MenuMode menuMode, int is_cup_game, const GameSetup* gameSetup
)
{
    if (state->mark != 0) {
        state->mark = 0;
    } else if (currentStage == MENU_STAGE_BATTING_ORDER_2 && !team_is_ai(gameSetup->team1_control)) {
        return MENU_STAGE_BATTING_ORDER_1;
    } else if (menuMode == MENU_ENTRY_NORMAL) {
        return is_cup_game ? MENU_STAGE_CUP : MENU_STAGE_TEAM_SELECTION;
    }
    return currentStage;
}

static void toggle_or_swap_slot(BattingOrderState* state, int slot_one_based)
{
    if (state->mark == 0) {
        state->mark = slot_one_based;
    } else if (state->mark == slot_one_based) {
        state->mark = 0;
    } else {
        int temp = state->batting_order[slot_one_based - 1];
        state->batting_order[slot_one_based - 1] = state->batting_order[state->mark - 1];
        state->batting_order[state->mark - 1] = temp;
        state->mark = 0;
    }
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
    BattingOrderState* state, const KeyStates* keyStates, const PointerState* pointer, MenuStage currentStage,
    MenuMode menuMode, int is_cup_game, GameSetup* gameSetup
)
{
    if (team_is_ai(state->player_control)) {
        return confirm_batting_order(state, currentStage, menuMode, gameSetup);
    }

    if (pointer && pointer->active) {
        if ((state->can_go_back || state->mark != 0) && ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            return handle_batting_order_back(state, currentStage, menuMode, is_cup_game, gameSetup);
        }

        UiButtonResult cont = ui_button_interact(batting_order_continue_rect(), pointer, 1);
        if (cont.hovered && pointer->moved) {
            state->pointer = 0;
        }
        if (cont.clicked) {
            state->pointer = 0;
            return confirm_batting_order(state, currentStage, menuMode, gameSetup);
        }

        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            UiButtonResult row_res = ui_button_interact(batting_order_row_rect(i), pointer, 1);
            if (row_res.hovered && pointer->moved) {
                state->pointer = i + 1;
            }
            if (row_res.clicked) {
                state->pointer = i + 1;
                toggle_or_swap_slot(state, i + 1);
                return currentStage;
            }
        }
    }

    if (keyStates->released[state->player_control][KEY_1]) {
        return handle_batting_order_back(state, currentStage, menuMode, is_cup_game, gameSetup);
    } else if (keyStates->released[state->player_control][KEY_2]) {
        if (state->pointer == 0) {
            return confirm_batting_order(state, currentStage, menuMode, gameSetup);
        }
        toggle_or_swap_slot(state, state->pointer);
    } else if (keyStates->released[state->player_control][KEY_DOWN]) {
        state->pointer = (state->pointer + 1) % state->rem;
    } else if (keyStates->released[state->player_control][KEY_UP]) {
        state->pointer = (state->pointer + state->rem - 1) % state->rem;
    }

    return currentStage;
}

void draw_batting_order_menu(
    const BattingOrderState* state, MenuStage currentStage, const MatchTeams* teams, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    if (team_is_ai(state->player_control)) {
        return;
    }

    if (state->can_go_back || state->mark != 0) {
        ui_draw_back_button(pointer);
    }

    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = 44.0f;
    const float subtitle_y = 128.0f;
    const float headers_y = 216.0f;
    const float title_size = 66.0f;
    const float subtitle_size = 44.0f;
    const float header_size = 30.0f;
    const float text_size = 31.0f;

    const float col_number_x = 264.0f;
    const float col_name_x = 342.0f;
    const float col_speed_x = 960.0f;
    const float col_power_x = 1230.0f;
    const float col_badge_x = 1485.0f;
    const float name_max_width = (col_speed_x - 36.0f) - col_name_x;

    draw_text_2d(i18n_get(STR_BATTING_ORDER_TITLE), center_x, title_y, title_size, TEXT_ALIGN_CENTER);

    char subtitle[128];
    const int slot = (currentStage == MENU_STAGE_BATTING_ORDER_1) ? 0 : 1;
    format_team_label(teams, slot, i18n_get_language(), subtitle, sizeof(subtitle));
    draw_text_2d_fit(subtitle, center_x, subtitle_y, VIRTUAL_WIDTH - 360.0f, subtitle_size, TEXT_ALIGN_CENTER);

    ui_draw_panel(batting_order_panel_rect());

    draw_text_2d(i18n_get(STR_COL_NAME), col_name_x, headers_y, header_size, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_SPEED), col_speed_x, headers_y, header_size, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_POWER), col_power_x, headers_y, header_size, TEXT_ALIGN_LEFT);

    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        UiRect row = batting_order_row_rect(i);
        UiButtonResult st = ui_button_interact(row, pointer, 1);
        int is_focused = (state->pointer == i + 1);
        int is_marked = (state->mark == i + 1);
        int light = ui_draw_row_bg(row, is_focused, is_marked, st.hovered, st.pressed, 0);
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

        int player_index = state->batting_order[i];
        print_text_2d_rgba(
            num_str, (unsigned int)strlen(num_str), col_number_x, row_text_y, text_size, tr, tg, tb, 1.0f
        );

        const char* pname = state->players[player_index].name;
        unsigned int plen = (unsigned int)strlen(pname);
        float fitted = font_atlas_fit_size(get_font_atlas(), pname, plen, name_max_width, text_size, 18.0f);
        print_text_2d_rgba(pname, plen, col_name_x, row.y + (row.h - fitted) * 0.5f, fitted, tr, tg, tb, 1.0f);

        char stat_str[16];
        int spd = state->players[player_index].speed;
        int pwr = state->players[player_index].power;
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

        if (is_marked) {
            const char* badge = i18n_get(STR_UI_SWAPPING);
            unsigned int blen = (unsigned int)strlen(badge);
            float bf = font_atlas_fit_size(get_font_atlas(), badge, blen, 180.0f, 24.0f, 16.0f);
            print_text_2d_rgba(badge, blen, col_badge_x, row.y + (row.h - bf) * 0.5f, bf, 0.11f, 0.17f, 0.08f, 0.92f);
        }
    }

    ui_draw_button(
        batting_order_continue_rect(), i18n_get(STR_CONTINUE), 40.0f, UI_BTN_PRIMARY, state->pointer == 0, 1, pointer
    );

    const InputProfile* profile = input_profile_get_active();
    if (profile->pad_device[0] == INPUT_DEVICE_TOUCH) {
        draw_text_2d_fit(
            i18n_get(STR_UI_TOUCH_SWAP_HINT), center_x, VIRTUAL_HEIGHT * 0.945f, VIRTUAL_WIDTH - 120.0f, 24.0f,
            TEXT_ALIGN_CENTER
        );
    } else {
        const KeyBindings* bindings = key_config_get_active();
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
        draw_text_2d_fit(hint, center_x, VIRTUAL_HEIGHT * 0.945f, VIRTUAL_WIDTH - 120.0f, 24.0f, TEXT_ALIGN_CENTER);
    }
}
