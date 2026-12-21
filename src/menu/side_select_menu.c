#include "side_select_menu.h"

#include <stdio.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "season.h"
#include "i18n.h"
#include "key_config.h"
#include "kit_atlas.h"
#include "render.h"
#include "team_data.h"
#include "ui_layout.h"

// --- Geometry (1920x1080 virtual coordinates) ---

static UiRect side_team_card_rect(int side)
{
    return (side == 0) ? (UiRect){76.0f, 188.0f, 510.0f, 596.0f} : (UiRect){1334.0f, 188.0f, 510.0f, 596.0f};
}

static UiRect side_center_panel_rect(void)
{
    return (UiRect){616.0f, 188.0f, 688.0f, 596.0f};
}

static UiRect side_device_row_rect(int visible_index, int count)
{
    const float step = count > 5 ? 480.0f / (float)count : 92.0f;
    return (UiRect){642.0f, 292.0f + (float)visible_index * step, 636.0f, step - 14.0f};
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

// --- Seating: pure helpers over the devices present ---

// The physical devices connected now, in source order.
static int collect_present_sources(const InputRouter* router, InputSource out[INPUT_SRC_COUNT])
{
    int count = 0;
    for (int s = 0; router != NULL && s < INPUT_SRC_COUNT; s++) {
        if (router->present[s]) out[count++] = (InputSource)s;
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
    const SideSelectState* state, const InputSource present[INPUT_SRC_COUNT], int present_count, SideSelectSide side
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
    SideSelectState* state, const InputRouter* router, InputSource present[INPUT_SRC_COUNT], int* out_count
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

    if (state->fixed_side != SIDE_SELECT_CENTER &&
        find_claimed_source(state, present, count, state->fixed_side) == INPUT_SRC_NONE) {
        state->seated = 0;
    }
    // Solo play is one confirm away, even when the Season's club is Team 2.
    if (!state->seated && count > 0) {
        for (int s = 0; s < INPUT_SRC_COUNT; s++) {
            state->source_side[s] = SIDE_SELECT_CENTER;
        }
        InputSource preferred = present[0];
        if (router && source_in_list(router->last_active_source, present, count)) {
            preferred = router->last_active_source;
        }
        state->source_side[preferred] = state->fixed_side == SIDE_SELECT_CENTER ? SIDE_SELECT_LEFT : state->fixed_side;
        state->seated = 1;
    }
}

static void slide_source(
    SideSelectState* state, InputSource src, int delta, const InputSource present[INPUT_SRC_COUNT], int present_count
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

void enter_side_select(SideSelectState* state, SideSelectSide fixed_side)
{
    memset(state, 0, sizeof(*state));
    state->fixed_side = fixed_side;
}

// Who plays each team, from which device: Left is Team 1 and Right is Team 2.
static void side_select_seating(
    const SideSelectState* state, const InputRouter* router, TeamControlMode control[2],
    InputSource pad_source[HUMAN_PAD_COUNT]
)
{
    InputSource present[INPUT_SRC_COUNT];
    const int present_count = collect_present_sources(router, present);
    const InputSource left_src = find_claimed_source(state, present, present_count, SIDE_SELECT_LEFT);
    const InputSource right_src = find_claimed_source(state, present, present_count, SIDE_SELECT_RIGHT);
    resolve_side_controls(left_src, right_src, &control[0], &control[1], &pad_source[0], &pad_source[1]);
}

void finish_side_select(const SideSelectState* state, InputRouter* router, GameSetup* setup)
{
    TeamControlMode control[2] = {CONTROL_AI, CONTROL_AI};
    InputSource pad_source[HUMAN_PAD_COUNT] = {INPUT_SRC_NONE, INPUT_SRC_NONE};
    side_select_seating(state, router, control, pad_source);
    setup->teams[0].control = control[0];
    setup->teams[1].control = control[1];

    // The seated devices drive the match's pads until the match is over; nobody seated leaves every device free.
    input_router_set_match_routing(router, pad_source[0], pad_source[1]);
}

// A click on a device's pill: off its team if it holds one, else onto the first free team.
static void toggle_seat(SideSelectState* state, InputSource src, const InputSource present[INPUT_SRC_COUNT], int count)
{
    if (state->source_side[src] != SIDE_SELECT_CENTER) {
        state->source_side[src] = SIDE_SELECT_CENTER;
    } else if (find_claimed_source(state, present, count, SIDE_SELECT_LEFT) == INPUT_SRC_NONE) {
        state->source_side[src] = SIDE_SELECT_LEFT;
    } else if (find_claimed_source(state, present, count, SIDE_SELECT_RIGHT) == INPUT_SRC_NONE) {
        state->source_side[src] = SIDE_SELECT_RIGHT;
    }
}

// The pointer's controls: each device row's arrows and pill, the team cards when one device is alone, Continue.
static ScreenResult side_select_pointer(
    SideSelectState* state, const PointerState* pointer, const InputSource present[INPUT_SRC_COUNT], int count
)
{
    if (!pointer || !pointer->active) return SCREEN_STAY;
    if (ui_button_interact(side_continue_btn_rect(), pointer, 1).clicked) return SCREEN_DONE;
    for (int i = 0; i < count; i++) {
        const InputSource src = present[i];
        const UiRect row = side_device_row_rect(i, count);
        if (ui_button_interact(side_device_left_btn_rect(row), pointer, 1).clicked) {
            slide_source(state, src, -1, present, count);
        } else if (ui_button_interact(side_device_right_btn_rect(row), pointer, 1).clicked) {
            slide_source(state, src, 1, present, count);
        } else if (ui_button_interact(side_device_pill_rect(row, state->source_side[src]), pointer, 1).clicked) {
            toggle_seat(state, src, present, count);
        }
    }
    // One device alone (a phone): a tap on a team card seats it there, or stands it up again.
    if (count == 1) {
        const InputSource only = present[0];
        for (int side = 0; side < 2; side++) {
            const SideSelectSide team = (side == 0) ? SIDE_SELECT_LEFT : SIDE_SELECT_RIGHT;
            if (ui_button_interact(side_team_card_rect(side), pointer, 1).clicked) {
                state->source_side[only] = (state->source_side[only] == team) ? SIDE_SELECT_CENTER : team;
            }
        }
    }
    return SCREEN_STAY;
}

ScreenResult update_side_select_menu(SideSelectState* state, const PointerState* pointer, const InputRouter* router)
{
    InputSource present[INPUT_SRC_COUNT];
    int present_count = 0;
    sync_side_select_presence(state, router, present, &present_count);

    if (state->fixed_side != SIDE_SELECT_CENTER) {
        for (int i = 0; i < present_count; i++) {
            const UiNav nav = ui_nav_from_source(router, present[i]);
            if (nav.back) return SCREEN_BACK;
            if (nav.confirm || nav.left || nav.right ||
                ui_button_interact(side_device_row_rect(i, present_count), pointer, 1).clicked) {
                memset(state->source_side, 0, sizeof(state->source_side));
                state->source_side[present[i]] = state->fixed_side;
                return nav.confirm ? SCREEN_DONE : SCREEN_STAY;
            }
        }
        return ui_button_interact(side_continue_btn_rect(), pointer, present_count > 0).clicked ? SCREEN_DONE
                                                                                                : SCREEN_STAY;
    }

    // Every device speaks for itself: its Left and Right slide it between the teams, and any device's Action 1
    // starts and Action 2 (or the pause key) steps back.
    for (int i = 0; i < present_count; i++) {
        const UiNav nav = ui_nav_from_source(router, present[i]);
        if (nav.back) return SCREEN_BACK;
        if (nav.confirm) return SCREEN_DONE;
        if (nav.left || nav.right) slide_source(state, present[i], nav.left ? -1 : 1, present, present_count);
    }
    return side_select_pointer(state, pointer, present, present_count);
}

// --- Drawing ---

static void draw_side_team_card(
    UiRect card, int side, const TeamData* team, const TeamKit* kit, TeamControlMode control, InputSource claimed_src,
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

    const char* side_label = i18n_get(lang, (side == 0) ? STR_TEAM_1 : STR_TEAM_2);
    int light_hdr_text = (control == CONTROL_PLAYER_1);
    float hr = light_hdr_text ? 0.97f : 0.08f;
    float hg = light_hdr_text ? 0.99f : 0.14f;
    float hb = light_hdr_text ? 0.95f : 0.05f;
    print_text_2d_rgba(
        side_label, (unsigned int)strlen(side_label), header.x + 20.0f, header.y + 17.0f, ui_text_unchecked(32.0f), hr,
        hg, hb, 1.0f
    );

    if (control != CONTROL_AI) {
        ui_draw_player_badge(
            (UiRect){header.x + header.w - 78.0f, header.y + 14.0f, 62.0f, 38.0f}, control, ui_text_unchecked(26.0f),
            lang
        );
    } else {
        const char* ai_lbl = i18n_get(lang, STR_AI);
        float aw = get_text_width_2d(ai_lbl, (unsigned int)strlen(ai_lbl), ui_text_unchecked(28.0f));
        print_text_2d_rgba(
            ai_lbl, (unsigned int)strlen(ai_lbl), header.x + header.w - 20.0f - aw, header.y + 19.0f,
            ui_text_unchecked(28.0f), 0.15f, 0.22f, 0.11f, 0.9f
        );
    }

    if (team != NULL) {
        // Club kit swatch + centered club name
        const float swatch_sz = 36.0f;
        const float gap = 14.0f;
        float max_name_w = card.w - 48.0f - swatch_sz - gap;
        float fitted = font_atlas_fit_size(
            get_font_atlas(), team->name, (unsigned int)strlen(team->name), max_name_w, 44.0f, 20.0f
        );
        float tw = get_text_width_2d(team->name, (unsigned int)strlen(team->name), ui_text_unchecked(fitted));
        float total_w = swatch_sz + gap + tw;
        float start_x = card.x + (card.w - total_w) * 0.5f;
        ui_draw_kit_swatch((UiRect){start_x, card.y + 98.0f, swatch_sz, swatch_sz}, kit);
        draw_text_2d(
            team->name, start_x + swatch_sz + gap, card.y + 94.0f + (44.0f - fitted) * 0.5f, ui_text_unchecked(fitted),
            TEXT_ALIGN_LEFT
        );

        // Speed & Power bars
        float avg_speed = 0.0f;
        float avg_power = 0.0f;
        season_team_stat_averages(team, &avg_speed, &avg_power);

        const float bx = card.x + 32.0f;
        const float bw = card.w - 64.0f;
        char stat_buf[48];
        snprintf(stat_buf, sizeof(stat_buf), "%s  %.1f / 5.0", i18n_get(lang, STR_COL_SPEED), avg_speed);
        draw_text_2d(stat_buf, bx, card.y + 178.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);
        ui_draw_rating_bar(bx, card.y + 214.0f, bw, 20.0f, avg_speed, 5.0f, 0);

        snprintf(stat_buf, sizeof(stat_buf), "%s  %.1f / 5.0", i18n_get(lang, STR_COL_POWER), avg_power);
        draw_text_2d(stat_buf, bx, card.y + 256.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);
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
                line, sizeof(line), i18n_get(lang, STR_UI_SCOUT_FASTEST_FMT), team->players[fast_idx].name,
                team->players[fast_idx].speed
            );
            draw_text_2d_fit(line, bx, card.y + 344.0f, bw, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);
            snprintf(
                line, sizeof(line), i18n_get(lang, STR_UI_SCOUT_STRONGEST_FMT), team->players[strong_idx].name,
                team->players[strong_idx].power
            );
            draw_text_2d_fit(line, bx, card.y + 382.0f, bw, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);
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
    draw_text_2d_fit(
        ctrl_lbl, foot.x + foot.w * 0.5f, foot.y + 18.0f, foot.w - 28.0f, ui_text_unchecked(28.0f), TEXT_ALIGN_CENTER
    );
}

void draw_side_select_menu(
    const SideSelectState* state, const GameSetup* setup, const MatchTeams* teams, const PointerState* pointer,
    const InputRouter* inputRouter, const KeyBindings* bindings, const ScreenGeometry* screen, Language lang,
    ResourceManager* rm
)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const float center_x = VIRTUAL_WIDTH * 0.5f;

    const int fixed = state->fixed_side != SIDE_SELECT_CENTER;
    draw_text_2d(
        i18n_get(lang, fixed ? STR_CHOOSE_CONTROLLER : STR_SIDE_SELECT_TITLE), center_x, 48.0f,
        ui_text_unchecked(68.0f), TEXT_ALIGN_CENTER
    );

    char summary[96];
    const int contest = (setup->game_mode == GAME_MODE_HOMERUN_CONTEST);
    if (contest) {
        snprintf(summary, sizeof(summary), i18n_get(lang, STR_SIDE_SELECT_SUMMARY_CONTEST_FMT), setup->contest_pairs);
    } else {
        snprintf(
            summary, sizeof(summary), i18n_get(lang, STR_SIDE_SELECT_SUMMARY_NORMAL_FMT),
            setup->half_innings_in_period / 2
        );
    }
    draw_text_2d_fit(summary, center_x, 128.0f, 900.0f, ui_text_unchecked(32.0f), TEXT_ALIGN_CENTER);

    InputSource present[INPUT_SRC_COUNT];
    int present_count = collect_present_sources(inputRouter, present);
    InputSource left_src = find_claimed_source(state, present, present_count, SIDE_SELECT_LEFT);
    InputSource right_src = find_claimed_source(state, present, present_count, SIDE_SELECT_RIGHT);

    TeamControlMode c1 = CONTROL_AI;
    TeamControlMode c2 = CONTROL_AI;
    InputSource pad0 = INPUT_SRC_NONE;
    InputSource pad1 = INPUT_SRC_NONE;
    resolve_side_controls(left_src, right_src, &c1, &c2, &pad0, &pad1);

    TeamKit kits[2];
    kit_resolve_matchup(teams->team_data, teams->num_teams, teams->team_ids[0], teams->team_ids[1], kits);
    const TeamControlMode controls[] = {c1, c2};
    const InputSource sources[] = {left_src, right_src};
    for (int side = 0; side < 2; side++) {
        const int id = teams->team_ids[side];
        const TeamData* team = teams->team_data && id >= 0 && id < teams->num_teams ? &teams->team_data[id] : NULL;
        draw_side_team_card(
            side_team_card_rect(side), side, team, &kits[side], controls[side], sources[side], bindings, lang
        );
    }

    // Center Controllers Lane
    UiRect lane = side_center_panel_rect();
    ui_draw_panel(lane);
    draw_text_2d(
        i18n_get(lang, STR_SIDE_SELECT_CONTROLLERS), center_x, lane.y + 20.0f, ui_text_unchecked(34.0f),
        TEXT_ALIGN_CENTER
    );
    draw_text_2d_fit(
        i18n_get(lang, fixed ? STR_CHOOSE_CONTROLLER_HINT : STR_SIDE_SELECT_HINT), center_x, lane.y + 62.0f,
        lane.w - 40.0f, ui_text_unchecked(24.0f), TEXT_ALIGN_CENTER
    );

    for (int i = 0; i < present_count; i++) {
        InputSource src = present[i];
        SideSelectSide side = state->source_side[src];
        UiRect row = side_device_row_rect(i, present_count);

        // Track rail backdrop
        render_draw_rect_2d(row.x, row.y, row.w, row.h, 0.80f, 0.88f, 0.66f, 0.65f);
        ui_draw_border_2d(row, 1.5f, 0.08f, 0.14f, 0.05f, 0.30f);

        int can_left = (side == SIDE_SELECT_RIGHT) ||
                       (side == SIDE_SELECT_CENTER && (left_src == INPUT_SRC_NONE || left_src == src));
        int can_right = (side == SIDE_SELECT_LEFT) ||
                        (side == SIDE_SELECT_CENTER && (right_src == INPUT_SRC_NONE || right_src == src));

        if (!fixed) {
            ui_draw_button(
                side_device_left_btn_rect(row), "<", ui_text_unchecked(30.0f), UI_BTN_SUBTLE, 0, can_left, pointer
            );
            ui_draw_button(
                side_device_right_btn_rect(row), ">", ui_text_unchecked(30.0f), UI_BTN_SUBTLE, 0, can_right, pointer
            );
        } else if (ui_button_interact(row, pointer, 1).hovered) {
            ui_draw_focus_ring(row);
        }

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
            ui_draw_player_badge(
                (UiRect){pill.x + 10.0f, pill.y + (pill.h - 36.0f) * 0.5f, 48.0f, 36.0f}, pill_ctrl,
                ui_text_unchecked(22.0f), lang
            );
            const int light_pill = (pill_ctrl == CONTROL_PLAYER_1);
            print_text_2d_rgba(
                label, (unsigned int)strlen(label), text_x, ty, ui_text_unchecked(fitted), light_pill ? 0.97f : 0.08f,
                light_pill ? 0.99f : 0.07f, light_pill ? 0.95f : 0.02f, 1.0f
            );
        } else {
            float tw = get_text_width_2d(label, (unsigned int)strlen(label), ui_text_unchecked(fitted));
            print_text_2d_rgba(
                label, (unsigned int)strlen(label), text_x - tw * 0.5f, ty, ui_text_unchecked(fitted), 0.08f, 0.14f,
                0.05f, 1.0f
            );
        }
    }

    StringId cta = contest ? STR_SIDE_SELECT_CONTINUE_CONTEST : STR_SIDE_SELECT_CONTINUE_LINEUP;
    ui_draw_button(
        side_continue_btn_rect(), i18n_get(lang, cta), ui_text_unchecked(36.0f), UI_BTN_PRIMARY, 1,
        !fixed || present_count > 0, pointer
    );
}
