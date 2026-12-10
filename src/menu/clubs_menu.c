#include "clubs_menu.h"

#include <stdio.h>
#include <string.h>
#include "season.h"
#include "display.h"
#include "fill_player_data.h"
#include "font.h"
#include "i18n.h"
#include "kit_atlas.h"
#include "menu_helpers.h"
#include "platform.h"
#include "ui_draw.h"
#include "ui_layout.h"

#define CLUBS_PALETTE_COUNT 18
#define CLUBS_PALETTE_COLS 6
#define CLUBS_NAME_MAX_CHARS 18

static const KitColor CLUBS_PALETTE[CLUBS_PALETTE_COUNT] = {
    {248, 248, 248}, // Crisp White
    {198, 204, 212}, // Silver
    {62, 68, 76}, // Slate Charcoal
    {26, 26, 30}, // Jet Black
    {212, 28, 44}, // Crimson Red
    {136, 18, 36}, // Burgundy
    {232, 100, 20}, // Vibrant Orange
    {240, 196, 25}, // Bright Gold
    {240, 226, 34}, // Meadow Yellow
    {97, 64, 10}, // Chestnut Brown
    {21, 120, 60}, // Forest Green
    {28, 154, 126}, // Emerald Teal
    {24, 136, 184}, // Sky Teal
    {29, 98, 216}, // Cobalt Blue
    {22, 72, 154}, // Royal Blue
    {18, 38, 84}, // Deep Navy
    {91, 0, 143}, // Deep Purple
    {196, 46, 132}, // Magenta Rose
};

static UiRect clubs_reset_rect(void)
{
    return (UiRect){1496.0f, 36.0f, 328.0f, 62.0f};
}

static UiRect clubs_left_panel_rect(void)
{
    return (UiRect){84.0f, 132.0f, 540.0f, 848.0f};
}

static UiScrollListSpec clubs_list_spec(int num_teams)
{
    UiRect p = clubs_left_panel_rect();
    return (UiScrollListSpec){
        .viewport = {p.x + 18.0f, p.y + 18.0f, p.w - 36.0f, p.h - 110.0f},
        .item_count = num_teams,
        .row_height = 56.0f,
        .row_gap = 6.0f,
        .scrollbar_w = 16.0f,
    };
}

static UiRect clubs_new_btn_rect(void)
{
    UiRect p = clubs_left_panel_rect();
    return (UiRect){p.x + 18.0f, p.y + p.h - 74.0f, 316.0f, 56.0f};
}

static UiRect clubs_delete_btn_rect(void)
{
    UiRect p = clubs_left_panel_rect();
    return (UiRect){p.x + 346.0f, p.y + p.h - 74.0f, 176.0f, 56.0f};
}

static UiTabStripSpec clubs_tab_spec(void)
{
    return (UiTabStripSpec){
        .bounds = {652.0f, 132.0f, 1184.0f, 58.0f},
        .count = 2,
        .gap = 12.0f,
    };
}

static UiRect clubs_workspace_rect(void)
{
    return (UiRect){652.0f, 204.0f, 1184.0f, 776.0f};
}

static UiRect clubs_name_field_rect(void)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 28.0f, w.y + 62.0f, 540.0f, 58.0f};
}

static UiRect clubs_pattern_pill_rect(int idx)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 28.0f + (float)idx * 172.0f, w.y + 186.0f, 160.0f, 50.0f};
}

static UiRect clubs_pants_stripe_rect(void)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 28.0f, w.y + 248.0f, 290.0f, 46.0f};
}

static UiRect clubs_part_pill_rect(int idx)
{
    UiRect w = clubs_workspace_rect();
    int row = idx / 3;
    int col = idx % 3;
    return (UiRect){w.x + 28.0f + (float)col * 228.0f, w.y + 342.0f + (float)row * 56.0f, 214.0f, 48.0f};
}

static UiRect clubs_swatch_rect(int idx)
{
    UiRect w = clubs_workspace_rect();
    int row = idx / CLUBS_PALETTE_COLS;
    int col = idx % CLUBS_PALETTE_COLS;
    return (UiRect){w.x + 28.0f + (float)col * 114.0f, w.y + 492.0f + (float)row * 82.0f, 98.0f, 68.0f};
}

static UiRect clubs_preview_card_rect(void)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 748.0f, w.y + 148.0f, 408.0f, 594.0f};
}

static UiRect clubs_roster_row_rect(int idx)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 24.0f, w.y + 66.0f + (float)idx * 57.0f, w.w - 48.0f, 51.0f};
}

static UiRect clubs_roster_name_rect(int idx)
{
    UiRect r = clubs_roster_row_rect(idx);
    return (UiRect){r.x + 58.0f, r.y + 5.0f, 360.0f, r.h - 10.0f};
}

static UiRect clubs_roster_pip_rect(int row_idx, int is_power, int val_1_to_5)
{
    UiRect r = clubs_roster_row_rect(row_idx);
    float base_x = is_power ? (r.x + 724.0f) : (r.x + 448.0f);
    return (UiRect){base_x + (float)(val_1_to_5 - 1) * 48.0f, r.y + 9.0f, 42.0f, r.h - 18.0f};
}

static UiRect clubs_roster_move_rect(int row_idx, int down)
{
    UiRect r = clubs_roster_row_rect(row_idx);
    float x = down ? (r.x + r.w - 52.0f) : (r.x + r.w - 102.0f);
    return (UiRect){x, r.y + 7.0f, 44.0f, r.h - 14.0f};
}

static KitColor* kit_part_ptr(TeamKit* kit, int part)
{
    switch (part) {
    case 0:
        return &kit->jersey;
    case 1:
        return &kit->jersey_stripe;
    case 2:
        return &kit->sleeves;
    case 3:
        return &kit->pants;
    case 4:
        return &kit->pants_panel;
    default:
        return &kit->helmet;
    }
}

static KitColor kit_part_value(const TeamKit* kit, int part)
{
    switch (part) {
    case 0:
        return kit->jersey;
    case 1:
        return kit->jersey_stripe;
    case 2:
        return kit->sleeves;
    case 3:
        return kit->pants;
    case 4:
        return kit->pants_panel;
    default:
        return kit->helmet;
    }
}

static void persist_catalog(const StateInfo* stateInfo, ClubsMenuState* state)
{
    char teams_dir[PATH_MAX];
    char save_path[PATH_MAX];
    if (platform_ensure_teams_dir() == 0 && platform_get_teams_dir(teams_dir, sizeof(teams_dir)) == 0) {
        int n = snprintf(save_path, sizeof(save_path), "%s/teams.xml", teams_dir);
        if (n > 0 && (size_t)n < sizeof(save_path)) {
            if (save_teams_to_xml(stateInfo->team_data, stateInfo->num_teams, save_path) == 0) {
                platform_sync_saves();
                state->saved_flash = 90;
            }
        }
    }
}

static void commit_text_edit(ClubsMenuState* state, StateInfo* stateInfo)
{
    if (state->editing_target == 0 || !stateInfo || !stateInfo->team_data || state->selected_club < 0 ||
        state->selected_club >= stateInfo->num_teams) {
        state->editing_target = 0;
        return;
    }

    // Trim leading/trailing spaces before committing; ignore empty strings safely.
    const char* s = state->edit_buf;
    while (*s == ' ')
        s++;
    char clean[32];
    snprintf(clean, sizeof(clean), "%s", s);
    size_t len = strlen(clean);
    while (len > 0u && clean[len - 1u] == ' ') {
        clean[--len] = '\0';
    }

    TeamData* club = &stateInfo->team_data[state->selected_club];
    if (len > 0u) {
        if (state->editing_target == 1) {
            if (team_catalog_set_club_name(club, clean) == 0) {
                persist_catalog(stateInfo, state);
            }
        } else if (state->editing_target == 2 && state->selected_player >= 0 &&
                   state->selected_player < club->num_players) {
            if (team_catalog_set_player_name(&club->players[state->selected_player], clean) == 0) {
                club->is_custom = 1;
                persist_catalog(stateInfo, state);
            }
        }
    }
    state->editing_target = 0;
}

static void begin_text_edit(ClubsMenuState* state, int target, const char* initial)
{
    state->editing_target = target;
    snprintf(state->edit_buf, sizeof(state->edit_buf), "%s", initial ? initial : "");
    state->confirm_delete = 0;
    state->confirm_reset = 0;
}

static void swap_club_players(TeamData* club, int a, int b)
{
    if (!club || !club->players || a < 0 || b < 0 || a >= club->num_players || b >= club->num_players || a == b) return;
    PlayerData tmp = club->players[a];
    club->players[a] = club->players[b];
    club->players[b] = tmp;
    club->is_custom = 1;
}

void init_clubs_menu(ClubsMenuState* state, int num_teams)
{
    if (!state) return;
    memset(state, 0, sizeof(*state));
    if (num_teams <= 0) state->selected_club = 0;
}

int clubs_menu_is_capturing(const ClubsMenuState* state)
{
    return (state != NULL && state->editing_target != 0) ? 1 : 0;
}

MenuStage update_clubs_menu(
    ClubsMenuState* state, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer,
    const RawInputState* raw
)
{
    if (!state || !stateInfo || !keyStates) return MENU_STAGE_FRONT;
    if (state->saved_flash > 0) state->saved_flash--;

    if (stateInfo->num_teams <= 0 || !stateInfo->team_data) {
        return MENU_STAGE_FRONT;
    }
    if (state->selected_club >= stateInfo->num_teams) state->selected_club = stateInfo->num_teams - 1;
    if (state->selected_club < 0) state->selected_club = 0;

    TeamData* club = &stateInfo->team_data[state->selected_club];

    // Active text editing captures raw typing; Enter or click commits, Escape cancels.
    if (state->editing_target != 0) {
        if (raw) {
            if (raw->cancel_pressed) {
                state->editing_target = 0;
                return MENU_STAGE_CLUBS;
            }
            if (raw->confirm_pressed) {
                commit_text_edit(state, stateInfo);
                return MENU_STAGE_CLUBS;
            }
            raw_input_edit_text(state->edit_buf, sizeof(state->edit_buf), CLUBS_NAME_MAX_CHARS, raw);
        }
        if (pointer && pointer->active && pointer->released) {
            commit_text_edit(state, stateInfo);
        }
        return MENU_STAGE_CLUBS;
    }

    // Scrollable club list on the left.
    UiScrollListSpec list_spec = clubs_list_spec(stateInfo->num_teams);
    UiScrollListResult list_res = ui_scroll_list_update(&state->club_scroll, &list_spec, pointer);
    if (list_res.clicked_index >= 0 && list_res.clicked_index < stateInfo->num_teams) {
        state->selected_club = list_res.clicked_index;
        state->focus_pane = 0;
        state->confirm_delete = 0;
        state->confirm_reset = 0;
        return MENU_STAGE_CLUBS;
    }

    if (pointer && pointer->active) {
        if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            return MENU_STAGE_FRONT;
        }

        // Top-right Reset Defaults (2-click safety confirmation).
        if (ui_button_interact(clubs_reset_rect(), pointer, 1).clicked) {
            if (state->confirm_reset) {
                char teams_dir[PATH_MAX];
                const char* dir = (platform_get_teams_dir(teams_dir, sizeof(teams_dir)) == 0) ? teams_dir : NULL;
                if (team_catalog_reset_defaults(stateInfo, "data/teams.xml", dir) == 0) {
                    platform_sync_saves();
                    state->selected_club = 0;
                    memset(&state->club_scroll, 0, sizeof(state->club_scroll));
                    state->saved_flash = 90;
                }
                state->confirm_reset = 0;
            } else {
                state->confirm_reset = 1;
                state->confirm_delete = 0;
            }
            return MENU_STAGE_CLUBS;
        }

        // Left panel actions: + New Club and Delete.
        if (ui_button_interact(clubs_new_btn_rect(), pointer, stateInfo->num_teams < MAX_LOADED_TEAMS).clicked) {
            int added = team_catalog_add_clone(stateInfo, state->selected_club);
            if (added >= 0) {
                state->selected_club = added;
                UiScrollListSpec updated_spec = clubs_list_spec(stateInfo->num_teams);
                ui_scroll_list_ensure_visible(&state->club_scroll, &updated_spec, added);
                persist_catalog(stateInfo, state);
            }
            state->confirm_delete = 0;
            state->confirm_reset = 0;
            return MENU_STAGE_CLUBS;
        }
        if (ui_button_interact(clubs_delete_btn_rect(), pointer, stateInfo->num_teams > 2).clicked) {
            if (state->confirm_delete) {
                if (team_catalog_remove_at(stateInfo, state->selected_club) == 0) {
                    if (state->selected_club >= stateInfo->num_teams) state->selected_club = stateInfo->num_teams - 1;
                    persist_catalog(stateInfo, state);
                }
                state->confirm_delete = 0;
            } else {
                state->confirm_delete = 1;
                state->confirm_reset = 0;
            }
            return MENU_STAGE_CLUBS;
        }

        // Workspace tab strip.
        UiTabStripSpec tabs = clubs_tab_spec();
        int clicked_tab = ui_tab_strip_update(&tabs, pointer);
        if (clicked_tab >= 0 && clicked_tab < 2) {
            state->active_tab = clicked_tab;
            state->focus_pane = 1;
            state->confirm_delete = 0;
            state->confirm_reset = 0;
            return MENU_STAGE_CLUBS;
        }

        if (state->active_tab == 0) {
            if (ui_button_interact(clubs_name_field_rect(), pointer, 1).clicked) {
                begin_text_edit(state, 1, club->name);
                return MENU_STAGE_CLUBS;
            }
            for (int p = 0; p < 4; p++) {
                if (ui_button_interact(clubs_pattern_pill_rect(p), pointer, 1).clicked) {
                    club->kit.pattern = (KitPattern)p;
                    club->is_custom = 1;
                    persist_catalog(stateInfo, state);
                    return MENU_STAGE_CLUBS;
                }
            }
            if (ui_button_interact(clubs_pants_stripe_rect(), pointer, 1).clicked) {
                club->kit.pants_pinstripe = club->kit.pants_pinstripe ? 0 : 1;
                club->is_custom = 1;
                persist_catalog(stateInfo, state);
                return MENU_STAGE_CLUBS;
            }
            for (int part = 0; part < 6; part++) {
                if (ui_button_interact(clubs_part_pill_rect(part), pointer, 1).clicked) {
                    state->kit_part = part;
                    state->focus_pane = 1;
                    return MENU_STAGE_CLUBS;
                }
            }
            for (int c = 0; c < CLUBS_PALETTE_COUNT; c++) {
                if (ui_button_interact(clubs_swatch_rect(c), pointer, 1).clicked) {
                    KitColor* dst = kit_part_ptr(&club->kit, state->kit_part);
                    *dst = CLUBS_PALETTE[c];
                    if (state->kit_part == 1) {
                        // Keep collar harmoniously synced with accent stripe unless user edits helmet/collar.
                        club->kit.collar = CLUBS_PALETTE[c];
                    }
                    state->palette_cursor = c;
                    club->is_custom = 1;
                    persist_catalog(stateInfo, state);
                    return MENU_STAGE_CLUBS;
                }
            }
        } else {
            int pcount = club->num_players;
            if (pcount > PLAYERS_IN_TEAM + JOKER_COUNT) pcount = PLAYERS_IN_TEAM + JOKER_COUNT;
            for (int i = 0; i < pcount; i++) {
                if (ui_button_interact(clubs_roster_name_rect(i), pointer, 1).clicked) {
                    state->selected_player = i;
                    state->roster_col = 0;
                    state->focus_pane = 1;
                    begin_text_edit(state, 2, club->players[i].name);
                    return MENU_STAGE_CLUBS;
                }
                for (int v = 1; v <= 5; v++) {
                    if (ui_button_interact(clubs_roster_pip_rect(i, 0, v), pointer, 1).clicked) {
                        state->selected_player = i;
                        state->roster_col = 1;
                        club->players[i].speed = v;
                        club->is_custom = 1;
                        persist_catalog(stateInfo, state);
                        return MENU_STAGE_CLUBS;
                    }
                    if (ui_button_interact(clubs_roster_pip_rect(i, 1, v), pointer, 1).clicked) {
                        state->selected_player = i;
                        state->roster_col = 2;
                        club->players[i].power = v;
                        club->is_custom = 1;
                        persist_catalog(stateInfo, state);
                        return MENU_STAGE_CLUBS;
                    }
                }
                if (i > 0 && ui_button_interact(clubs_roster_move_rect(i, 0), pointer, 1).clicked) {
                    swap_club_players(club, i, i - 1);
                    state->selected_player = i - 1;
                    persist_catalog(stateInfo, state);
                    return MENU_STAGE_CLUBS;
                }
                if (i + 1 < pcount && ui_button_interact(clubs_roster_move_rect(i, 1), pointer, 1).clicked) {
                    swap_club_players(club, i, i + 1);
                    state->selected_player = i + 1;
                    persist_catalog(stateInfo, state);
                    return MENU_STAGE_CLUBS;
                }
            }
        }
    }

    // Keyboard & Gamepad navigation.
    if (keyStates->released[0][KEY_1]) {
        if (state->focus_pane == 1) {
            state->focus_pane = 0;
            return MENU_STAGE_CLUBS;
        }
        return MENU_STAGE_FRONT;
    }

    if (state->focus_pane == 0) {
        if (keyStates->released[0][KEY_DOWN]) {
            state->selected_club = (state->selected_club + 1) % stateInfo->num_teams;
            ui_scroll_list_ensure_visible(&state->club_scroll, &list_spec, state->selected_club);
            state->confirm_delete = 0;
            state->confirm_reset = 0;
        } else if (keyStates->released[0][KEY_UP]) {
            state->selected_club = (state->selected_club - 1 + stateInfo->num_teams) % stateInfo->num_teams;
            ui_scroll_list_ensure_visible(&state->club_scroll, &list_spec, state->selected_club);
            state->confirm_delete = 0;
            state->confirm_reset = 0;
        } else if (keyStates->released[0][KEY_RIGHT] || keyStates->released[0][KEY_2]) {
            state->focus_pane = 1;
        }
    } else if (state->active_tab == 0) {
        if (keyStates->released[0][KEY_LEFT]) {
            if (state->palette_cursor % CLUBS_PALETTE_COLS == 0) {
                state->focus_pane = 0;
            } else {
                state->palette_cursor--;
            }
        } else if (keyStates->released[0][KEY_RIGHT]) {
            if (state->palette_cursor + 1 < CLUBS_PALETTE_COUNT) state->palette_cursor++;
        } else if (keyStates->released[0][KEY_UP]) {
            if (state->palette_cursor >= CLUBS_PALETTE_COLS) {
                state->palette_cursor -= CLUBS_PALETTE_COLS;
            } else {
                state->kit_part = (state->kit_part + 5) % 6;
            }
        } else if (keyStates->released[0][KEY_DOWN]) {
            if (state->palette_cursor + CLUBS_PALETTE_COLS < CLUBS_PALETTE_COUNT) {
                state->palette_cursor += CLUBS_PALETTE_COLS;
            } else {
                state->kit_part = (state->kit_part + 1) % 6;
            }
        } else if (keyStates->released[0][KEY_2]) {
            *kit_part_ptr(&club->kit, state->kit_part) = CLUBS_PALETTE[state->palette_cursor];
            if (state->kit_part == 1) club->kit.collar = CLUBS_PALETTE[state->palette_cursor];
            club->is_custom = 1;
            persist_catalog(stateInfo, state);
        } else if (keyStates->released[0][KEY_PLUS] || keyStates->released[0][KEY_MINUS]) {
            state->active_tab = 1;
        }
    } else {
        int pcount = club->num_players;
        if (pcount > PLAYERS_IN_TEAM + JOKER_COUNT) pcount = PLAYERS_IN_TEAM + JOKER_COUNT;
        if (keyStates->released[0][KEY_DOWN]) {
            state->selected_player = (state->selected_player + 1) % pcount;
        } else if (keyStates->released[0][KEY_UP]) {
            state->selected_player = (state->selected_player - 1 + pcount) % pcount;
        } else if (keyStates->released[0][KEY_LEFT]) {
            if (state->roster_col == 0) {
                state->focus_pane = 0;
            } else {
                state->roster_col--;
            }
        } else if (keyStates->released[0][KEY_RIGHT]) {
            if (state->roster_col < 2) state->roster_col++;
        } else if (keyStates->released[0][KEY_2]) {
            if (state->roster_col == 0) {
                begin_text_edit(state, 2, club->players[state->selected_player].name);
            } else if (state->roster_col == 1) {
                club->players[state->selected_player].speed = (club->players[state->selected_player].speed % 5) + 1;
                club->is_custom = 1;
                persist_catalog(stateInfo, state);
            } else {
                club->players[state->selected_player].power = (club->players[state->selected_player].power % 5) + 1;
                club->is_custom = 1;
                persist_catalog(stateInfo, state);
            }
        } else if (keyStates->released[0][KEY_PLUS] || keyStates->released[0][KEY_MINUS]) {
            state->active_tab = 0;
        }
    }

    return MENU_STAGE_CLUBS;
}

static void draw_kit_figure(UiRect area, const TeamKit* kit)
{
    const float cx = area.x + area.w * 0.5f;
    const float scale = area.h / 260.0f;

    // Helmet
    UiRect helmet = {cx - 26.0f * scale, area.y + 8.0f * scale, 52.0f * scale, 34.0f * scale};
    render_draw_rect_2d(
        helmet.x, helmet.y, helmet.w, helmet.h, kit->helmet.r / 255.0f, kit->helmet.g / 255.0f, kit->helmet.b / 255.0f,
        1.0f
    );
    ui_draw_border_2d(helmet, 2.0f, 0.08f, 0.10f, 0.06f, 0.85f);

    // Collar
    UiRect collar = {cx - 20.0f * scale, area.y + 46.0f * scale, 40.0f * scale, 12.0f * scale};
    render_draw_rect_2d(
        collar.x, collar.y, collar.w, collar.h, kit->collar.r / 255.0f, kit->collar.g / 255.0f, kit->collar.b / 255.0f,
        1.0f
    );
    ui_draw_border_2d(collar, 1.5f, 0.08f, 0.10f, 0.06f, 0.75f);

    // Sleeves (left and right)
    UiRect sl = {cx - 88.0f * scale, area.y + 58.0f * scale, 36.0f * scale, 74.0f * scale};
    UiRect sr = {cx + 52.0f * scale, area.y + 58.0f * scale, 36.0f * scale, 74.0f * scale};
    render_draw_rect_2d(
        sl.x, sl.y, sl.w, sl.h, kit->sleeves.r / 255.0f, kit->sleeves.g / 255.0f, kit->sleeves.b / 255.0f, 1.0f
    );
    render_draw_rect_2d(
        sr.x, sr.y, sr.w, sr.h, kit->sleeves.r / 255.0f, kit->sleeves.g / 255.0f, kit->sleeves.b / 255.0f, 1.0f
    );
    ui_draw_border_2d(sl, 2.0f, 0.08f, 0.10f, 0.06f, 0.85f);
    ui_draw_border_2d(sr, 2.0f, 0.08f, 0.10f, 0.06f, 0.85f);

    // Jersey torso + pattern
    UiRect torso = {cx - 52.0f * scale, area.y + 58.0f * scale, 104.0f * scale, 96.0f * scale};
    render_draw_rect_2d(
        torso.x, torso.y, torso.w, torso.h, kit->jersey.r / 255.0f, kit->jersey.g / 255.0f, kit->jersey.b / 255.0f, 1.0f
    );
    float sr_c = kit->jersey_stripe.r / 255.0f;
    float sg_c = kit->jersey_stripe.g / 255.0f;
    float sb_c = kit->jersey_stripe.b / 255.0f;
    if (kit->pattern == KIT_PATTERN_PINSTRIPE) {
        for (int i = 1; i < 8; i++) {
            float sx = torso.x + torso.w * ((float)i / 8.0f);
            render_draw_rect_2d(sx, torso.y, 2.5f * scale, torso.h, sr_c, sg_c, sb_c, 0.95f);
        }
    } else if (kit->pattern == KIT_PATTERN_HOOPS) {
        for (int i = 0; i < 4; i++) {
            float sy = torso.y + torso.h * ((float)i / 4.0f) + 4.0f * scale;
            render_draw_rect_2d(torso.x, sy, torso.w, 8.0f * scale, sr_c, sg_c, sb_c, 0.95f);
        }
    } else if (kit->pattern == KIT_PATTERN_WIDE_STRIPE) {
        for (int i = 0; i < 3; i++) {
            float sx = torso.x + torso.w * ((float)(i * 2 + 1) / 6.0f);
            render_draw_rect_2d(sx, torso.y, torso.w / 6.0f, torso.h, sr_c, sg_c, sb_c, 0.95f);
        }
    }
    ui_draw_border_2d(torso, 2.0f, 0.08f, 0.10f, 0.06f, 0.88f);

    // Pants (left + right legs, side panels, optional pinstripes)
    UiRect pl = {cx - 46.0f * scale, area.y + 158.0f * scale, 42.0f * scale, 92.0f * scale};
    UiRect pr = {cx + 4.0f * scale, area.y + 158.0f * scale, 42.0f * scale, 92.0f * scale};
    render_draw_rect_2d(
        pl.x, pl.y, pl.w, pl.h, kit->pants.r / 255.0f, kit->pants.g / 255.0f, kit->pants.b / 255.0f, 1.0f
    );
    render_draw_rect_2d(
        pr.x, pr.y, pr.w, pr.h, kit->pants.r / 255.0f, kit->pants.g / 255.0f, kit->pants.b / 255.0f, 1.0f
    );
    // Side panels
    float panel_w = 8.0f * scale;
    render_draw_rect_2d(
        pl.x, pl.y, panel_w, pl.h, kit->pants_panel.r / 255.0f, kit->pants_panel.g / 255.0f,
        kit->pants_panel.b / 255.0f, 1.0f
    );
    render_draw_rect_2d(
        pr.x + pr.w - panel_w, pr.y, panel_w, pr.h, kit->pants_panel.r / 255.0f, kit->pants_panel.g / 255.0f,
        kit->pants_panel.b / 255.0f, 1.0f
    );
    if (kit->pants_pinstripe) {
        for (int i = 1; i < 4; i++) {
            float ox = pl.w * ((float)i / 4.0f);
            render_draw_rect_2d(
                pl.x + ox, pl.y, 2.0f * scale, pl.h, kit->pants_panel.r / 255.0f, kit->pants_panel.g / 255.0f,
                kit->pants_panel.b / 255.0f, 0.90f
            );
            render_draw_rect_2d(
                pr.x + ox, pr.y, 2.0f * scale, pr.h, kit->pants_panel.r / 255.0f, kit->pants_panel.g / 255.0f,
                kit->pants_panel.b / 255.0f, 0.90f
            );
        }
    }
    ui_draw_border_2d(pl, 2.0f, 0.08f, 0.10f, 0.06f, 0.85f);
    ui_draw_border_2d(pr, 2.0f, 0.08f, 0.10f, 0.06f, 0.85f);
}

static void draw_clubs_kit_tab(const ClubsMenuState* state, const TeamData* club, const PointerState* pointer)
{
    UiRect w = clubs_workspace_rect();

    // Club name label + editable input box + team averages
    draw_text_2d(i18n_get(STR_CLUBS_NAME_LABEL), w.x + 28.0f, w.y + 24.0f, 26.0f, TEXT_ALIGN_LEFT);
    UiRect name_box = clubs_name_field_rect();
    int editing_club = (state->editing_target == 1);
    render_draw_rect_2d(
        name_box.x, name_box.y, name_box.w, name_box.h, editing_club ? 0.99f : 0.96f, editing_club ? 1.0f : 0.99f,
        editing_club ? 0.92f : 0.90f, 0.96f
    );
    ui_draw_border_2d(
        name_box, editing_club ? 3.0f : 2.0f, editing_club ? 0.12f : 0.08f, editing_club ? 0.34f : 0.12f, 0.06f,
        editing_club ? 0.95f : 0.65f
    );
    char name_disp[40];
    if (editing_club) {
        snprintf(name_disp, sizeof(name_disp), "%s_", state->edit_buf);
    } else {
        snprintf(name_disp, sizeof(name_disp), "%s", club->name ? club->name : "");
    }
    draw_text_2d_fit(name_disp, name_box.x + 16.0f, name_box.y + 12.0f, name_box.w - 32.0f, 34.0f, TEXT_ALIGN_LEFT);

    float avg_spd = 0.0f;
    float avg_pwr = 0.0f;
    season_team_stat_averages(club, &avg_spd, &avg_pwr);
    char rating_buf[64];
    snprintf(rating_buf, sizeof(rating_buf), i18n_get(STR_TEAM_RATING_FMT), avg_spd, avg_pwr);
    draw_text_2d_fit(rating_buf, w.x + 600.0f, w.y + 74.0f, 550.0f, 28.0f, TEXT_ALIGN_LEFT);

    // Pattern pills
    draw_text_2d(i18n_get(STR_CLUBS_PATTERN_LABEL), w.x + 28.0f, w.y + 148.0f, 26.0f, TEXT_ALIGN_LEFT);
    const StringId pat_labels[4] = {
        STR_CLUBS_PAT_SOLID, STR_CLUBS_PAT_PINSTRIPE, STR_CLUBS_PAT_HOOPS, STR_CLUBS_PAT_WIDE
    };
    for (int p = 0; p < 4; p++) {
        UiButtonStyle style = ((int)club->kit.pattern == p) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE;
        ui_draw_button(clubs_pattern_pill_rect(p), i18n_get(pat_labels[p]), 24.0f, style, 0, 1, pointer);
    }
    ui_draw_button(
        clubs_pants_stripe_rect(), i18n_get(STR_CLUBS_PANTS_STRIPE), 24.0f,
        club->kit.pants_pinstripe ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, 0, 1, pointer
    );

    // Kit part pills with live color dot
    const StringId part_labels[6] = {
        STR_CLUBS_PART_JERSEY, STR_CLUBS_PART_STRIPE, STR_CLUBS_PART_SLEEVES,
        STR_CLUBS_PART_PANTS,  STR_CLUBS_PART_PANEL,  STR_CLUBS_PART_HELMET,
    };
    for (int part = 0; part < 6; part++) {
        UiRect pr = clubs_part_pill_rect(part);
        UiButtonStyle style = (state->kit_part == part) ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(pr, i18n_get(part_labels[part]), 24.0f, style, state->kit_part == part, 1, pointer);
        KitColor c = kit_part_value(&club->kit, part);
        UiRect dot = {pr.x + 10.0f, pr.y + 15.0f, 18.0f, 18.0f};
        render_draw_rect_2d(dot.x, dot.y, dot.w, dot.h, c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1.0f);
        ui_draw_border_2d(dot, 1.5f, 0.08f, 0.12f, 0.05f, 0.85f);
    }

    // 18-color athletic swatch grid
    KitColor active_color = kit_part_value(&club->kit, state->kit_part);
    for (int i = 0; i < CLUBS_PALETTE_COUNT; i++) {
        UiRect sr = clubs_swatch_rect(i);
        KitColor c = CLUBS_PALETTE[i];
        int matches = (c.r == active_color.r && c.g == active_color.g && c.b == active_color.b);
        int kb_focus = (state->focus_pane == 1 && state->palette_cursor == i);
        UiButtonResult st = ui_button_interact(sr, pointer, 1);

        render_draw_rect_2d(sr.x, sr.y, sr.w, sr.h, c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1.0f);
        if (matches || kb_focus) {
            ui_draw_border_2d(sr, 4.0f, 0.08f, 0.12f, 0.05f, 0.95f);
            UiRect inner = {sr.x + 4.0f, sr.y + 4.0f, sr.w - 8.0f, sr.h - 8.0f};
            ui_draw_border_2d(inner, 2.5f, 0.98f, 0.99f, 0.90f, 0.95f);
        } else if (st.hovered) {
            ui_draw_border_2d(sr, 3.0f, 0.08f, 0.12f, 0.05f, 0.85f);
        } else {
            ui_draw_border_2d(sr, 1.5f, 0.08f, 0.12f, 0.05f, 0.55f);
        }
    }

    // Right-hand live Home & Away uniform preview card
    UiRect prev = clubs_preview_card_rect();
    render_draw_rect_2d(prev.x, prev.y, prev.w, prev.h, 0.92f, 0.96f, 0.83f, 0.72f);
    ui_draw_border_2d(prev, 2.0f, 0.08f, 0.12f, 0.05f, 0.40f);

    draw_text_2d(i18n_get(STR_CLUBS_PREVIEW_HOME), prev.x + prev.w * 0.5f, prev.y + 18.0f, 26.0f, TEXT_ALIGN_CENTER);
    draw_kit_figure((UiRect){prev.x + 44.0f, prev.y + 56.0f, prev.w - 88.0f, 286.0f}, &club->kit);

    render_draw_rect_2d(prev.x + 32.0f, prev.y + 364.0f, prev.w - 64.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);
    draw_text_2d(i18n_get(STR_CLUBS_PREVIEW_AWAY), prev.x + prev.w * 0.5f, prev.y + 378.0f, 24.0f, TEXT_ALIGN_CENTER);
    TeamKit away = kit_make_away_variant(&club->kit);
    draw_kit_figure((UiRect){prev.x + 84.0f, prev.y + 412.0f, prev.w - 168.0f, 168.0f}, &away);
}

static void draw_clubs_roster_tab(const ClubsMenuState* state, const TeamData* club, const PointerState* pointer)
{
    UiRect w = clubs_workspace_rect();

    // Column headers
    draw_text_2d(i18n_get(STR_COL_NAME), w.x + 84.0f, w.y + 22.0f, 26.0f, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_SPEED), w.x + 474.0f, w.y + 22.0f, 26.0f, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_POWER), w.x + 750.0f, w.y + 22.0f, 26.0f, TEXT_ALIGN_LEFT);

    int pcount = club->num_players;
    if (pcount > PLAYERS_IN_TEAM + JOKER_COUNT) pcount = PLAYERS_IN_TEAM + JOKER_COUNT;

    for (int i = 0; i < pcount; i++) {
        UiRect row = clubs_roster_row_rect(i);
        int focused = (state->focus_pane == 1 && state->selected_player == i);
        ui_draw_row_bg(row, focused, 0, 0, 0, 0);

        char slot_str[8];
        if (i < PLAYERS_IN_TEAM) {
            snprintf(slot_str, sizeof(slot_str), "%d.", i + 1);
        } else {
            snprintf(slot_str, sizeof(slot_str), "%s%d", i18n_get(STR_JOKER_SHORT), i - PLAYERS_IN_TEAM + 1);
        }
        draw_text_2d(slot_str, row.x + 12.0f, row.y + 11.0f, 26.0f, TEXT_ALIGN_LEFT);

        // Editable surname box
        UiRect nb = clubs_roster_name_rect(i);
        int editing = (state->editing_target == 2 && state->selected_player == i);
        int name_col_focus = (focused && state->roster_col == 0);
        render_draw_rect_2d(
            nb.x, nb.y, nb.w, nb.h, editing ? 0.99f : 0.96f, editing ? 1.0f : 0.99f, editing ? 0.92f : 0.90f,
            (editing || name_col_focus) ? 0.96f : 0.72f
        );
        ui_draw_border_2d(
            nb, (editing || name_col_focus) ? 2.5f : 1.5f, 0.08f, 0.16f, 0.05f,
            (editing || name_col_focus) ? 0.90f : 0.40f
        );
        char pdisp[40];
        if (editing) {
            snprintf(pdisp, sizeof(pdisp), "%s_", state->edit_buf);
        } else {
            snprintf(pdisp, sizeof(pdisp), "%s", club->players[i].name ? club->players[i].name : "");
        }
        draw_text_2d_fit(pdisp, nb.x + 12.0f, nb.y + 8.0f, nb.w - 24.0f, 26.0f, TEXT_ALIGN_LEFT);

        // Speed (emerald) & Power (crimson) interactive 1..5 pips
        for (int is_pwr = 0; is_pwr < 2; is_pwr++) {
            int cur_val = is_pwr ? club->players[i].power : club->players[i].speed;
            for (int v = 1; v <= 5; v++) {
                UiRect pip = clubs_roster_pip_rect(i, is_pwr, v);
                UiButtonResult st = ui_button_interact(pip, pointer, 1);
                int filled = (v <= cur_val);
                if (filled) {
                    if (is_pwr) {
                        render_draw_rect_2d(pip.x, pip.y, pip.w, pip.h, 0.76f, 0.24f, 0.18f, 0.92f);
                    } else {
                        render_draw_rect_2d(pip.x, pip.y, pip.w, pip.h, 0.12f, 0.56f, 0.30f, 0.92f);
                    }
                } else {
                    render_draw_rect_2d(pip.x, pip.y, pip.w, pip.h, 0.88f, 0.93f, 0.78f, st.hovered ? 0.92f : 0.65f);
                }
                int col_focus = (focused && state->roster_col == (is_pwr ? 2 : 1) && v == cur_val);
                ui_draw_border_2d(pip, col_focus ? 2.5f : 1.5f, 0.08f, 0.12f, 0.05f, col_focus ? 0.95f : 0.45f);

                char digit[4];
                snprintf(digit, sizeof(digit), "%d", v);
                float dw = get_text_width_2d(digit, 1u, 22.0f);
                float r = filled ? 0.97f : 0.14f;
                float g = filled ? 0.99f : 0.18f;
                float b = filled ? 0.90f : 0.10f;
                print_text_2d_rgba(
                    digit, 1u, pip.x + (pip.w - dw) * 0.5f, pip.y + (pip.h - 22.0f) * 0.5f, 22.0f, r, g, b, 1.0f
                );
            }
        }

        // Up / Down reorder buttons
        ui_draw_button(clubs_roster_move_rect(i, 0), "^", 24.0f, UI_BTN_SUBTLE, 0, i > 0, pointer);
        ui_draw_button(clubs_roster_move_rect(i, 1), "v", 22.0f, UI_BTN_SUBTLE, 0, i + 1 < pcount, pointer);
    }
}

void draw_clubs_menu(
    const ClubsMenuState* state, const TeamData* teams, int num_teams, const PointerState* pointer,
    const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    ui_draw_back_button(pointer);
    draw_text_2d(i18n_get(STR_CLUBS_TITLE), VIRTUAL_WIDTH * 0.5f, 38.0f, 64.0f, TEXT_ALIGN_CENTER);

    const char* reset_label = state->confirm_reset ? i18n_get(STR_CLUBS_CONFIRM_RESET) : i18n_get(STR_CONTROLS_RESET);
    ui_draw_button(
        clubs_reset_rect(), reset_label, 26.0f, state->confirm_reset ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, 0, 1, pointer
    );

    if (state->saved_flash > 0) {
        const char* saved = i18n_get(STR_CONTROLS_SAVED);
        draw_text_2d(
            saved, 1472.0f - get_text_width_2d(saved, (unsigned int)strlen(saved), 24.0f), 54.0f, 24.0f, TEXT_ALIGN_LEFT
        );
    }

    // Left club catalog column
    ui_draw_panel(clubs_left_panel_rect());
    if (teams && num_teams > 0) {
        UiScrollListSpec list_spec = clubs_list_spec(num_teams);
        ui_draw_team_list(&list_spec, &state->club_scroll, teams, state->selected_club, pointer, rs);
    }
    ui_draw_button(
        clubs_new_btn_rect(), i18n_get(STR_CLUBS_NEW), 26.0f, UI_BTN_PRIMARY, 0, num_teams < MAX_LOADED_TEAMS, pointer
    );
    const char* del_label = state->confirm_delete ? i18n_get(STR_CLUBS_CONFIRM_DELETE) : i18n_get(STR_CLUBS_DELETE);
    ui_draw_button(
        clubs_delete_btn_rect(), del_label, 26.0f, state->confirm_delete ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, 0,
        num_teams > 2, pointer
    );

    // Right workspace tabs & active editor panel
    const char* tab_labels[2] = {i18n_get(STR_CLUBS_TAB_KIT), i18n_get(STR_CLUBS_TAB_ROSTER)};
    UiTabStripSpec tabs = clubs_tab_spec();
    ui_draw_tab_strip(&tabs, tab_labels, state->active_tab, 28.0f, pointer);
    ui_draw_panel(clubs_workspace_rect());

    if (teams && state->selected_club >= 0 && state->selected_club < num_teams) {
        const TeamData* club = &teams[state->selected_club];
        if (state->active_tab == 0) {
            draw_clubs_kit_tab(state, club, pointer);
        } else {
            draw_clubs_roster_tab(state, club, pointer);
        }
    }

    if (state->editing_target != 0) {
        draw_text_2d_fit(
            i18n_get(STR_CLUBS_EDITING_HINT), VIRTUAL_WIDTH * 0.5f, 1002.0f, 1200.0f, 24.0f, TEXT_ALIGN_CENTER
        );
    }
}
