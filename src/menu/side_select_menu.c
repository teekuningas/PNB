#include "side_select_menu.h"

#include <stdio.h>
#include <string.h>
#include "font.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "i18n.h"
#include "key_config.h"
#include "kit_atlas.h"
#include "render.h"
#include "team_data.h"
#include "team_scout.h"
#include "ui_layout.h"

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

// --- Layout ---

#define SIDE_PAD 14.0f
#define SIDE_LANE_HEADING 44.0f
#define SIDE_ROW_GAP 12.0f
#define SIDE_CARD_LEAST 330.0f
#define SIDE_CARD_NARROWEST 210.0f
#define SIDE_CARD_MOST 520.0f
#define SIDE_LANE_LEAST 460.0f
#define SIDE_LANE_WANT 520.0f
#define SIDE_CARD_HEAD 52.0f
#define SIDE_CARD_NAME 44.0f
#define SIDE_CARD_FOOT 48.0f

static float side_card_height(float w)
{
    return SIDE_CARD_HEAD + SIDE_CARD_NAME + team_scout_height(w - 2.0f * SIDE_PAD) + SIDE_CARD_FOOT + 4.0f * SIDE_PAD;
}

static StringId side_select_title(const SideSelectState* state)
{
    return state->fixed_side != SIDE_SELECT_CENTER ? STR_CHOOSE_CONTROLLER : STR_SIDE_SELECT_TITLE;
}

// The pill takes most of the way between the arrows, and stands at its left, its middle or its right.
static SideDeviceRow side_device_row(UiRect row, SideSelectSide side, float arrow_w)
{
    SideDeviceRow at = {.row = row};
    const UiCut left = ui_cut_left(row, arrow_w, 8.0f);
    const UiCut right = ui_cut_right(left.rest, arrow_w, 8.0f);
    at.left = left.strip;
    at.right = right.strip;
    const UiRect track = right.rest;
    const float pill_w = (track.w < 450.0f ? 0.86f : 0.68f) * track.w;
    at.pill = (UiRect){track.x + 0.5f * (float)(side + 1) * (track.w - pill_w), track.y, pill_w, track.h};
    return at;
}

SideSelectLayout side_select_layout(const SideSelectState* state, const InputRouter* router, const UiFrame* ui)
{
    InputSource present[INPUT_SRC_COUNT];
    const int count = collect_present_sources(router, present);
    const float control_h = ui_control_height(&ui->metrics);
    const float across = ui->safe.w - 2.0f * ui_margin(ui);
    const float lane_h = SIDE_LANE_HEADING + ui_grid_height(count, 1, control_h, SIDE_ROW_GAP) + 3.0f * SIDE_PAD;
    // Side by side where the three have room to be generous, or where the frame is too short to stack them.
    const float half_w = 0.5f * (across - UI_GAP);
    const float stacked_h = side_card_height(half_w) + UI_GAP + lane_h;
    const float beside_cards = across - SIDE_LANE_LEAST - 2.0f * UI_GAP;
    const int three_abreast = beside_cards >= 2.0f * SIDE_CARD_LEAST ||
                              (beside_cards >= 2.0f * SIDE_CARD_NARROWEST && stacked_h > 0.7f * ui->safe.h);
    float card_w = 0.28f * across;
    const float beside_wanted = across - SIDE_LANE_WANT - 2.0f * UI_GAP;
    const float card_cap = beside_wanted >= 2.0f * SIDE_CARD_NARROWEST ? 0.5f * beside_wanted : 0.5f * beside_cards;
    if (card_w > card_cap) card_w = card_cap;
    if (card_w > SIDE_CARD_MOST) card_w = SIDE_CARD_MOST;
    if (!three_abreast) card_w = half_w;
    const float card_h = side_card_height(card_w);

    SideSelectLayout layout = {0};
    const UiScaffoldNeeds needs = {
        .body_h = three_abreast ? (card_h > lane_h ? card_h : lane_h) : card_h + UI_GAP + lane_h,
        .dock_rows = 1,
    };
    layout.at = ui_scaffold(ui, &needs);
    const UiRect body = ui_rest(layout.at.body, needs.body_h);
    UiRect cards = body;
    if (!three_abreast) {
        // The devices keep their rows; the cards take what is left, and their scouts step aside where that is too
        // little.
        const float left = body.h - UI_GAP - lane_h;
        const float bare_h = side_card_height(card_w) - team_scout_height(card_w - 2.0f * SIDE_PAD);
        cards.h = left < bare_h ? bare_h : (left < card_h ? left : card_h);
    }
    layout.card[0] = ui_cut_left(cards, card_w, 0.0f).strip;
    layout.card[1] = ui_cut_right(cards, card_w, 0.0f).strip;
    layout.lane = three_abreast ? (UiRect){body.x + card_w + UI_GAP, body.y, body.w - 2.0f * (card_w + UI_GAP), body.h}
                                : ui_cut_top(body, cards.h, UI_GAP).rest;

    const UiCut head = ui_cut_top(ui_inset(layout.lane, SIDE_PAD), SIDE_LANE_HEADING, SIDE_PAD);
    layout.lane_heading = head.strip;
    // More devices than the lane has rows for share what height there is.
    const float room = (head.rest.h + SIDE_ROW_GAP) / (float)(count > 0 ? count : 1) - SIDE_ROW_GAP;
    const float row_h = room < control_h ? room : control_h;
    for (int i = 0; i < count; i++) {
        const UiRect row = ui_grid_cell(head.rest, 1, row_h, 0.0f, SIDE_ROW_GAP, i);
        layout.device[i] = side_device_row(row, state->source_side[present[i]], control_h);
    }
    return layout;
}

// The pointer's controls: each device row's arrows and pill, the team cards when one device is alone, Continue.
static ScreenResult side_select_pointer(
    SideSelectState* state, const SideSelectLayout* layout, const PointerState* pointer,
    const InputSource present[INPUT_SRC_COUNT], int count
)
{
    if (!pointer || !pointer->active) return SCREEN_STAY;
    if (ui_button_interact(layout->at.way_on, pointer, 1).clicked) return SCREEN_DONE;
    for (int i = 0; i < count; i++) {
        const InputSource src = present[i];
        const SideDeviceRow* row = &layout->device[i];
        if (ui_button_interact(row->left, pointer, 1).clicked) {
            slide_source(state, src, -1, present, count);
        } else if (ui_button_interact(row->right, pointer, 1).clicked) {
            slide_source(state, src, 1, present, count);
        } else if (ui_button_interact(row->pill, pointer, 1).clicked) {
            toggle_seat(state, src, present, count);
        }
    }
    // One device alone (a phone): a tap on a team card seats it there, or stands it up again.
    if (count == 1) {
        const InputSource only = present[0];
        for (int side = 0; side < 2; side++) {
            const SideSelectSide team = (side == 0) ? SIDE_SELECT_LEFT : SIDE_SELECT_RIGHT;
            if (ui_button_interact(layout->card[side], pointer, 1).clicked) {
                state->source_side[only] = (state->source_side[only] == team) ? SIDE_SELECT_CENTER : team;
            }
        }
    }
    return SCREEN_STAY;
}

ScreenResult update_side_select_menu(
    SideSelectState* state, const PointerState* pointer, const InputRouter* router, const UiFrame* ui
)
{
    InputSource present[INPUT_SRC_COUNT];
    int present_count = 0;
    sync_side_select_presence(state, router, present, &present_count);
    const SideSelectLayout layout = side_select_layout(state, router, ui);

    if (state->fixed_side != SIDE_SELECT_CENTER) {
        for (int i = 0; i < present_count; i++) {
            const UiNav nav = ui_nav_from_source(router, present[i]);
            if (nav.back) return SCREEN_BACK;
            if (nav.confirm || nav.left || nav.right || ui_button_interact(layout.device[i].row, pointer, 1).clicked) {
                memset(state->source_side, 0, sizeof(state->source_side));
                state->source_side[present[i]] = state->fixed_side;
                return nav.confirm ? SCREEN_DONE : SCREEN_STAY;
            }
        }
        return ui_button_interact(layout.at.way_on, pointer, present_count > 0).clicked ? SCREEN_DONE : SCREEN_STAY;
    }

    // Every device speaks for itself: its Left and Right slide it between the teams, and any device's Action 1
    // starts and Action 2 (or the pause key) steps back.
    for (int i = 0; i < present_count; i++) {
        const UiNav nav = ui_nav_from_source(router, present[i]);
        if (nav.back) return SCREEN_BACK;
        if (nav.confirm) return SCREEN_DONE;
        if (nav.left || nav.right) slide_source(state, present[i], nav.left ? -1 : 1, present, present_count);
    }
    return side_select_pointer(state, &layout, pointer, present, present_count);
}

// --- Drawing ---

static void
draw_words_on_identity(const char* text, float x, float cy, float w, UiTextSize size, TeamControlMode control)
{
    // Cobalt carries light words; amber and the AI's quiet green carry dark ones.
    ui_draw_words_left(text, x, cy, w, size, control == CONTROL_PLAYER_1);
}

// The wash of the player's colour behind a team's own things, or the AI's quiet green.
static void draw_identity_ground(UiRect r, TeamControlMode control, float strength)
{
    float rgba[4] = {0.24f, 0.31f, 0.19f, 1.0f};
    if (control != CONTROL_AI) ui_player_identity_rgba(control, rgba);
    render_draw_rect_2d(r.x, r.y, r.w, r.h, rgba[0], rgba[1], rgba[2], control == CONTROL_AI ? 0.2f : strength);
}

typedef struct {
    int side;
    const TeamData* team;
    const TeamKit* kit;
    TeamControlMode control;
    InputSource source;
} SideTeam;

static void draw_side_team_card(
    UiRect card, const SideTeam* shown, const KeyBindings* bindings, const UiMetrics* metrics, Language lang
)
{
    const TeamControlMode control = shown->control;
    const UiTextSize label = ui_text(metrics, UI_TEXT_LABEL);
    const UiTextSize caption = ui_text(metrics, UI_TEXT_CAPTION);
    ui_draw_panel(card);

    const UiCut head = ui_cut_top(card, SIDE_CARD_HEAD, SIDE_PAD);
    draw_identity_ground(head.strip, control, 0.96f);
    const UiRect bar = ui_inset(head.strip, SIDE_PAD);
    const float bar_cy = bar.y + 0.5f * bar.h;
    const float badge_w = control == CONTROL_AI ? 0.0f : 56.0f;
    draw_words_on_identity(
        i18n_get(lang, shown->side == 0 ? STR_TEAM_1 : STR_TEAM_2), bar.x, bar_cy, bar.w - badge_w - SIDE_PAD, label,
        control
    );
    ui_draw_player_badge((UiRect){bar.x + bar.w - badge_w, bar_cy - 17.0f, badge_w, 34.0f}, control, caption, lang);

    // Who plays the team, along the card's foot.
    const UiRect inner = {card.x + SIDE_PAD, head.rest.y, card.w - 2.0f * SIDE_PAD, head.rest.h - SIDE_PAD};
    const UiCut foot = ui_cut_bottom(inner, SIDE_CARD_FOOT, SIDE_PAD);
    draw_identity_ground(foot.strip, control, 0.16f);
    char player[96];
    input_source_format_label(shown->source, bindings, lang, player, sizeof(player));
    ui_draw_words_fitted(
        player, foot.strip.x + 0.5f * foot.strip.w, foot.strip.y + 0.5f * foot.strip.h, foot.strip.w - SIDE_PAD,
        caption, 0.0f, 0.0f, 0.0f, 1.0f
    );

    if (shown->team == NULL) return;
    const float swatch = 30.0f;
    const UiCut name = ui_cut_top(foot.rest, SIDE_CARD_NAME, 0.5f * SIDE_PAD);
    const UiCut kit = ui_cut_left(name.strip, swatch, 10.0f);
    const float name_cy = name.strip.y + 0.5f * name.strip.h;
    ui_draw_kit_swatch((UiRect){kit.strip.x, name_cy - 0.5f * swatch, swatch, swatch}, shown->kit);
    ui_draw_words_left(shown->team->name, kit.rest.x, name_cy, kit.rest.w, ui_text(metrics, UI_TEXT_HEADING), 0);
    UiRect scout = name.rest;
    const float full_scout = team_scout_height(scout.w);
    if (full_scout <= scout.h + 1.0f) scout.h = full_scout;
    draw_team_scout(scout, shown->team, metrics, lang);
}

static void draw_side_device(
    const SideDeviceRow* at, const char* label, TeamControlMode control, const UiMetrics* metrics, Language lang
)
{
    const UiRect pill = at->pill;
    const UiTextSize size = ui_text(metrics, UI_TEXT_CAPTION);
    const float cy = pill.y + 0.5f * pill.h;
    if (control == CONTROL_AI) {
        render_draw_rect_2d(pill.x, pill.y, pill.w, pill.h, 0.95f, 0.98f, 0.88f, 0.96f);
        ui_draw_border_2d(pill, 2.0f, 0.08f, 0.16f, 0.05f, 0.65f);
        ui_draw_words_fitted(label, pill.x + 0.5f * pill.w, cy, pill.w - 16.0f, size, 0.0f, 0.0f, 0.0f, 1.0f);
        return;
    }
    draw_identity_ground(pill, control, 0.94f);
    ui_draw_border_2d(pill, 2.5f, 0.05f, 0.10f, 0.04f, 0.95f);
    const UiCut badge = ui_cut_left(ui_inset(pill, 8.0f), 42.0f, 8.0f);
    ui_draw_player_badge((UiRect){badge.strip.x, cy - 17.0f, badge.strip.w, 34.0f}, control, size, lang);
    draw_words_on_identity(label, badge.rest.x, cy, badge.rest.w, size, control);
}

void draw_side_select_menu(
    const SideSelectState* state, const GameSetup* setup, const MatchTeams* teams, const PointerState* pointer,
    const InputRouter* inputRouter, const KeyBindings* bindings, const UiFrame* ui, const ScreenGeometry* screen,
    Language lang, ResourceManager* rm
)
{
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const UiMetrics* m = &ui->metrics;
    const SideSelectLayout layout = side_select_layout(state, inputRouter, ui);
    const int fixed = state->fixed_side != SIDE_SELECT_CENTER;
    const int contest = (setup->game_mode == GAME_MODE_HOMERUN_CONTEST);
    char summary[96];
    snprintf(
        summary, sizeof(summary),
        i18n_get(lang, contest ? STR_SIDE_SELECT_SUMMARY_CONTEST_FMT : STR_SIDE_SELECT_SUMMARY_NORMAL_FMT),
        contest ? setup->contest_pairs : setup->half_innings_in_period / 2
    );
    ui_draw_heading(layout.at.heading, i18n_get(lang, side_select_title(state)), summary, m);

    InputSource present[INPUT_SRC_COUNT];
    const int present_count = collect_present_sources(inputRouter, present);
    const InputSource seated[2] = {
        find_claimed_source(state, present, present_count, SIDE_SELECT_LEFT),
        find_claimed_source(state, present, present_count, SIDE_SELECT_RIGHT),
    };
    TeamControlMode controls[2];
    InputSource pads[HUMAN_PAD_COUNT];
    resolve_side_controls(seated[0], seated[1], &controls[0], &controls[1], &pads[0], &pads[1]);

    TeamKit kits[2];
    kit_resolve_matchup(teams->team_data, teams->num_teams, teams->team_ids[0], teams->team_ids[1], kits);
    for (int side = 0; side < 2; side++) {
        const int id = teams->team_ids[side];
        const TeamData* team = teams->team_data && id >= 0 && id < teams->num_teams ? &teams->team_data[id] : NULL;
        const SideTeam shown = {side, team, &kits[side], controls[side], seated[side]};
        draw_side_team_card(layout.card[side], &shown, bindings, m, lang);
    }

    ui_draw_panel(layout.lane);
    const UiRect lane = layout.lane_heading;
    ui_draw_words_fitted(
        i18n_get(lang, STR_SIDE_SELECT_CONTROLLERS), lane.x + 0.5f * lane.w, lane.y + 0.5f * lane.h, lane.w,
        ui_text(m, UI_TEXT_HEADING), 0.0f, 0.0f, 0.0f, 1.0f
    );
    for (int i = 0; i < present_count; i++) {
        const InputSource src = present[i];
        const SideSelectSide side = state->source_side[src];
        const SideDeviceRow* row = &layout.device[i];
        render_draw_rect_2d(row->row.x, row->row.y, row->row.w, row->row.h, 0.80f, 0.88f, 0.66f, 0.65f);
        ui_draw_border_2d(row->row, 1.5f, 0.08f, 0.14f, 0.05f, 0.30f);

        const int can_left = side == SIDE_SELECT_RIGHT ||
                             (side == SIDE_SELECT_CENTER && (seated[0] == INPUT_SRC_NONE || seated[0] == src));
        const int can_right = side == SIDE_SELECT_LEFT ||
                              (side == SIDE_SELECT_CENTER && (seated[1] == INPUT_SRC_NONE || seated[1] == src));
        const UiTextSize arrow = ui_text(m, UI_TEXT_BODY);
        if (!fixed) {
            ui_draw_button(row->left, "<", arrow, UI_BTN_SUBTLE, 0, can_left, pointer);
            ui_draw_button(row->right, ">", arrow, UI_BTN_SUBTLE, 0, can_right, pointer);
        } else if (ui_button_interact(row->row, pointer, 1).hovered) {
            ui_draw_focus_ring(row->row);
        }
        const TeamControlMode control = side == SIDE_SELECT_CENTER ? CONTROL_AI : controls[side == SIDE_SELECT_RIGHT];
        char label[96];
        input_source_format_label(src, bindings, lang, label, sizeof(label));
        ui_audit_control(fixed ? row->row : row->pill, label);
        draw_side_device(row, label, control, m, lang);
    }

    ui_draw_hint(layout.at.hint, i18n_get(lang, fixed ? STR_CHOOSE_CONTROLLER_HINT : STR_SIDE_SELECT_HINT), m);
    ui_draw_button(
        layout.at.way_on, i18n_get(lang, contest ? STR_SIDE_SELECT_CONTINUE_CONTEST : STR_SIDE_SELECT_CONTINUE_LINEUP),
        ui_text(m, UI_TEXT_BODY), UI_BTN_PRIMARY, 1, !fixed || present_count > 0, pointer
    );
}
