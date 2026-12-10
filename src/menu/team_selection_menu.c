#include "team_selection_menu.h"

#include <stdio.h>
#include <string.h>
#include "season.h"
#include "display.h"
#include "font.h"
#include "i18n.h"
#include "input.h"
#include "input_profile.h"
#include "key_config.h"
#include "key_states.h"
#include "menu_helpers.h"
#include "menu_types.h"
#include "render.h"
#include "rng.h"
#include "team_data.h"
#include "ui_draw.h"
#include "ui_layout.h"

static const int NORMAL_INNINGS_OPTIONS[3] = {1, 2, 4};
static const int CONTEST_PAIRS_OPTIONS[2] = {3, 5};

// --- Shared geometry (1920x1080 virtual coordinates) ---

static UiRect matchup_panel_rect(int side)
{
    return (side == 0) ? (UiRect){76.0f, 148.0f, 824.0f, 638.0f} : (UiRect){1020.0f, 148.0f, 824.0f, 638.0f};
}

static UiScrollListSpec matchup_list_spec(int side, int num_teams)
{
    UiRect panel = matchup_panel_rect(side);
    return (UiScrollListSpec){
        .viewport = {panel.x + 20.0f, panel.y + 68.0f, panel.w - 40.0f, 354.0f},
        .item_count = num_teams,
        .row_height = 54.0f,
        .row_gap = 6.0f,
        .scrollbar_w = 16.0f,
    };
}

static UiRect matchup_scout_rect(int side)
{
    UiRect panel = matchup_panel_rect(side);
    return (UiRect){panel.x + 20.0f, panel.y + 448.0f, panel.w - 40.0f, 172.0f};
}

static UiRect matchup_random_btn_rect(void)
{
    return (UiRect){908.0f, 474.0f, 104.0f, 56.0f};
}

static UiRect matchup_bottom_bar_rect(void)
{
    return (UiRect){76.0f, 808.0f, 1768.0f, 94.0f};
}

static UiRect matchup_rule_pill_rect(QuickMatchKind kind, int index)
{
    const float start_x = 510.0f;
    const float w = (kind == QUICK_MATCH_HOMERUN_CONTEST) ? 132.0f : 112.0f;
    const float gap = 16.0f;
    return (UiRect){start_x + (float)index * (w + gap), 824.0f, w, 62.0f};
}

static UiRect matchup_next_btn_rect(void)
{
    return (UiRect){1424.0f, 822.0f, 400.0f, 66.0f};
}

static UiRect side_team_card_rect(int side)
{
    return (side == 0) ? (UiRect){76.0f, 188.0f, 510.0f, 596.0f} : (UiRect){1334.0f, 188.0f, 510.0f, 596.0f};
}

static UiRect side_center_panel_rect(void)
{
    return (UiRect){616.0f, 188.0f, 688.0f, 596.0f};
}

static UiRect side_device_row_rect(int visible_index)
{
    return (UiRect){642.0f, 292.0f + (float)visible_index * 92.0f, 636.0f, 78.0f};
}

static UiRect side_device_left_btn_rect(UiRect row)
{
    return (UiRect){row.x + 8.0f, row.y + 9.0f, 54.0f, row.h - 18.0f};
}

static UiRect side_device_right_btn_rect(UiRect row)
{
    return (UiRect){row.x + row.w - 62.0f, row.y + 9.0f, 54.0f, row.h - 18.0f};
}

static UiRect side_device_pill_rect(UiRect row, SideSelectSide side)
{
    const float track_x = row.x + 72.0f;
    const float track_w = row.w - 144.0f;
    const float pill_w = 344.0f;
    const float pill_h = row.h - 14.0f;
    float px = track_x + (track_w - pill_w) * 0.5f;
    if (side == SIDE_SELECT_LEFT) {
        px = track_x;
    } else if (side == SIDE_SELECT_RIGHT) {
        px = track_x + track_w - pill_w;
    }
    return (UiRect){px, row.y + 7.0f, pill_w, pill_h};
}

static UiRect side_continue_btn_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 480.0f) * 0.5f, 816.0f, 480.0f, 72.0f};
}

// --- Pure helpers for Side Select device presence and assignment ---

static int collect_present_sources(const InputRouter* router, InputSource out[INPUT_SRC_COUNT])
{
    int count = 0;
    if (router != NULL) {
        for (int s = 0; s < INPUT_SRC_COUNT; s++) {
            if (router->present[s]) {
                out[count++] = (InputSource)s;
            }
        }
    }
    if (count == 0) {
        // Fallback when called without a host-populated InputRouter (e.g. headless tests).
        const InputProfile* profile = input_profile_get_active();
        if (profile->pad_device[0] == INPUT_DEVICE_TOUCH && !input_profile_pad_available(profile, 1)) {
            out[count++] = INPUT_SRC_TOUCH;
        } else {
            out[count++] = INPUT_SRC_KEYBOARD_1;
            if (input_profile_pad_available(profile, 1)) {
                out[count++] = INPUT_SRC_KEYBOARD_2;
            }
        }
    }
    return count;
}

static int source_in_list(InputSource src, const InputSource list[INPUT_SRC_COUNT], int count)
{
    for (int i = 0; i < count; i++) {
        if (list[i] == src) return 1;
    }
    return 0;
}

static InputSource find_claimed_source(
    const TeamSelectionState* state, const InputSource present[INPUT_SRC_COUNT], int present_count, SideSelectSide side
)
{
    for (int i = 0; i < present_count; i++) {
        InputSource src = present[i];
        if (state->source_side[src] == side) {
            return src;
        }
    }
    return INPUT_SRC_NONE;
}

// Map the two claimed sources (Left = Team 1, Right = Team 2) onto logical TeamControlMode slots.
// Solo human on Team 2 gets CONTROL_PLAYER_1 (Pad 0 / Cobalt Blue) so single-player HUD/touch stay unified.
static void resolve_side_controls(
    InputSource left_src, InputSource right_src, TeamControlMode* out_c1, TeamControlMode* out_c2,
    InputSource* out_pad0, InputSource* out_pad1
)
{
    if (left_src != INPUT_SRC_NONE && right_src != INPUT_SRC_NONE) {
        *out_c1 = CONTROL_PLAYER_1;
        *out_c2 = CONTROL_PLAYER_2;
        *out_pad0 = left_src;
        *out_pad1 = right_src;
    } else if (left_src != INPUT_SRC_NONE) {
        *out_c1 = CONTROL_PLAYER_1;
        *out_c2 = CONTROL_AI;
        *out_pad0 = left_src;
        *out_pad1 = INPUT_SRC_NONE;
    } else if (right_src != INPUT_SRC_NONE) {
        *out_c1 = CONTROL_AI;
        *out_c2 = CONTROL_PLAYER_1;
        *out_pad0 = right_src;
        *out_pad1 = INPUT_SRC_NONE;
    } else {
        *out_c1 = CONTROL_AI;
        *out_c2 = CONTROL_AI;
        *out_pad0 = INPUT_SRC_NONE;
        *out_pad1 = INPUT_SRC_NONE;
    }
}

static void sync_side_select_presence(
    TeamSelectionState* state, const InputRouter* router, InputSource present[INPUT_SRC_COUNT], int* out_count
)
{
    int count = collect_present_sources(router, present);
    *out_count = count;

    // Release any source that disconnected since last tick.
    for (int s = 0; s < INPUT_SRC_COUNT; s++) {
        if (!source_in_list((InputSource)s, present, count)) {
            state->source_side[s] = SIDE_SELECT_CENTER;
        }
    }

    // First entry into Side Select: pre-slot the navigating device onto Team 1 so solo play is one confirm away.
    if (!state->side_initialized && count > 0) {
        for (int s = 0; s < INPUT_SRC_COUNT; s++) {
            state->source_side[s] = SIDE_SELECT_CENTER;
        }
        InputSource preferred = present[0];
        if (router && source_in_list(router->last_active_source, present, count)) {
            preferred = router->last_active_source;
        }
        state->source_side[preferred] = SIDE_SELECT_LEFT;
        state->side_initialized = 1;
    }
}

static void slide_source(
    TeamSelectionState* state, InputSource src, int delta, const InputSource present[INPUT_SRC_COUNT], int present_count
)
{
    if (!input_source_is_valid(src) || delta == 0) return;
    SideSelectSide cur = state->source_side[src];
    SideSelectSide target = cur;

    if (delta < 0) {
        if (cur == SIDE_SELECT_RIGHT) {
            target = SIDE_SELECT_CENTER;
        } else if (cur == SIDE_SELECT_CENTER) {
            target = SIDE_SELECT_LEFT;
        }
    } else {
        if (cur == SIDE_SELECT_LEFT) {
            target = SIDE_SELECT_CENTER;
        } else if (cur == SIDE_SELECT_CENTER) {
            target = SIDE_SELECT_RIGHT;
        }
    }

    if (target == cur) return;
    if (target != SIDE_SELECT_CENTER) {
        InputSource holder = find_claimed_source(state, present, present_count, target);
        if (holder != INPUT_SRC_NONE && holder != src) {
            return; // That team is already claimed by another physical device.
        }
    }
    state->source_side[src] = target;
}

static void cycle_rule_option(TeamSelectionState* state, int delta)
{
    if (state->match_kind == QUICK_MATCH_HOMERUN_CONTEST) {
        int idx = (state->contest_pairs == 5) ? 1 : 0;
        idx = (idx + delta + 2) % 2;
        state->contest_pairs = CONTEST_PAIRS_OPTIONS[idx];
    } else {
        int idx = 1;
        for (int i = 0; i < 3; i++) {
            if (NORMAL_INNINGS_OPTIONS[i] == state->innings) {
                idx = i;
                break;
            }
        }
        idx = (idx + delta + 3) % 3;
        state->innings = NORMAL_INNINGS_OPTIONS[idx];
    }
}

static void randomize_matchup(TeamSelectionState* state, unsigned int* rng_seed)
{
    if (state->num_teams <= 1) return;
    unsigned int fallback_seed = (unsigned int)(state->team1 * 31 + state->team2 * 17 + 12345);
    unsigned int* seed_ptr = rng_seed ? rng_seed : &fallback_seed;

    int t1 = seeded_rand(seed_ptr, state->num_teams);
    int t2 = seeded_rand(seed_ptr, state->num_teams - 1);
    if (t2 >= t1) t2++;
    state->team1 = t1;
    state->team2 = t2;

    UiScrollListSpec spec1 = matchup_list_spec(0, state->num_teams);
    UiScrollListSpec spec2 = matchup_list_spec(1, state->num_teams);
    ui_scroll_list_ensure_visible(&state->scroll1, &spec1, state->team1);
    ui_scroll_list_ensure_visible(&state->scroll2, &spec2, state->team2);
}

// --- Public lifecycle ---

void init_team_selection_state(TeamSelectionState* state, int numTeams, QuickMatchKind matchKind)
{
    memset(state, 0, sizeof(*state));
    int safe_teams = (numTeams > 0) ? numTeams : 1;
    state->match_kind = matchKind;
    state->state = TEAM_SELECTION_STAGE_MATCHUP;
    state->focus = MATCHUP_FOCUS_TEAM_1;
    state->team1 = (DEFAULT_TEAM_1 < safe_teams) ? DEFAULT_TEAM_1 : 0;
    state->team2 = (DEFAULT_TEAM_2 < safe_teams) ? DEFAULT_TEAM_2 : 0;
    state->innings = 2; // 2 full innings / period (4 half-innings) default
    state->contest_pairs = 5; // Official 5 pairs default for standalone home-run contest
    state->num_teams = safe_teams;
    state->side_initialized = 0;

    UiScrollListSpec spec1 = matchup_list_spec(0, safe_teams);
    UiScrollListSpec spec2 = matchup_list_spec(1, safe_teams);
    ui_scroll_list_ensure_visible(&state->scroll1, &spec1, state->team1);
    ui_scroll_list_ensure_visible(&state->scroll2, &spec2, state->team2);
}

static MenuStage confirm_side_select(
    TeamSelectionState* state, const InputSource present[INPUT_SRC_COUNT], int present_count, InputRouter* inputRouter,
    GameSetup* gameSetup
)
{
    InputSource left_src = find_claimed_source(state, present, present_count, SIDE_SELECT_LEFT);
    InputSource right_src = find_claimed_source(state, present, present_count, SIDE_SELECT_RIGHT);

    TeamControlMode c1 = CONTROL_AI;
    TeamControlMode c2 = CONTROL_AI;
    InputSource pad0 = INPUT_SRC_NONE;
    InputSource pad1 = INPUT_SRC_NONE;
    resolve_side_controls(left_src, right_src, &c1, &c2, &pad0, &pad1);

    if (inputRouter != NULL) {
        InputProfile profile = *input_profile_get_active();
        if (pad0 != INPUT_SRC_NONE || pad1 != INPUT_SRC_NONE) {
            input_router_set_match_routing(inputRouter, pad0, pad1, &profile);
            input_profile_set_active(&profile);
        } else {
            input_router_clear_match_routing(inputRouter);
        }
    }

    gameSetup->team1 = state->team1;
    gameSetup->team2 = state->team2;
    gameSetup->team1_control = c1;
    gameSetup->team2_control = c2;

    if (state->match_kind == QUICK_MATCH_HOMERUN_CONTEST) {
        gameSetup->game_mode = GAME_MODE_HOMERUN_CONTEST;
        gameSetup->half_innings_in_period = 4;
        gameSetup->homerun_choice_count = state->contest_pairs;
        return MENU_STAGE_HOMERUN_CONTEST_1;
    }

    gameSetup->game_mode = GAME_MODE_NORMAL;
    gameSetup->half_innings_in_period = state->innings * 2;
    return MENU_STAGE_BATTING_ORDER_1;
}

static MenuStage update_matchup_stage(
    TeamSelectionState* state, const KeyStates* keyStates, const PointerState* pointer, unsigned int* rng_seed
)
{
    if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
        return MENU_STAGE_FRONT;
    }

    UiScrollListSpec spec1 = matchup_list_spec(0, state->num_teams);
    UiScrollListSpec spec2 = matchup_list_spec(1, state->num_teams);

    UiScrollListResult r1 = ui_scroll_list_update(&state->scroll1, &spec1, pointer);
    if (r1.clicked_index >= 0) {
        state->team1 = r1.clicked_index;
        state->focus = MATCHUP_FOCUS_TEAM_1;
    }

    UiScrollListResult r2 = ui_scroll_list_update(&state->scroll2, &spec2, pointer);
    if (r2.clicked_index >= 0) {
        state->team2 = r2.clicked_index;
        state->focus = MATCHUP_FOCUS_TEAM_2;
    }

    if (pointer && pointer->active) {
        if (state->num_teams >= 2 && ui_button_interact(matchup_random_btn_rect(), pointer, 1).clicked) {
            state->focus = MATCHUP_FOCUS_RANDOM;
            randomize_matchup(state, rng_seed);
            return MENU_STAGE_TEAM_SELECTION;
        }
        int opt_count = (state->match_kind == QUICK_MATCH_HOMERUN_CONTEST) ? 2 : 3;
        for (int i = 0; i < opt_count; i++) {
            if (ui_button_interact(matchup_rule_pill_rect(state->match_kind, i), pointer, 1).clicked) {
                if (state->match_kind == QUICK_MATCH_HOMERUN_CONTEST) {
                    state->contest_pairs = CONTEST_PAIRS_OPTIONS[i];
                } else {
                    state->innings = NORMAL_INNINGS_OPTIONS[i];
                }
                state->focus = MATCHUP_FOCUS_RULES;
                return MENU_STAGE_TEAM_SELECTION;
            }
        }
        if (ui_button_interact(matchup_next_btn_rect(), pointer, 1).clicked) {
            state->state = TEAM_SELECTION_STAGE_SIDE_SELECT;
            return MENU_STAGE_TEAM_SELECTION;
        }
    }

    // Keyboard / gamepad: Action 1 walks Team 1 -> Team 2 -> Rules -> Side Select and Action 2 walks back;
    // Left/Right cross Team 1 <-> Random <-> Team 2 -> Rules, where they change the rule.
    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) {
        if (state->focus == MATCHUP_FOCUS_RULES) {
            state->focus = MATCHUP_FOCUS_TEAM_2;
        } else if (state->focus == MATCHUP_FOCUS_TEAM_2 || state->focus == MATCHUP_FOCUS_RANDOM) {
            state->focus = MATCHUP_FOCUS_TEAM_1;
        } else {
            return MENU_STAGE_FRONT;
        }
    } else if (nav.confirm) {
        if (state->focus == MATCHUP_FOCUS_TEAM_1) {
            state->focus = MATCHUP_FOCUS_TEAM_2;
        } else if (state->focus == MATCHUP_FOCUS_TEAM_2) {
            state->focus = MATCHUP_FOCUS_RULES;
        } else if (state->focus == MATCHUP_FOCUS_RANDOM) {
            randomize_matchup(state, rng_seed);
        } else {
            state->state = TEAM_SELECTION_STAGE_SIDE_SELECT;
        }
    } else if (nav.prev_tab) {
        cycle_rule_option(state, -1);
    } else if (nav.next_tab) {
        cycle_rule_option(state, 1);
    } else if (nav.down) {
        if (state->focus == MATCHUP_FOCUS_TEAM_1) {
            state->team1 = (state->team1 + 1) % state->num_teams;
            ui_scroll_list_ensure_visible(&state->scroll1, &spec1, state->team1);
        } else if (state->focus == MATCHUP_FOCUS_TEAM_2) {
            state->team2 = (state->team2 + 1) % state->num_teams;
            ui_scroll_list_ensure_visible(&state->scroll2, &spec2, state->team2);
        } else if (state->focus == MATCHUP_FOCUS_RANDOM) {
            state->focus = MATCHUP_FOCUS_RULES;
        } else {
            state->focus = MATCHUP_FOCUS_TEAM_1;
        }
    } else if (nav.up) {
        if (state->focus == MATCHUP_FOCUS_TEAM_1) {
            state->team1 = (state->team1 - 1 + state->num_teams) % state->num_teams;
            ui_scroll_list_ensure_visible(&state->scroll1, &spec1, state->team1);
        } else if (state->focus == MATCHUP_FOCUS_TEAM_2) {
            state->team2 = (state->team2 - 1 + state->num_teams) % state->num_teams;
            ui_scroll_list_ensure_visible(&state->scroll2, &spec2, state->team2);
        } else if (state->focus == MATCHUP_FOCUS_RULES) {
            state->focus = MATCHUP_FOCUS_TEAM_2;
        }
    } else if (nav.right) {
        if (state->focus == MATCHUP_FOCUS_TEAM_1) {
            state->focus = (state->num_teams >= 2) ? MATCHUP_FOCUS_RANDOM : MATCHUP_FOCUS_TEAM_2;
        } else if (state->focus == MATCHUP_FOCUS_RANDOM) {
            state->focus = MATCHUP_FOCUS_TEAM_2;
        } else if (state->focus == MATCHUP_FOCUS_TEAM_2) {
            state->focus = MATCHUP_FOCUS_RULES;
        } else {
            cycle_rule_option(state, 1);
        }
    } else if (nav.left) {
        if (state->focus == MATCHUP_FOCUS_TEAM_2) {
            state->focus = (state->num_teams >= 2) ? MATCHUP_FOCUS_RANDOM : MATCHUP_FOCUS_TEAM_1;
        } else if (state->focus == MATCHUP_FOCUS_RANDOM) {
            state->focus = MATCHUP_FOCUS_TEAM_1;
        } else if (state->focus == MATCHUP_FOCUS_RULES) {
            cycle_rule_option(state, -1);
        }
    }

    return MENU_STAGE_TEAM_SELECTION;
}

static MenuStage update_side_select_stage(
    TeamSelectionState* state, const KeyStates* keyStates, const PointerState* pointer, InputRouter* inputRouter,
    GameSetup* gameSetup
)
{
    InputSource present[INPUT_SRC_COUNT];
    int present_count = 0;
    sync_side_select_presence(state, inputRouter, present, &present_count);

    if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
        state->state = TEAM_SELECTION_STAGE_MATCHUP;
        return MENU_STAGE_TEAM_SELECTION;
    }

    if (pointer && pointer->active) {
        if (ui_button_interact(side_continue_btn_rect(), pointer, 1).clicked) {
            return confirm_side_select(state, present, present_count, inputRouter, gameSetup);
        }

        // Direct click on device row arrows or pill
        for (int i = 0; i < present_count; i++) {
            InputSource src = present[i];
            UiRect row = side_device_row_rect(i);
            if (ui_button_interact(side_device_left_btn_rect(row), pointer, 1).clicked) {
                slide_source(state, src, -1, present, present_count);
                return MENU_STAGE_TEAM_SELECTION;
            }
            if (ui_button_interact(side_device_right_btn_rect(row), pointer, 1).clicked) {
                slide_source(state, src, 1, present, present_count);
                return MENU_STAGE_TEAM_SELECTION;
            }
            if (ui_button_interact(side_device_pill_rect(row, state->source_side[src]), pointer, 1).clicked) {
                if (state->source_side[src] != SIDE_SELECT_CENTER) {
                    state->source_side[src] = SIDE_SELECT_CENTER;
                } else if (find_claimed_source(state, present, present_count, SIDE_SELECT_LEFT) == INPUT_SRC_NONE) {
                    state->source_side[src] = SIDE_SELECT_LEFT;
                } else if (find_claimed_source(state, present, present_count, SIDE_SELECT_RIGHT) == INPUT_SRC_NONE) {
                    state->source_side[src] = SIDE_SELECT_RIGHT;
                }
                return MENU_STAGE_TEAM_SELECTION;
            }
        }

        // Single-tap convenience on Team 1 / Team 2 card when a single device is present (e.g. mobile touch)
        if (present_count == 1) {
            InputSource only = present[0];
            if (ui_button_interact(side_team_card_rect(0), pointer, 1).clicked) {
                state->source_side[only] =
                    (state->source_side[only] == SIDE_SELECT_LEFT) ? SIDE_SELECT_CENTER : SIDE_SELECT_LEFT;
                return MENU_STAGE_TEAM_SELECTION;
            }
            if (ui_button_interact(side_team_card_rect(1), pointer, 1).clicked) {
                state->source_side[only] =
                    (state->source_side[only] == SIDE_SELECT_RIGHT) ? SIDE_SELECT_CENTER : SIDE_SELECT_RIGHT;
                return MENU_STAGE_TEAM_SELECTION;
            }
        }
    }

    // Per-device live sliding + confirm/back via InputRouter (every physical device acts independently)
    int any_back = 0;
    int any_confirm = 0;
    if (inputRouter != NULL) {
        for (int i = 0; i < present_count; i++) {
            InputSource src = present[i];
            if (inputRouter->released[src][KEY_1]) {
                any_back = 1;
            } else if (inputRouter->released[src][KEY_2]) {
                any_confirm = 1;
            } else if (inputRouter->released[src][KEY_LEFT]) {
                slide_source(state, src, -1, present, present_count);
            } else if (inputRouter->released[src][KEY_RIGHT]) {
                slide_source(state, src, 1, present, present_count);
            }
        }
    } else if (keyStates != NULL) {
        // Fallback when tests drive KeyStates directly without an InputRouter
        for (int pad = 0; pad < HUMAN_PAD_COUNT && pad < present_count; pad++) {
            InputSource src = present[pad];
            if (keyStates->released[pad][KEY_1]) {
                any_back = 1;
            } else if (keyStates->released[pad][KEY_2]) {
                any_confirm = 1;
            } else if (keyStates->released[pad][KEY_LEFT]) {
                slide_source(state, src, -1, present, present_count);
            } else if (keyStates->released[pad][KEY_RIGHT]) {
                slide_source(state, src, 1, present, present_count);
            }
        }
    }

    // Pause is one shared key, not a device's own: like Action 2, it steps back.
    if (keyStates != NULL && keyStates->released[0][KEY_HOME]) {
        any_back = 1;
    }

    if (any_back) {
        state->state = TEAM_SELECTION_STAGE_MATCHUP;
        return MENU_STAGE_TEAM_SELECTION;
    }
    if (any_confirm) {
        return confirm_side_select(state, present, present_count, inputRouter, gameSetup);
    }

    return MENU_STAGE_TEAM_SELECTION;
}

MenuStage update_team_selection_menu(
    TeamSelectionState* state, const KeyStates* keyStates, const PointerState* pointer, InputRouter* inputRouter,
    GameSetup* gameSetup, unsigned int* rng_seed
)
{
    if (state->state == TEAM_SELECTION_STAGE_SIDE_SELECT) {
        return update_side_select_stage(state, keyStates, pointer, inputRouter, gameSetup);
    }
    return update_matchup_stage(state, keyStates, pointer, rng_seed);
}

// --- Drawing ---

static void draw_compact_scout_footer(UiRect r, const TeamData* team)
{
    if (!team || !team->players || team->num_players <= 0) return;

    float avg_speed = 0.0f;
    float avg_power = 0.0f;
    season_team_stat_averages(team, &avg_speed, &avg_power);

    const float bar_y = r.y + 10.0f;
    const float col2_x = r.x + r.w * 0.52f;
    const float bar_w = r.w * 0.44f;

    char spd_buf[48];
    char pwr_buf[48];
    snprintf(spd_buf, sizeof(spd_buf), "%s  %.1f", i18n_get(STR_COL_SPEED), avg_speed);
    snprintf(pwr_buf, sizeof(pwr_buf), "%s  %.1f", i18n_get(STR_COL_POWER), avg_power);

    draw_text_2d(spd_buf, r.x + 4.0f, bar_y, 26.0f, TEXT_ALIGN_LEFT);
    ui_draw_rating_bar(r.x + 4.0f, bar_y + 34.0f, bar_w, 16.0f, avg_speed, 5.0f, 0);

    draw_text_2d(pwr_buf, col2_x, bar_y, 26.0f, TEXT_ALIGN_LEFT);
    ui_draw_rating_bar(col2_x, bar_y + 34.0f, bar_w, 16.0f, avg_power, 5.0f, 1);

    int fast_idx = 0;
    int strong_idx = 0;
    for (int i = 1; i < team->num_players; i++) {
        if (team->players[i].speed > team->players[fast_idx].speed) fast_idx = i;
        if (team->players[i].power > team->players[strong_idx].power) strong_idx = i;
    }

    char fast_buf[96];
    char strong_buf[96];
    snprintf(
        fast_buf, sizeof(fast_buf), i18n_get(STR_UI_SCOUT_FASTEST_FMT), team->players[fast_idx].name,
        team->players[fast_idx].speed
    );
    snprintf(
        strong_buf, sizeof(strong_buf), i18n_get(STR_UI_SCOUT_STRONGEST_FMT), team->players[strong_idx].name,
        team->players[strong_idx].power
    );

    draw_text_2d_fit(fast_buf, r.x + 4.0f, r.y + 84.0f, r.w - 8.0f, 25.0f, TEXT_ALIGN_LEFT);
    draw_text_2d_fit(strong_buf, r.x + 4.0f, r.y + 118.0f, r.w - 8.0f, 25.0f, TEXT_ALIGN_LEFT);
}

static void draw_matchup_stage(
    const TeamSelectionState* state, const TeamData* teamData, const PointerState* pointer, const RenderState* rs
)
{
    const float center_x = VIRTUAL_WIDTH * 0.5f;
    StringId title_id = (state->match_kind == QUICK_MATCH_HOMERUN_CONTEST) ? STR_SETUP_CONTEST_TITLE : STR_SETUP_TITLE;
    draw_text_2d(i18n_get(title_id), center_x, 48.0f, 68.0f, TEXT_ALIGN_CENTER);

    for (int side = 0; side < 2; side++) {
        UiRect panel = matchup_panel_rect(side);
        ui_draw_panel(panel);

        int is_focused =
            (side == 0 && state->focus == MATCHUP_FOCUS_TEAM_1) || (side == 1 && state->focus == MATCHUP_FOCUS_TEAM_2);
        if (is_focused) {
            ui_draw_border_2d(panel, 3.5f, 0.08f, 0.24f, 0.06f, 0.95f);
        }

        const int selected = (side == 0) ? state->team1 : state->team2;
        const UiScrollState* scroll = (side == 0) ? &state->scroll1 : &state->scroll2;
        const char* header = i18n_get((side == 0) ? STR_TEAM_1 : STR_TEAM_2);

        draw_text_2d(header, panel.x + 24.0f, panel.y + 18.0f, 32.0f, TEXT_ALIGN_LEFT);
        if (teamData && selected >= 0 && selected < state->num_teams) {
            const char* name = teamData[selected].name;
            float max_w = panel.w - 318.0f;
            float fitted = font_atlas_fit_size(get_font_atlas(), name, (unsigned int)strlen(name), max_w, 34.0f, 20.0f);
            float tw = get_text_width_2d(name, (unsigned int)strlen(name), fitted);
            float name_x = panel.x + panel.w - 24.0f - tw;
            ui_draw_kit_swatch((UiRect){name_x - 36.0f, panel.y + 21.0f, 26.0f, 26.0f}, &teamData[selected].kit);
            print_text_2d_rgba(
                name, (unsigned int)strlen(name), name_x, panel.y + 18.0f + (34.0f - fitted) * 0.5f, fitted, 0.08f,
                0.24f, 0.06f, 1.0f
            );
        }

        UiScrollListSpec spec = matchup_list_spec(side, state->num_teams);
        ui_draw_team_list(&spec, scroll, teamData, selected, pointer, rs);
        if (teamData && selected >= 0 && selected < state->num_teams) {
            draw_compact_scout_footer(matchup_scout_rect(side), &teamData[selected]);
        }
    }

    // Center VS badge + Random button
    UiRect vs_box = {916.0f, 388.0f, 88.0f, 62.0f};
    render_draw_rect_2d(vs_box.x, vs_box.y, vs_box.w, vs_box.h, 0.08f, 0.22f, 0.06f, 0.96f);
    ui_draw_border_2d(vs_box, 2.0f, 0.05f, 0.12f, 0.03f, 1.0f);
    float vs_w = get_text_width_2d("VS", 2u, 36.0f);
    print_text_2d_rgba(
        "VS", 2u, vs_box.x + (vs_box.w - vs_w) * 0.5f, vs_box.y + 13.0f, 36.0f, 0.96f, 0.99f, 0.88f, 1.0f
    );

    if (state->num_teams >= 2) {
        ui_draw_button(
            matchup_random_btn_rect(), i18n_get(STR_SETUP_RANDOM), 26.0f, UI_BTN_SUBTLE,
            state->focus == MATCHUP_FOCUS_RANDOM, 1, pointer
        );
    }

    // Bottom Rules & Continue bar
    UiRect bar = matchup_bottom_bar_rect();
    ui_draw_panel(bar);
    if (state->focus == MATCHUP_FOCUS_RULES) {
        ui_draw_border_2d(bar, 3.5f, 0.08f, 0.24f, 0.06f, 0.95f);
    }

    StringId rules_lbl =
        (state->match_kind == QUICK_MATCH_HOMERUN_CONTEST) ? STR_PAIRS_PER_ROUND : STR_INNINGS_PER_PERIOD;
    draw_text_2d_fit(i18n_get(rules_lbl), bar.x + 28.0f, bar.y + 30.0f, 390.0f, 32.0f, TEXT_ALIGN_LEFT);

    int opt_count = (state->match_kind == QUICK_MATCH_HOMERUN_CONTEST) ? 2 : 3;
    for (int i = 0; i < opt_count; i++) {
        int val =
            (state->match_kind == QUICK_MATCH_HOMERUN_CONTEST) ? CONTEST_PAIRS_OPTIONS[i] : NORMAL_INNINGS_OPTIONS[i];
        int active = (state->match_kind == QUICK_MATCH_HOMERUN_CONTEST) ? (state->contest_pairs == val)
                                                                        : (state->innings == val);
        char lbl[16];
        snprintf(lbl, sizeof(lbl), "%d", val);
        UiButtonStyle style = active ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(
            matchup_rule_pill_rect(state->match_kind, i), lbl, 34.0f, style,
            active && state->focus == MATCHUP_FOCUS_RULES, 1, pointer
        );
    }

    ui_draw_button(
        matchup_next_btn_rect(), i18n_get(STR_SETUP_CHOOSE_SIDES), 34.0f, UI_BTN_PRIMARY,
        state->focus == MATCHUP_FOCUS_RULES, 1, pointer
    );
}

static void draw_side_team_card(
    UiRect card, int side, const TeamData* team, TeamControlMode control, InputSource claimed_src,
    const KeyBindings* bindings, Language lang
)
{
    ui_draw_panel(card);

    // Top identity header stripe (P1 Cobalt Blue, P2 Amber-Gold, or calm neutral AI)
    UiRect header = {card.x + 2.0f, card.y + 2.0f, card.w - 4.0f, 66.0f};
    if (control != CONTROL_AI) {
        float rgba[4];
        ui_player_identity_rgba(control, rgba);
        render_draw_rect_2d(header.x, header.y, header.w, header.h, rgba[0], rgba[1], rgba[2], 0.96f);
        ui_draw_border_2d(card, 3.5f, rgba[0], rgba[1], rgba[2], 0.96f);
    } else {
        render_draw_rect_2d(header.x, header.y, header.w, header.h, 0.24f, 0.31f, 0.19f, 0.22f);
    }

    const char* side_label = i18n_get((side == 0) ? STR_TEAM_1 : STR_TEAM_2);
    int light_hdr_text = (control == CONTROL_PLAYER_1);
    float hr = light_hdr_text ? 0.97f : 0.08f;
    float hg = light_hdr_text ? 0.99f : 0.14f;
    float hb = light_hdr_text ? 0.95f : 0.05f;
    print_text_2d_rgba(
        side_label, (unsigned int)strlen(side_label), header.x + 20.0f, header.y + 17.0f, 32.0f, hr, hg, hb, 1.0f
    );

    if (control != CONTROL_AI) {
        ui_draw_player_badge((UiRect){header.x + header.w - 78.0f, header.y + 14.0f, 62.0f, 38.0f}, control, 26.0f);
    } else {
        const char* ai_lbl = i18n_get(STR_AI);
        float aw = get_text_width_2d(ai_lbl, (unsigned int)strlen(ai_lbl), 28.0f);
        print_text_2d_rgba(
            ai_lbl, (unsigned int)strlen(ai_lbl), header.x + header.w - 20.0f - aw, header.y + 19.0f, 28.0f, 0.15f,
            0.22f, 0.11f, 0.9f
        );
    }

    if (team != NULL) {
        // Club kit swatch + centered club name
        const float swatch_sz = 36.0f;
        const float gap = 14.0f;
        float max_name_w = card.w - 48.0f - swatch_sz - gap;
        float fitted = font_atlas_fit_size(
            get_font_atlas(), team->name, (unsigned int)strlen(team->name), max_name_w, 44.0f, 22.0f
        );
        float tw = get_text_width_2d(team->name, (unsigned int)strlen(team->name), fitted);
        float total_w = swatch_sz + gap + tw;
        float start_x = card.x + (card.w - total_w) * 0.5f;
        ui_draw_kit_swatch((UiRect){start_x, card.y + 98.0f, swatch_sz, swatch_sz}, &team->kit);
        draw_text_2d(
            team->name, start_x + swatch_sz + gap, card.y + 94.0f + (44.0f - fitted) * 0.5f, fitted, TEXT_ALIGN_LEFT
        );

        // Speed & Power bars
        float avg_speed = 0.0f;
        float avg_power = 0.0f;
        season_team_stat_averages(team, &avg_speed, &avg_power);

        const float bx = card.x + 32.0f;
        const float bw = card.w - 64.0f;
        char stat_buf[48];
        snprintf(stat_buf, sizeof(stat_buf), "%s  %.1f / 5.0", i18n_get(STR_COL_SPEED), avg_speed);
        draw_text_2d(stat_buf, bx, card.y + 178.0f, 26.0f, TEXT_ALIGN_LEFT);
        ui_draw_rating_bar(bx, card.y + 214.0f, bw, 20.0f, avg_speed, 5.0f, 0);

        snprintf(stat_buf, sizeof(stat_buf), "%s  %.1f / 5.0", i18n_get(STR_COL_POWER), avg_power);
        draw_text_2d(stat_buf, bx, card.y + 256.0f, 26.0f, TEXT_ALIGN_LEFT);
        ui_draw_rating_bar(bx, card.y + 292.0f, bw, 20.0f, avg_power, 5.0f, 1);

        // Standouts
        if (team->players && team->num_players > 0) {
            int fast_idx = 0;
            int strong_idx = 0;
            for (int i = 1; i < team->num_players; i++) {
                if (team->players[i].speed > team->players[fast_idx].speed) fast_idx = i;
                if (team->players[i].power > team->players[strong_idx].power) strong_idx = i;
            }
            char line[96];
            snprintf(
                line, sizeof(line), i18n_get(STR_UI_SCOUT_FASTEST_FMT), team->players[fast_idx].name,
                team->players[fast_idx].speed
            );
            draw_text_2d_fit(line, bx, card.y + 344.0f, bw, 26.0f, TEXT_ALIGN_LEFT);
            snprintf(
                line, sizeof(line), i18n_get(STR_UI_SCOUT_STRONGEST_FMT), team->players[strong_idx].name,
                team->players[strong_idx].power
            );
            draw_text_2d_fit(line, bx, card.y + 382.0f, bw, 26.0f, TEXT_ALIGN_LEFT);
        }
    }

    // Bottom controller badge pill
    UiRect foot = {card.x + 28.0f, card.y + card.h - 92.0f, card.w - 56.0f, 64.0f};
    if (control != CONTROL_AI) {
        float rgba[4];
        ui_player_identity_rgba(control, rgba);
        render_draw_rect_2d(foot.x, foot.y, foot.w, foot.h, rgba[0], rgba[1], rgba[2], 0.16f);
        ui_draw_border_2d(foot, 2.0f, rgba[0], rgba[1], rgba[2], 0.85f);
    } else {
        render_draw_rect_2d(foot.x, foot.y, foot.w, foot.h, 0.82f, 0.90f, 0.68f, 0.7f);
        ui_draw_border_2d(foot, 2.0f, 0.10f, 0.16f, 0.06f, 0.35f);
    }
    char ctrl_lbl[96];
    input_source_format_label(claimed_src, bindings, lang, ctrl_lbl, sizeof(ctrl_lbl));
    draw_text_2d_fit(ctrl_lbl, foot.x + foot.w * 0.5f, foot.y + 18.0f, foot.w - 28.0f, 28.0f, TEXT_ALIGN_CENTER);
}

static void draw_side_select_stage(
    const TeamSelectionState* state, const TeamData* teamData, const PointerState* pointer,
    const InputRouter* inputRouter
)
{
    const float center_x = VIRTUAL_WIDTH * 0.5f;
    const Language lang = i18n_get_language();
    const KeyBindings* bindings = key_config_get_active();

    draw_text_2d(i18n_get(STR_SIDE_SELECT_TITLE), center_x, 48.0f, 68.0f, TEXT_ALIGN_CENTER);

    char summary[96];
    if (state->match_kind == QUICK_MATCH_HOMERUN_CONTEST) {
        snprintf(summary, sizeof(summary), i18n_get(STR_SIDE_SELECT_SUMMARY_CONTEST_FMT), state->contest_pairs);
    } else {
        snprintf(summary, sizeof(summary), i18n_get(STR_SIDE_SELECT_SUMMARY_NORMAL_FMT), state->innings);
    }
    draw_text_2d_fit(summary, center_x, 128.0f, 900.0f, 32.0f, TEXT_ALIGN_CENTER);

    InputSource present[INPUT_SRC_COUNT];
    int present_count = collect_present_sources(inputRouter, present);
    InputSource left_src = find_claimed_source(state, present, present_count, SIDE_SELECT_LEFT);
    InputSource right_src = find_claimed_source(state, present, present_count, SIDE_SELECT_RIGHT);

    TeamControlMode c1 = CONTROL_AI;
    TeamControlMode c2 = CONTROL_AI;
    InputSource pad0 = INPUT_SRC_NONE;
    InputSource pad1 = INPUT_SRC_NONE;
    resolve_side_controls(left_src, right_src, &c1, &c2, &pad0, &pad1);

    const TeamData* t1 =
        (teamData && state->team1 >= 0 && state->team1 < state->num_teams) ? &teamData[state->team1] : NULL;
    const TeamData* t2 =
        (teamData && state->team2 >= 0 && state->team2 < state->num_teams) ? &teamData[state->team2] : NULL;
    draw_side_team_card(side_team_card_rect(0), 0, t1, c1, left_src, bindings, lang);
    draw_side_team_card(side_team_card_rect(1), 1, t2, c2, right_src, bindings, lang);

    // Center Controllers Lane
    UiRect lane = side_center_panel_rect();
    ui_draw_panel(lane);
    draw_text_2d(i18n_get(STR_SIDE_SELECT_CONTROLLERS), center_x, lane.y + 20.0f, 34.0f, TEXT_ALIGN_CENTER);
    draw_text_2d_fit(
        i18n_get(STR_SIDE_SELECT_HINT), center_x, lane.y + 62.0f, lane.w - 40.0f, 24.0f, TEXT_ALIGN_CENTER
    );

    for (int i = 0; i < present_count; i++) {
        InputSource src = present[i];
        SideSelectSide side = state->source_side[src];
        UiRect row = side_device_row_rect(i);

        // Track rail backdrop
        render_draw_rect_2d(row.x, row.y, row.w, row.h, 0.80f, 0.88f, 0.66f, 0.65f);
        ui_draw_border_2d(row, 1.5f, 0.08f, 0.14f, 0.05f, 0.30f);

        int can_left = (side == SIDE_SELECT_RIGHT) ||
                       (side == SIDE_SELECT_CENTER && (left_src == INPUT_SRC_NONE || left_src == src));
        int can_right = (side == SIDE_SELECT_LEFT) ||
                        (side == SIDE_SELECT_CENTER && (right_src == INPUT_SRC_NONE || right_src == src));

        ui_draw_button(side_device_left_btn_rect(row), "<", 30.0f, UI_BTN_SUBTLE, 0, can_left, pointer);
        ui_draw_button(side_device_right_btn_rect(row), ">", 30.0f, UI_BTN_SUBTLE, 0, can_right, pointer);

        // Slideable device pill
        UiRect pill = side_device_pill_rect(row, side);
        TeamControlMode pill_ctrl = CONTROL_AI;
        if (side == SIDE_SELECT_LEFT) pill_ctrl = c1;
        if (side == SIDE_SELECT_RIGHT) pill_ctrl = c2;

        if (pill_ctrl != CONTROL_AI) {
            float rgba[4];
            ui_player_identity_rgba(pill_ctrl, rgba);
            render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, rgba[0], rgba[1], rgba[2], 0.94f);
            ui_draw_border_2d(pill, 2.5f, 0.05f, 0.10f, 0.04f, 0.95f);
        } else {
            render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, 0.95f, 0.98f, 0.88f, 0.96f);
            ui_draw_border_2d(pill, 2.0f, 0.08f, 0.16f, 0.05f, 0.65f);
        }

        char label[96];
        input_source_format_label(src, bindings, lang, label, sizeof(label));
        const float text_x = (pill_ctrl != CONTROL_AI) ? (pill.x + 68.0f) : (pill.x + pill.w * 0.5f);
        const float max_w = (pill_ctrl != CONTROL_AI) ? (pill.w - 82.0f) : (pill.w - 24.0f);
        const float fitted =
            font_atlas_fit_size(get_font_atlas(), label, (unsigned int)strlen(label), max_w, 26.0f, 17.0f);
        const float ty = pill.y + (pill.h - fitted) * 0.5f;

        if (pill_ctrl != CONTROL_AI) {
            ui_draw_player_badge((UiRect){pill.x + 10.0f, pill.y + 14.0f, 48.0f, 36.0f}, pill_ctrl, 22.0f);
            const int light_pill = (pill_ctrl == CONTROL_PLAYER_1);
            print_text_2d_rgba(
                label, (unsigned int)strlen(label), text_x, ty, fitted, light_pill ? 0.97f : 0.08f,
                light_pill ? 0.99f : 0.07f, light_pill ? 0.95f : 0.02f, 1.0f
            );
        } else {
            float tw = get_text_width_2d(label, (unsigned int)strlen(label), fitted);
            print_text_2d_rgba(
                label, (unsigned int)strlen(label), text_x - tw * 0.5f, ty, fitted, 0.08f, 0.14f, 0.05f, 1.0f
            );
        }
    }

    StringId cta = (state->match_kind == QUICK_MATCH_HOMERUN_CONTEST) ? STR_SIDE_SELECT_CONTINUE_CONTEST
                                                                      : STR_SIDE_SELECT_CONTINUE_LINEUP;
    ui_draw_button(side_continue_btn_rect(), i18n_get(cta), 36.0f, UI_BTN_PRIMARY, 1, 1, pointer);
}

void draw_team_selection_menu(
    const TeamSelectionState* state, const TeamData* teamData, const PointerState* pointer,
    const InputRouter* inputRouter, const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);
    ui_draw_back_button(pointer);

    if (state->state == TEAM_SELECTION_STAGE_SIDE_SELECT) {
        draw_side_select_stage(state, teamData, pointer, inputRouter);
    } else {
        draw_matchup_stage(state, teamData, pointer, rs);
    }
}
