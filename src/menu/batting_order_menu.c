#include "batting_order_menu.h"
#include <stdio.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "render.h"
#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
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

static UiRect batting_order_item_rect(int item)
{
    return (item == BATTING_ORDER_FOCUS_CONTINUE) ? batting_order_continue_rect() : batting_order_row_rect(item);
}

static void batting_order_focus_items(UiFocusItem items[BATTING_ORDER_FOCUS_COUNT])
{
    for (int i = 0; i < BATTING_ORDER_FOCUS_COUNT; i++) {
        items[i] = (UiFocusItem){batting_order_item_rect(i), 1};
    }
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

void enter_batting_order(BattingOrderState* state, int team, const GameSetup* setup, const TeamData* rosters)
{
    const GameSetupTeam* side = &setup->teams[team];
    const TeamData* club = &rosters[side->club];
    state->focus = BATTING_ORDER_FOCUS_CONTINUE; // the order the team brings is ready to play
    state->mark = -1;
    state->team = team;
    state->control = side->control;
    const int use_setup = is_valid_batting_order(side->batting_order);
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        state->batting_order[i] = use_setup ? side->batting_order[i] : i;
        copy_utf8_safe(state->players[i].name, sizeof(state->players[i].name), club->players[i].name);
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
    if (item == BATTING_ORDER_FOCUS_CONTINUE) return SCREEN_DONE;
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

ScreenResult
update_batting_order_menu(BattingOrderState* state, const KeyStates* keyStates, const PointerState* pointer)
{
    UiFocusItem items[BATTING_ORDER_FOCUS_COUNT];
    batting_order_focus_items(items);

    const UiNav nav = ui_nav_from_pad(keyStates, state->control);
    if (nav.back) return batting_order_back(state);
    const int chosen = ui_focus_chosen(items, BATTING_ORDER_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return batting_order_activate(state, chosen);
    state->focus = ui_focus_neighbor(items, BATTING_ORDER_FOCUS_COUNT, state->focus, ui_nav_dir(&nav));
    return SCREEN_STAY;
}

void draw_batting_order_menu(
    const BattingOrderState* state, const MatchTeams* teams, const PointerState* pointer, const RenderState* rs,
    ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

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
    format_team_label(teams, state->team, i18n_get_language(), subtitle, sizeof(subtitle));
    draw_text_2d_fit(subtitle, center_x, subtitle_y, VIRTUAL_WIDTH - 360.0f, subtitle_size, TEXT_ALIGN_CENTER);

    ui_draw_panel(batting_order_panel_rect());

    draw_text_2d(i18n_get(STR_COL_NAME), col_name_x, headers_y, header_size, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_SPEED), col_speed_x, headers_y, header_size, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_POWER), col_power_x, headers_y, header_size, TEXT_ALIGN_LEFT);

    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        UiRect row = batting_order_row_rect(i);
        UiButtonResult st = ui_button_interact(row, pointer, 1);
        int is_focused = (state->focus == i);
        int is_marked = (state->mark == i);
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
        batting_order_continue_rect(), i18n_get(STR_CONTINUE), 40.0f, UI_BTN_PRIMARY,
        state->focus == BATTING_ORDER_FOCUS_CONTINUE, 1, pointer
    );

    draw_text_2d_fit(
        i18n_get(STR_UI_TOUCH_SWAP_HINT), center_x, VIRTUAL_HEIGHT * 0.945f, VIRTUAL_WIDTH - 120.0f, 24.0f,
        TEXT_ALIGN_CENTER
    );
}
