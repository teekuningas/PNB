#include "season_menu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "i18n.h"
#include "menu_helpers.h"
#include "platform.h"
#include "rng.h"
#include "ui_draw.h"
#include "ui_layout.h"

// Focus tables: one entry per control a pointer can press, so arrows and Action 1 reach the same set.
enum {
    SETUP_FOCUS_CLUB_LIST = 0,
    SETUP_FOCUS_PRESET = 1, // five preset pills
    SETUP_FOCUS_FORMAT = SETUP_FOCUS_PRESET + SEASON_PRESET_COUNT, // full season / playoffs only
    SETUP_FOCUS_ROUNDS = SETUP_FOCUS_FORMAT + 2, // 1x / 2x
    SETUP_FOCUS_PLAYOFF = SETUP_FOCUS_ROUNDS + 2, // 2 / 4 / 8 clubs
    SETUP_FOCUS_SERIES = SETUP_FOCUS_PLAYOFF + 3, // best of 1 / 3 / 5
    SETUP_FOCUS_INNINGS = SETUP_FOCUS_SERIES + 3, // 1 / 2 / 4 innings
    SETUP_FOCUS_START = SETUP_FOCUS_INNINGS + 3,
    SETUP_FOCUS_COUNT,
};

enum {
    HUB_FOCUS_TAB = 0,
    HUB_FOCUS_TAB_SLOTS = SEASON_HUB_TAB_COUNT,
    HUB_FOCUS_SAVE = HUB_FOCUS_TAB + HUB_FOCUS_TAB_SLOTS,
    HUB_FOCUS_BODY,
    HUB_FOCUS_ROUND_PREV,
    HUB_FOCUS_ROUND_NEXT,
    HUB_FOCUS_STATS_BATTERS,
    HUB_FOCUS_STATS_RUNNERS,
    HUB_FOCUS_MAIN,
    HUB_FOCUS_COUNT,
};

#define HUB_SCROLL_STEP 138.0f // three table rows

// =============================================================================
// Shared 1920x1080 layout geometry (shared by update & draw so hitboxes never drift)
// =============================================================================

static UiRect entry_btn_rect(int idx)
{
    const float w = 520.0f;
    const float h = 76.0f;
    return (UiRect){((float)VIRTUAL_WIDTH - w) * 0.5f, 360.0f + (float)idx * 98.0f, w, h};
}

static UiRect setup_left_panel(void)
{
    return (UiRect){84.0f, 132.0f, 580.0f, 848.0f};
}

static UiScrollListSpec setup_club_list_spec(int catalog_count)
{
    UiRect p = setup_left_panel();
    return (UiScrollListSpec){
        .viewport = {p.x + 20.0f, p.y + 68.0f, p.w - 40.0f, p.h - 392.0f},
        .item_count = catalog_count,
        .row_height = 54.0f,
        .row_gap = 6.0f,
        .scrollbar_w = 16.0f,
    };
}

static UiRect setup_scout_rect(void)
{
    UiRect p = setup_left_panel();
    return (UiRect){p.x + 20.0f, p.y + p.h - 312.0f, p.w - 40.0f, 292.0f};
}

static UiRect setup_right_panel(void)
{
    return (UiRect){692.0f, 132.0f, 1144.0f, 848.0f};
}

static UiRect setup_preset_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    const float gap = 12.0f;
    const float w = (p.w - 56.0f - 4.0f * gap) / 5.0f;
    return (UiRect){p.x + 28.0f + (float)idx * (w + gap), p.y + 30.0f, w, 58.0f};
}

static UiRect setup_format_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + 360.0f + (float)idx * 374.0f, p.y + 144.0f, 358.0f, 54.0f};
}

static UiRect setup_rounds_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + 360.0f + (float)idx * 170.0f, p.y + 234.0f, 152.0f, 54.0f};
}

static UiRect setup_playoff_clubs_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + 360.0f + (float)idx * 170.0f, p.y + 324.0f, 152.0f, 54.0f};
}

static UiRect setup_series_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + 360.0f + (float)idx * 246.0f, p.y + 414.0f, 230.0f, 54.0f};
}

static UiRect setup_innings_pill_rect(int idx)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + 360.0f + (float)idx * 170.0f, p.y + 504.0f, 152.0f, 54.0f};
}

static UiRect setup_start_btn_rect(void)
{
    UiRect p = setup_right_panel();
    return (UiRect){p.x + p.w - 436.0f, p.y + p.h - 92.0f, 408.0f, 66.0f};
}

static UiRect pick_panel_rect(void)
{
    return (UiRect){120.0f, 148.0f, 1680.0f, 700.0f};
}

#define PICK_COLS 3
#define PICK_CARD_H 74.0f
#define PICK_GAP_X 18.0f
#define PICK_GAP_Y 14.0f

static UiRect pick_grid_viewport(void)
{
    UiRect p = pick_panel_rect();
    return (UiRect){p.x + 28.0f, p.y + 28.0f, p.w - 56.0f, p.h - 56.0f};
}

static float pick_grid_content_height(int count)
{
    int rows = (count + PICK_COLS - 1) / PICK_COLS;
    return (rows > 0) ? (float)rows * (PICK_CARD_H + PICK_GAP_Y) - PICK_GAP_Y : 0.0f;
}

// A club card in the scrollable grid, offset by the grid's scroll.
static UiRect pick_club_card_rect(int idx, float scroll_y)
{
    UiRect vp = pick_grid_viewport();
    int col = idx % PICK_COLS;
    int row = idx / PICK_COLS;
    const float card_w = (vp.w - 24.0f - (PICK_COLS - 1) * PICK_GAP_X) / PICK_COLS;
    return (UiRect){vp.x + (float)col * (card_w + PICK_GAP_X),
                    vp.y + (float)row * (PICK_CARD_H + PICK_GAP_Y) - scroll_y, card_w, PICK_CARD_H};
}

static int pick_card_visible(UiRect card)
{
    UiRect vp = pick_grid_viewport();
    return (card.y >= vp.y - 0.5f && card.y + card.h <= vp.y + vp.h + 0.5f) ? 1 : 0;
}

static UiRect pick_random_btn_rect(void)
{
    return (UiRect){120.0f, 882.0f, 260.0f, 64.0f};
}

static UiRect pick_start_btn_rect(void)
{
    return (UiRect){1380.0f, 882.0f, 420.0f, 64.0f};
}

static UiTabStripSpec hub_tab_spec(int has_regular)
{
    return (UiTabStripSpec){
        .bounds = {316.0f, 36.0f, 1200.0f, 62.0f},
        .count = has_regular ? 4 : 3,
        .gap = 12.0f,
    };
}

static UiRect hub_save_btn_rect(void)
{
    return (UiRect){1560.0f, 36.0f, 276.0f, 62.0f};
}

static UiRect hub_card_rect(void)
{
    return (UiRect){84.0f, 126.0f, 1752.0f, 710.0f};
}

static UiRect hub_dock_rect(void)
{
    return (UiRect){84.0f, 854.0f, 1752.0f, 126.0f};
}

static UiRect hub_cta_btn_rect(void)
{
    UiRect d = hub_dock_rect();
    return (UiRect){d.x + d.w - 436.0f, d.y + 28.0f, 408.0f, 70.0f};
}

static UiRect hub_sched_prev_rect(void)
{
    UiRect c = hub_card_rect();
    return (UiRect){c.x + 28.0f, c.y + 22.0f, 220.0f, 52.0f};
}

static UiRect hub_sched_next_rect(void)
{
    UiRect c = hub_card_rect();
    return (UiRect){c.x + c.w - 248.0f, c.y + 22.0f, 220.0f, 52.0f};
}

static UiRect hub_stats_toggle_rect(int idx)
{
    UiRect c = hub_card_rect();
    return (UiRect){c.x + 28.0f + (float)idx * 364.0f, c.y + 22.0f, 348.0f, 52.0f};
}

static UiRect slot_card_rect(int idx)
{
    const float w = 1180.0f;
    const float h = 112.0f;
    return (UiRect){((float)VIRTUAL_WIDTH - w) * 0.5f, 206.0f + (float)idx * 130.0f, w, h};
}

static UiRect podium_continue_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 420.0f) * 0.5f, 888.0f, 420.0f, 68.0f};
}

// =============================================================================
// Internal helpers
// =============================================================================

static int hub_visible_tab_to_enum(int has_regular, int vis_idx)
{
    if (has_regular) return vis_idx;
    // Playoffs-only tabs: 0 -> Playoffs, 1 -> Schedule, 2 -> Stats
    if (vis_idx == 0) return SEASON_HUB_TAB_PLAYOFFS;
    if (vis_idx == 1) return SEASON_HUB_TAB_SCHEDULE;
    return SEASON_HUB_TAB_STATS;
}

static int hub_enum_to_visible_tab(int has_regular, SeasonHubTab tab)
{
    if (has_regular) return (int)tab;
    if (tab == SEASON_HUB_TAB_PLAYOFFS) return 0;
    if (tab == SEASON_HUB_TAB_SCHEDULE) return 1;
    return 2;
}

static int count_picked_clubs(const SeasonMenuState* state, int catalog_count)
{
    int n = 0;
    int cap = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
    for (int i = 0; i < cap; i++) {
        if (state->picked_clubs[i]) n++;
    }
    return n;
}

static void init_picked_clubs(SeasonMenuState* state, int catalog_count, unsigned int* rng_seed)
{
    memset(state->picked_clubs, 0, sizeof(state->picked_clubs));
    int cap = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
    int need = state->setup_config.playoff_teams;
    if (need > cap) need = cap;

    if (state->setup_user_club >= 0 && state->setup_user_club < cap) {
        state->picked_clubs[state->setup_user_club] = 1;
    }

    int pool[MAX_LOADED_TEAMS];
    int pool_n = 0;
    for (int i = 0; i < cap; i++) {
        if (i != state->setup_user_club) pool[pool_n++] = i;
    }
    if (rng_seed) {
        for (int i = pool_n - 1; i > 0; i--) {
            int j = seeded_rand(rng_seed, i + 1);
            int tmp = pool[i];
            pool[i] = pool[j];
            pool[j] = tmp;
        }
    }
    for (int i = 0; i < pool_n && count_picked_clubs(state, catalog_count) < need; i++) {
        state->picked_clubs[pool[i]] = 1;
    }
    // A full field opens with Start focused (cards first, then Random, then Start).
    state->pick_cursor = (count_picked_clubs(state, catalog_count) == need) ? cap + 1 : 0;
    memset(&state->pick_scroll, 0, sizeof(state->pick_scroll));
}

static const char* playoff_step_name(int step)
{
    if (step == 0) return i18n_get(STR_SEASON_PHASE_QF);
    if (step == 1) return i18n_get(STR_SEASON_PHASE_SF);
    return i18n_get(STR_SEASON_PHASE_FINALS_DAY);
}

static void scan_season_save_slots(SeasonMenuState* state)
{
    for (int i = 0; i < 5; i++) {
        memset(&state->save_slots[i], 0, sizeof(state->save_slots[i]));
        char path[PATH_MAX];
        if (platform_get_save_path(path, sizeof(path), i) != 0) continue;
        Season* s = season_load(path);
        if (!s) continue;

        SeasonSaveSlotInfo* info = &state->save_slots[i];
        info->exists = 1;
        info->has_regular_season = s->config.has_regular_season;
        info->phase = s->phase;
        info->current_round = s->current_round;
        info->num_regular_rounds = s->num_regular_rounds;
        info->playoff_step = s->playoff_round_step;
        if (s->user_club >= 0 && s->user_club < s->num_clubs) {
            snprintf(info->user_club_name, sizeof(info->user_club_name), "%s", s->clubs[s->user_club].name);
            info->user_club_kit = s->clubs[s->user_club].kit;
        }
        if (s->gold_club >= 0 && s->gold_club < s->num_clubs) {
            snprintf(info->champion_name, sizeof(info->champion_name), "%s", s->clubs[s->gold_club].name);
        }
        season_destroy(s);
    }
}

static int save_season_to_slot(const Season* season, int slot)
{
    if (!season) return 1;
    if (platform_ensure_save_dir() != 0) return 1;
    char path[PATH_MAX];
    if (platform_get_save_path(path, sizeof(path), slot) != 0) return 1;
    if (season_save(season, path) != 0) return 1;
    platform_sync_saves();
    return 0;
}

static int load_season_from_slot(StateInfo* stateInfo, int slot)
{
    char path[PATH_MAX];
    if (platform_get_save_path(path, sizeof(path), slot) != 0) return 1;
    Season* loaded = season_load(path);
    if (!loaded) return 1;
    season_destroy(stateInfo->season);
    stateInfo->season = loaded;
    return 0;
}

static int launch_new_season(SeasonMenuState* state, StateInfo* stateInfo, int use_picked, unsigned int* rng_seed)
{
    const TeamData* catalog = stateInfo->using_season_teams ? stateInfo->catalog_teams : stateInfo->team_data;
    int catalog_count = stateInfo->using_season_teams ? stateInfo->catalog_num_teams : stateInfo->num_teams;
    if (!catalog || catalog_count < 2) return 0;

    int selected[SEASON_MAX_CLUBS];
    int num_selected = 0;
    int user_pos = 0;

    if (use_picked) {
        int cap = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
        for (int i = 0; i < cap && num_selected < SEASON_MAX_CLUBS; i++) {
            if (!state->picked_clubs[i]) continue;
            if (i == state->setup_user_club) user_pos = num_selected;
            selected[num_selected++] = i;
        }
    } else {
        int cap = (catalog_count > SEASON_MAX_CLUBS) ? SEASON_MAX_CLUBS : catalog_count;
        for (int i = 0; i < cap; i++) {
            if (i == state->setup_user_club) user_pos = num_selected;
            selected[num_selected++] = i;
        }
        // If user selected a club past index 31 in a huge custom pack, swap it in cleanly.
        if (state->setup_user_club >= SEASON_MAX_CLUBS && state->setup_user_club < catalog_count) {
            selected[0] = state->setup_user_club;
            user_pos = 0;
        }
    }

    Season* created =
        season_create(&state->setup_config, catalog, catalog_count, selected, num_selected, user_pos, rng_seed);
    if (!created) return 0;

    season_destroy(stateInfo->season);
    stateInfo->season = created;
    open_season_hub(state, created);
    return 1;
}

// =============================================================================
// Public init & navigation entry points
// =============================================================================

void init_season_menu(SeasonMenuState* state, const StateInfo* stateInfo)
{
    if (!state) return;
    memset(state, 0, sizeof(*state));
    state->screen = SEASON_SCREEN_ENTRY;
    state->entry_pointer = 0;
    int avail = (stateInfo && stateInfo->num_teams >= 2) ? stateInfo->num_teams : 2;
    state->setup_preset = SEASON_PRESET_BALANCED;
    state->setup_config = season_config_for_preset(SEASON_PRESET_BALANCED, avail);
}

void open_season_hub(SeasonMenuState* state, const Season* season)
{
    if (!state || !season) return;
    state->screen = SEASON_SCREEN_HUB;
    if (season->config.has_regular_season) {
        state->hub_tab = (season->phase == SEASON_PHASE_PLAYOFFS) ? SEASON_HUB_TAB_PLAYOFFS : SEASON_HUB_TAB_STANDINGS;
    } else {
        state->hub_tab = SEASON_HUB_TAB_PLAYOFFS;
    }
    state->schedule_round_view =
        (season->current_round < season->num_regular_rounds) ? season->current_round : (season->num_regular_rounds - 1);
    if (state->schedule_round_view < 0) state->schedule_round_view = 0;
    memset(&state->hub_scroll, 0, sizeof(state->hub_scroll));
    state->hub_focus = HUB_FOCUS_MAIN;
}

void open_season_podium(SeasonMenuState* state)
{
    if (!state) return;
    state->screen = SEASON_SCREEN_PODIUM;
    state->credits_scroll_x = (float)VIRTUAL_WIDTH;
}

// =============================================================================
// Per-screen updates
// =============================================================================

static MenuStage update_entry(
    SeasonMenuState* state, const StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer
)
{
    int has_active = (stateInfo->season != NULL) ? 1 : 0;
    int count = has_active ? 3 : 2;
    if (state->entry_pointer >= count) state->entry_pointer = 0;

    int activate = -1;
    if (pointer && pointer->active) {
        if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            return MENU_STAGE_FRONT;
        }
        for (int i = 0; i < count; i++) {
            UiButtonResult r = ui_button_interact(entry_btn_rect(i), pointer, 1);
            if (r.hovered && pointer->moved) state->entry_pointer = i;
            if (r.clicked) {
                state->entry_pointer = i;
                activate = i;
            }
        }
    }

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) {
        return MENU_STAGE_FRONT;
    } else if (nav.down) {
        state->entry_pointer = (state->entry_pointer + 1) % count;
    } else if (nav.up) {
        state->entry_pointer = (state->entry_pointer - 1 + count) % count;
    } else if (nav.confirm) {
        activate = state->entry_pointer;
    }

    if (activate >= 0) {
        if (has_active && activate == 0) {
            open_season_hub(state, stateInfo->season);
        } else if (activate == (has_active ? 1 : 0)) {
            int avail = stateInfo->num_teams;
            state->setup_user_club = 0;
            state->setup_preset = SEASON_PRESET_BALANCED;
            state->setup_config = season_config_for_preset(SEASON_PRESET_BALANCED, avail);
            state->setup_focus = SETUP_FOCUS_CLUB_LIST;
            memset(&state->setup_club_scroll, 0, sizeof(state->setup_club_scroll));
            state->screen = SEASON_SCREEN_SETUP;
        } else {
            scan_season_save_slots(state);
            state->slot_pointer = 0;
            state->save_failed = 0;
            state->screen = SEASON_SCREEN_LOAD;
        }
    }
    return MENU_STAGE_SEASON;
}

// The chosen club's row, kept inside the list viewport: where the club list sits when it holds focus.
static UiRect setup_club_focus_rect(const SeasonMenuState* state, const UiScrollListSpec* spec)
{
    UiRect row = ui_scroll_list_row_rect(spec, &state->setup_club_scroll, state->setup_user_club);
    const UiRect vp = spec->viewport;
    if (row.y < vp.y) row.y = vp.y;
    if (row.y + row.h > vp.y + vp.h) row.y = vp.y + vp.h - row.h;
    return row;
}

static int setup_focus_items(
    const SeasonMenuState* state, const UiScrollListSpec* spec, int num_teams, UiFocusItem items[SETUP_FOCUS_COUNT]
)
{
    const int regular = state->setup_config.has_regular_season;
    const int po_vals[3] = {2, 4, 8};
    items[SETUP_FOCUS_CLUB_LIST] = (UiFocusItem){setup_club_focus_rect(state, spec), 1};
    for (int i = 0; i < SEASON_PRESET_COUNT; i++) {
        items[SETUP_FOCUS_PRESET + i] = (UiFocusItem){setup_preset_pill_rect(i), 1};
    }
    for (int i = 0; i < 2; i++) {
        items[SETUP_FOCUS_FORMAT + i] = (UiFocusItem){setup_format_pill_rect(i), 1};
        items[SETUP_FOCUS_ROUNDS + i] = (UiFocusItem){setup_rounds_pill_rect(i), regular};
    }
    for (int i = 0; i < 3; i++) {
        items[SETUP_FOCUS_PLAYOFF + i] = (UiFocusItem){setup_playoff_clubs_pill_rect(i), num_teams >= po_vals[i]};
        items[SETUP_FOCUS_SERIES + i] = (UiFocusItem){setup_series_pill_rect(i), 1};
        items[SETUP_FOCUS_INNINGS + i] = (UiFocusItem){setup_innings_pill_rect(i), 1};
    }
    items[SETUP_FOCUS_START] = (UiFocusItem){setup_start_btn_rect(), 1};
    return SETUP_FOCUS_COUNT;
}

static void setup_apply_preset(SeasonMenuState* state, SeasonPreset preset, int num_teams)
{
    state->setup_preset = preset;
    if (preset != SEASON_PRESET_CUSTOM) {
        state->setup_config = season_config_for_preset(preset, num_teams);
    }
}

// One setup control acted on — by a click, or by Action 1 on the focused control. Returns 1 to start.
static int setup_activate(SeasonMenuState* state, int focus, int num_teams)
{
    SeasonConfig* cfg = &state->setup_config;
    const int po_vals[3] = {2, 4, 8};
    const int inn_vals[3] = {1, 2, 4};

    if (focus == SETUP_FOCUS_CLUB_LIST) {
        // The club is chosen by moving through the list; confirming it moves on to Start.
        state->setup_focus = SETUP_FOCUS_START;
        return 0;
    }
    if (focus == SETUP_FOCUS_START) {
        return 1;
    }
    if (focus >= SETUP_FOCUS_PRESET && focus < SETUP_FOCUS_PRESET + SEASON_PRESET_COUNT) {
        setup_apply_preset(state, (SeasonPreset)(focus - SETUP_FOCUS_PRESET), num_teams);
        return 0;
    }
    if (focus >= SETUP_FOCUS_FORMAT && focus < SETUP_FOCUS_FORMAT + 2) {
        cfg->has_regular_season = (focus == SETUP_FOCUS_FORMAT) ? 1 : 0;
    } else if (focus >= SETUP_FOCUS_ROUNDS && focus < SETUP_FOCUS_ROUNDS + 2) {
        if (!cfg->has_regular_season) return 0;
        cfg->rounds_multiplier = focus - SETUP_FOCUS_ROUNDS + 1;
    } else if (focus >= SETUP_FOCUS_PLAYOFF && focus < SETUP_FOCUS_PLAYOFF + 3) {
        if (num_teams < po_vals[focus - SETUP_FOCUS_PLAYOFF]) return 0;
        cfg->playoff_teams = po_vals[focus - SETUP_FOCUS_PLAYOFF];
    } else if (focus >= SETUP_FOCUS_SERIES && focus < SETUP_FOCUS_SERIES + 3) {
        cfg->wins_to_advance = focus - SETUP_FOCUS_SERIES + 1;
    } else if (focus >= SETUP_FOCUS_INNINGS && focus < SETUP_FOCUS_INNINGS + 3) {
        cfg->innings_per_period = inn_vals[focus - SETUP_FOCUS_INNINGS];
    } else {
        return 0;
    }
    state->setup_preset = SEASON_PRESET_CUSTOM;
    return 0;
}

static MenuStage update_setup(
    SeasonMenuState* state, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer,
    unsigned int* rng_seed
)
{
    int num_teams = stateInfo->num_teams;
    if (num_teams < 2) {
        state->screen = SEASON_SCREEN_ENTRY;
        return MENU_STAGE_SEASON;
    }
    if (state->setup_user_club >= num_teams) state->setup_user_club = 0;
    if (state->setup_focus < 0 || state->setup_focus >= SETUP_FOCUS_COUNT) state->setup_focus = SETUP_FOCUS_CLUB_LIST;

    UiScrollListSpec spec = setup_club_list_spec(num_teams);
    UiScrollListResult list_res = ui_scroll_list_update(&state->setup_club_scroll, &spec, pointer);
    if (list_res.clicked_index >= 0 && list_res.clicked_index < num_teams) {
        state->setup_user_club = list_res.clicked_index;
        state->setup_focus = SETUP_FOCUS_CLUB_LIST;
    }

    UiFocusItem items[SETUP_FOCUS_COUNT];
    setup_focus_items(state, &spec, num_teams, items);

    int trigger_start = 0;
    if (pointer && pointer->active) {
        if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            state->screen = SEASON_SCREEN_ENTRY;
            return MENU_STAGE_SEASON;
        }
        // The list row is the list's own business (above); every other control acts on click.
        const int clicked = ui_focus_pointer(items + 1, SETUP_FOCUS_COUNT - 1, pointer, NULL);
        if (clicked >= 0) {
            state->setup_focus = clicked + 1;
            trigger_start = setup_activate(state, state->setup_focus, num_teams);
        }
    }

    const UiNav nav = ui_nav_from_any(keyStates);
    const UiDir dir = ui_nav_dir(&nav);
    if (nav.back) {
        state->screen = SEASON_SCREEN_ENTRY;
        return MENU_STAGE_SEASON;
    } else if (nav.confirm) {
        trigger_start = setup_activate(state, state->setup_focus, num_teams);
    } else if (nav.prev_tab || nav.next_tab) {
        // The tab keys step through the four ready-made presets from anywhere on the screen.
        int preset = ((int)state->setup_preset + (nav.next_tab ? 1 : 3)) % SEASON_PRESET_CUSTOM;
        setup_apply_preset(state, (SeasonPreset)preset, num_teams);
    } else if (state->setup_focus == SETUP_FOCUS_CLUB_LIST && dir == UI_DIR_DOWN &&
               state->setup_user_club + 1 < num_teams) {
        state->setup_user_club++;
        ui_scroll_list_ensure_visible(&state->setup_club_scroll, &spec, state->setup_user_club);
    } else if (state->setup_focus == SETUP_FOCUS_CLUB_LIST && dir == UI_DIR_UP && state->setup_user_club > 0) {
        state->setup_user_club--;
        ui_scroll_list_ensure_visible(&state->setup_club_scroll, &spec, state->setup_user_club);
    } else {
        state->setup_focus = ui_focus_neighbor(items, SETUP_FOCUS_COUNT, state->setup_focus, dir);
    }

    if (trigger_start) {
        if (!state->setup_config.has_regular_season && num_teams > state->setup_config.playoff_teams) {
            init_picked_clubs(state, num_teams, rng_seed);
            state->screen = SEASON_SCREEN_PICK_CLUBS;
        } else {
            launch_new_season(state, stateInfo, 0, rng_seed);
        }
    }
    return MENU_STAGE_SEASON;
}

static void pick_ensure_visible(SeasonMenuState* state, int count)
{
    if (state->pick_cursor < 0 || state->pick_cursor >= count) return;
    const UiRect vp = pick_grid_viewport();
    const int row = state->pick_cursor / PICK_COLS;
    const float top = (float)row * (PICK_CARD_H + PICK_GAP_Y);
    if (top < state->pick_scroll.scroll_y) {
        state->pick_scroll.scroll_y = top;
    } else if (top + PICK_CARD_H > state->pick_scroll.scroll_y + vp.h) {
        state->pick_scroll.scroll_y = top + PICK_CARD_H - vp.h;
    }
}

// Club cards answer to arrows row by row, so cards scrolled out of view stay reachable; at the grid's edge,
// and from the two buttons, focus moves spatially among what is on screen.
static void pick_move(SeasonMenuState* state, int count, UiDir dir)
{
    const int cur = state->pick_cursor;
    if (cur < count) {
        const int col = cur % PICK_COLS;
        int next = -1;
        if (dir == UI_DIR_LEFT && col > 0) next = cur - 1;
        if (dir == UI_DIR_RIGHT && col + 1 < PICK_COLS && cur + 1 < count) next = cur + 1;
        if (dir == UI_DIR_UP && cur >= PICK_COLS) next = cur - PICK_COLS;
        if (dir == UI_DIR_DOWN && cur + PICK_COLS < count) next = cur + PICK_COLS;
        if (next >= 0) {
            state->pick_cursor = next;
            pick_ensure_visible(state, count);
            return;
        }
    }

    UiFocusItem items[MAX_LOADED_TEAMS + 2];
    for (int i = 0; i < count; i++) {
        UiRect card = pick_club_card_rect(i, state->pick_scroll.scroll_y);
        items[i] = (UiFocusItem){card, (i == cur) || pick_card_visible(card)};
    }
    items[count] = (UiFocusItem){pick_random_btn_rect(), 1};
    items[count + 1] = (UiFocusItem){pick_start_btn_rect(), 1};
    state->pick_cursor = ui_focus_neighbor(items, count + 2, cur, dir);
}

static void pick_toggle_club(SeasonMenuState* state, int club, int count, int need)
{
    if (club < 0 || club >= count || club == state->setup_user_club) return;
    if (state->picked_clubs[club]) {
        state->picked_clubs[club] = 0;
    } else if (count_picked_clubs(state, count) < need) {
        state->picked_clubs[club] = 1;
        if (count_picked_clubs(state, count) == need) {
            state->pick_cursor = count + 1; // the field is full: Start is the natural next step
        }
    }
}

static MenuStage update_pick_clubs(
    SeasonMenuState* state, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer,
    unsigned int* rng_seed
)
{
    int count = stateInfo->num_teams;
    if (count > MAX_LOADED_TEAMS) count = MAX_LOADED_TEAMS;
    const int need = state->setup_config.playoff_teams;
    const int random_id = count;
    const int start_id = count + 1;
    if (state->pick_cursor < 0 || state->pick_cursor > start_id) state->pick_cursor = 0;

    const UiRect vp = pick_grid_viewport();
    ui_scroll_pane_update(&state->pick_scroll, vp, pick_grid_content_height(count), 16.0f, pointer);

    int activate = -1;
    if (pointer && pointer->active) {
        if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            state->screen = SEASON_SCREEN_SETUP;
            return MENU_STAGE_SEASON;
        }
        UiButtonResult rnd = ui_button_interact(pick_random_btn_rect(), pointer, 1);
        UiButtonResult start = ui_button_interact(pick_start_btn_rect(), pointer, 1);
        if (rnd.hovered && pointer->moved) state->pick_cursor = random_id;
        if (start.hovered && pointer->moved) state->pick_cursor = start_id;
        if (rnd.clicked) activate = random_id;
        if (start.clicked) activate = start_id;
        if (!state->pick_scroll.thumb_drag && ui_rect_contains(vp, pointer->x, pointer->y)) {
            for (int i = 0; i < count; i++) {
                UiRect card = pick_club_card_rect(i, state->pick_scroll.scroll_y);
                UiButtonResult r = ui_button_interact(card, pointer, i != state->setup_user_club);
                if (r.hovered && pointer->moved) state->pick_cursor = i;
                if (r.clicked) activate = i;
            }
        }
    }

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) {
        state->screen = SEASON_SCREEN_SETUP;
        return MENU_STAGE_SEASON;
    } else if (nav.confirm) {
        activate = state->pick_cursor;
    } else {
        pick_move(state, count, ui_nav_dir(&nav));
    }

    if (activate == random_id) {
        init_picked_clubs(state, count, rng_seed);
        state->pick_cursor = random_id;
    } else if (activate == start_id) {
        if (count_picked_clubs(state, count) == need) {
            launch_new_season(state, stateInfo, 1, rng_seed);
        }
    } else if (activate >= 0) {
        state->pick_cursor = activate;
        pick_toggle_club(state, activate, count, need);
    }
    return MENU_STAGE_SEASON;
}

static UiRect hub_body_viewport(void)
{
    UiRect card = hub_card_rect();
    return (UiRect){card.x + 20.0f, card.y + 84.0f, card.w - 40.0f, card.h - 104.0f};
}

// Height of the scrolling body on the tabs that scroll (standings, stats); 0 on the others.
static float hub_body_content_height(const SeasonMenuState* state, const Season* season)
{
    if (state->hub_tab == SEASON_HUB_TAB_STANDINGS) return (float)season->num_clubs * 46.0f + 16.0f;
    if (state->hub_tab == SEASON_HUB_TAB_STATS) return 20.0f * 46.0f + 16.0f;
    return 0.0f;
}

static int hub_focus_items(const SeasonMenuState* state, const Season* season, UiFocusItem items[HUB_FOCUS_COUNT])
{
    const int has_reg = season->config.has_regular_season;
    const UiTabStripSpec tabs = hub_tab_spec(has_reg);
    const UiRect body = hub_body_viewport();
    for (int i = 0; i < HUB_FOCUS_TAB_SLOTS; i++) {
        items[HUB_FOCUS_TAB + i] = (UiFocusItem){ui_tab_strip_item_rect(&tabs, i), i < tabs.count};
    }
    const int schedule = (state->hub_tab == SEASON_HUB_TAB_SCHEDULE && has_reg && season->num_regular_rounds > 0);
    const int stats = (state->hub_tab == SEASON_HUB_TAB_STATS);
    items[HUB_FOCUS_SAVE] = (UiFocusItem){hub_save_btn_rect(), 1};
    items[HUB_FOCUS_BODY] =
        (UiFocusItem){body, ui_scroll_max_offset(hub_body_content_height(state, season), body.h) > 0.0f};
    items[HUB_FOCUS_ROUND_PREV] = (UiFocusItem){hub_sched_prev_rect(), schedule};
    items[HUB_FOCUS_ROUND_NEXT] = (UiFocusItem){hub_sched_next_rect(), schedule};
    items[HUB_FOCUS_STATS_BATTERS] = (UiFocusItem){hub_stats_toggle_rect(0), stats};
    items[HUB_FOCUS_STATS_RUNNERS] = (UiFocusItem){hub_stats_toggle_rect(1), stats};
    items[HUB_FOCUS_MAIN] = (UiFocusItem){hub_cta_btn_rect(), 1};
    return HUB_FOCUS_COUNT;
}

static void hub_select_tab(SeasonMenuState* state, int has_reg, int visible_index)
{
    state->hub_tab = (SeasonHubTab)hub_visible_tab_to_enum(has_reg, visible_index);
    memset(&state->hub_scroll, 0, sizeof(state->hub_scroll));
}

static MenuStage update_hub(
    SeasonMenuState* state, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer,
    SeasonMatchLaunch* out_launch, unsigned int* rng_seed
)
{
    Season* season = stateInfo->season;
    if (!season) {
        state->screen = SEASON_SCREEN_ENTRY;
        return MENU_STAGE_SEASON;
    }

    const int has_reg = season->config.has_regular_season;
    const UiTabStripSpec tabs = hub_tab_spec(has_reg);
    if (state->hub_focus < 0 || state->hub_focus >= HUB_FOCUS_COUNT) state->hub_focus = HUB_FOCUS_MAIN;

    // Scrollable standings/stats viewport inside the main hub card.
    const UiRect body = hub_body_viewport();
    const float body_h = hub_body_content_height(state, season);
    if (body_h > 0.0f) {
        ui_scroll_pane_update(&state->hub_scroll, body, body_h, 16.0f, pointer);
    }

    UiFocusItem items[HUB_FOCUS_COUNT];
    hub_focus_items(state, season, items);

    int activate = -1;
    if (pointer && pointer->active) {
        if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            return MENU_STAGE_FRONT;
        }
        UiFocusItem clickable[HUB_FOCUS_COUNT];
        memcpy(clickable, items, sizeof(clickable));
        clickable[HUB_FOCUS_BODY].enabled = 0; // the body scrolls under the pointer; it is not a button
        activate = ui_focus_pointer(clickable, HUB_FOCUS_COUNT, pointer, NULL);
    }

    const UiNav nav = ui_nav_from_any(keyStates);
    const UiDir dir = ui_nav_dir(&nav);
    if (nav.back) {
        return MENU_STAGE_FRONT;
    } else if (nav.confirm) {
        activate = state->hub_focus;
    } else if (nav.prev_tab || nav.next_tab) {
        int cur = hub_enum_to_visible_tab(has_reg, state->hub_tab);
        hub_select_tab(state, has_reg, (cur + (nav.next_tab ? 1 : tabs.count - 1)) % tabs.count);
    } else if (state->hub_focus == HUB_FOCUS_BODY &&
               ui_scroll_pane_step(&state->hub_scroll, body.h, body_h, dir, HUB_SCROLL_STEP)) {
        // The body scrolled; focus leaves it only once it reaches its edge.
    } else if (dir != UI_DIR_NONE) {
        state->hub_focus = ui_focus_neighbor(items, HUB_FOCUS_COUNT, state->hub_focus, dir);
        // A tab shows itself as soon as focus lands on it.
        if (state->hub_focus < HUB_FOCUS_TAB + tabs.count) {
            hub_select_tab(state, has_reg, state->hub_focus - HUB_FOCUS_TAB);
        }
    }

    if (activate >= HUB_FOCUS_TAB && activate < HUB_FOCUS_TAB + tabs.count) {
        state->hub_focus = activate;
        hub_select_tab(state, has_reg, activate - HUB_FOCUS_TAB);
        return MENU_STAGE_SEASON;
    }
    switch (activate) {
    case HUB_FOCUS_SAVE:
        scan_season_save_slots(state);
        state->slot_pointer = 0;
        state->save_failed = 0;
        state->screen = SEASON_SCREEN_SAVE;
        return MENU_STAGE_SEASON;
    case HUB_FOCUS_ROUND_PREV:
        state->hub_focus = activate;
        if (state->schedule_round_view > 0) state->schedule_round_view--;
        return MENU_STAGE_SEASON;
    case HUB_FOCUS_ROUND_NEXT:
        state->hub_focus = activate;
        if (state->schedule_round_view + 1 < season->num_regular_rounds) state->schedule_round_view++;
        return MENU_STAGE_SEASON;
    case HUB_FOCUS_STATS_BATTERS:
    case HUB_FOCUS_STATS_RUNNERS:
        state->hub_focus = activate;
        state->stats_mode = (activate == HUB_FOCUS_STATS_RUNNERS) ? 1 : 0;
        memset(&state->hub_scroll, 0, sizeof(state->hub_scroll));
        return MENU_STAGE_SEASON;
    case HUB_FOCUS_MAIN:
        break;
    default:
        return MENU_STAGE_SEASON;
    }

    if (season_is_finished(season)) {
        open_season_podium(state);
        return MENU_STAGE_SEASON;
    }

    SeasonScheduledSlot user_slot;
    if (season_find_user_match_today(season, &user_slot)) {
        int user_is_a = (user_slot.club_a == season->user_club);
        out_launch->team1 = user_slot.club_a;
        out_launch->team2 = user_slot.club_b;
        out_launch->team1_control = user_is_a ? CONTROL_PLAYER_1 : CONTROL_AI;
        out_launch->team2_control = user_is_a ? CONTROL_AI : CONTROL_PLAYER_1;
        out_launch->innings = season->config.innings_per_period;

        stateInfo->active_season_is_playoff = user_slot.is_playoff;
        stateInfo->active_season_match_index = user_slot.index;
        stateInfo->active_season_club_a = user_slot.club_a;
        stateInfo->active_season_club_b = user_slot.club_b;
        return MENU_STAGE_BATTING_ORDER_1;
    }

    // User has a bye or was eliminated -> simulate today's matches and stay on Hub (or Podium if done!).
    season_finish_day(season, rng_seed);
    if (season_is_finished(season)) {
        open_season_podium(state);
    } else if (season->phase == SEASON_PHASE_REGULAR && season->current_round < season->num_regular_rounds) {
        state->schedule_round_view = season->current_round;
    } else if (season->phase == SEASON_PHASE_PLAYOFFS) {
        state->hub_tab = SEASON_HUB_TAB_PLAYOFFS;
    }
    return MENU_STAGE_SEASON;
}

static MenuStage
update_podium(SeasonMenuState* state, const Season* season, const KeyStates* keyStates, const PointerState* pointer)
{
    state->credits_scroll_x -= 4.0f;
    if (state->credits_scroll_x < -4200.0f) {
        state->credits_scroll_x = (float)VIRTUAL_WIDTH;
    }

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back || nav.confirm || ui_button_interact(podium_continue_rect(), pointer, 1).clicked ||
        ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
        open_season_hub(state, season);
    }
    return MENU_STAGE_SEASON;
}

static MenuStage
update_load_save(SeasonMenuState* state, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer)
{
    const int is_save = (state->screen == SEASON_SCREEN_SAVE);
    int activate = -1;

    if (pointer && pointer->active) {
        if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            if (is_save && stateInfo->season) {
                state->screen = SEASON_SCREEN_HUB;
            } else {
                state->screen = SEASON_SCREEN_ENTRY;
            }
            return MENU_STAGE_SEASON;
        }
        for (int i = 0; i < 5; i++) {
            int enabled = is_save || state->save_slots[i].exists;
            UiButtonResult r = ui_button_interact(slot_card_rect(i), pointer, enabled);
            if (r.hovered && pointer->moved) state->slot_pointer = i;
            if (r.clicked && enabled) {
                state->slot_pointer = i;
                activate = i;
            }
        }
    }

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) {
        state->screen = (is_save && stateInfo->season) ? SEASON_SCREEN_HUB : SEASON_SCREEN_ENTRY;
        return MENU_STAGE_SEASON;
    } else if (nav.down) {
        state->slot_pointer = (state->slot_pointer + 1) % 5;
    } else if (nav.up) {
        state->slot_pointer = (state->slot_pointer + 4) % 5;
    } else if (nav.confirm) {
        activate = state->slot_pointer;
    }

    if (activate >= 0) {
        if (is_save) {
            if (save_season_to_slot(stateInfo->season, activate) == 0) {
                state->save_failed = 0;
                state->screen = SEASON_SCREEN_HUB;
            } else {
                state->save_failed = 1;
            }
        } else if (state->save_slots[activate].exists) {
            if (load_season_from_slot(stateInfo, activate) == 0) {
                open_season_hub(state, stateInfo->season);
            }
        }
    }
    return MENU_STAGE_SEASON;
}

MenuStage update_season_menu(
    SeasonMenuState* state, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer,
    SeasonMatchLaunch* out_launch, unsigned int* rng_seed
)
{
    if (!state || !stateInfo || !keyStates) return MENU_STAGE_FRONT;
    switch (state->screen) {
    case SEASON_SCREEN_ENTRY:
        return update_entry(state, stateInfo, keyStates, pointer);
    case SEASON_SCREEN_SETUP:
        return update_setup(state, stateInfo, keyStates, pointer, rng_seed);
    case SEASON_SCREEN_PICK_CLUBS:
        return update_pick_clubs(state, stateInfo, keyStates, pointer, rng_seed);
    case SEASON_SCREEN_HUB:
        return update_hub(state, stateInfo, keyStates, pointer, out_launch, rng_seed);
    case SEASON_SCREEN_PODIUM:
        return update_podium(state, stateInfo->season, keyStates, pointer);
    case SEASON_SCREEN_LOAD:
    case SEASON_SCREEN_SAVE:
        return update_load_save(state, stateInfo, keyStates, pointer);
    }
    return MENU_STAGE_SEASON;
}

// =============================================================================
// Drawing
// =============================================================================

static void draw_entry(const SeasonMenuState* state, const Season* season, const PointerState* pointer)
{
    ui_draw_back_button(pointer);
    draw_text_2d(i18n_get(STR_SEASON_TITLE), VIRTUAL_WIDTH * 0.5f, 110.0f, 84.0f, TEXT_ALIGN_CENTER);

    const char* labels[3];
    int count = 0;
    if (season != NULL) {
        labels[count++] = i18n_get(STR_SEASON_RESUME);
    }
    labels[count++] = i18n_get(STR_SEASON_NEW);
    labels[count++] = i18n_get(STR_SEASON_LOAD);

    for (int i = 0; i < count; i++) {
        UiButtonStyle style = (state->entry_pointer == i) ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(entry_btn_rect(i), labels[i], 40.0f, style, state->entry_pointer == i, 1, pointer);
    }
}

static void draw_setup(
    const SeasonMenuState* state, const TeamData* catalog, int catalog_count, const PointerState* pointer,
    const RenderState* rs
)
{
    ui_draw_back_button(pointer);
    draw_text_2d(i18n_get(STR_SEASON_NEW), VIRTUAL_WIDTH * 0.5f, 38.0f, 64.0f, TEXT_ALIGN_CENTER);

    // Left: Your Club selector + Scout Card
    UiRect lp = setup_left_panel();
    ui_draw_panel(lp);
    draw_text_2d(i18n_get(STR_SEASON_YOUR_CLUB), lp.x + 24.0f, lp.y + 18.0f, 34.0f, TEXT_ALIGN_LEFT);
    if (catalog && catalog_count > 0) {
        UiScrollListSpec spec = setup_club_list_spec(catalog_count);
        ui_draw_team_list(&spec, &state->setup_club_scroll, catalog, state->setup_user_club, pointer, rs);
        if (state->setup_focus == SETUP_FOCUS_CLUB_LIST) {
            ui_draw_focus_ring(setup_club_focus_rect(state, &spec));
        }
        int idx = (state->setup_user_club >= 0 && state->setup_user_club < catalog_count) ? state->setup_user_club : 0;
        ui_draw_team_scout_card(setup_scout_rect(), &catalog[idx]);
    }

    // Right: Presets + Inline Rules
    UiRect rp = setup_right_panel();
    ui_draw_panel(rp);

    const StringId preset_labels[5] = {
        STR_SEASON_PRESET_BALANCED, STR_SEASON_PRESET_MINIMAL, STR_SEASON_PRESET_SUPERPESIS,
        STR_SEASON_PRESET_PLAYOFFS, STR_SEASON_PRESET_CUSTOM,
    };
    for (int p = 0; p < 5; p++) {
        UiButtonStyle st = ((int)state->setup_preset == p) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE;
        ui_draw_button(
            setup_preset_pill_rect(p), i18n_get(preset_labels[p]), 26.0f, st,
            state->setup_focus == SETUP_FOCUS_PRESET + p, 1, pointer
        );
    }

    render_draw_rect_2d(rp.x + 28.0f, rp.y + 112.0f, rp.w - 56.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

    const SeasonConfig* cfg = &state->setup_config;
    draw_text_2d(i18n_get(STR_SEASON_FORMAT_LABEL), rp.x + 28.0f, rp.y + 156.0f, 30.0f, TEXT_ALIGN_LEFT);
    ui_draw_button(
        setup_format_pill_rect(0), i18n_get(STR_SEASON_FMT_FULL), 26.0f,
        cfg->has_regular_season ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->setup_focus == SETUP_FOCUS_FORMAT, 1, pointer
    );
    ui_draw_button(
        setup_format_pill_rect(1), i18n_get(STR_SEASON_FMT_PLAYOFFS), 26.0f,
        !cfg->has_regular_season ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->setup_focus == SETUP_FOCUS_FORMAT + 1, 1,
        pointer
    );

    if (cfg->has_regular_season) {
        draw_text_2d(i18n_get(STR_SEASON_ROUNDS_LABEL), rp.x + 28.0f, rp.y + 246.0f, 30.0f, TEXT_ALIGN_LEFT);
        ui_draw_button(
            setup_rounds_pill_rect(0), "1x", 28.0f, (cfg->rounds_multiplier == 1) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE,
            state->setup_focus == SETUP_FOCUS_ROUNDS, 1, pointer
        );
        ui_draw_button(
            setup_rounds_pill_rect(1), "2x", 28.0f, (cfg->rounds_multiplier == 2) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE,
            state->setup_focus == SETUP_FOCUS_ROUNDS + 1, 1, pointer
        );
    }

    draw_text_2d(i18n_get(STR_SEASON_PLAYOFF_CLUBS_LABEL), rp.x + 28.0f, rp.y + 336.0f, 30.0f, TEXT_ALIGN_LEFT);
    const int po_vals[3] = {2, 4, 8};
    const char* po_strs[3] = {"2", "4", "8"};
    for (int i = 0; i < 3; i++) {
        int en = (catalog_count >= po_vals[i]);
        UiButtonStyle st = (cfg->playoff_teams == po_vals[i]) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE;
        ui_draw_button(
            setup_playoff_clubs_pill_rect(i), po_strs[i], 28.0f, st, state->setup_focus == SETUP_FOCUS_PLAYOFF + i, en,
            pointer
        );
    }

    draw_text_2d(i18n_get(STR_SEASON_SERIES_LABEL), rp.x + 28.0f, rp.y + 426.0f, 30.0f, TEXT_ALIGN_LEFT);
    const StringId bo_strs[3] = {STR_SEASON_BO1, STR_SEASON_BO3, STR_SEASON_BO5};
    for (int i = 0; i < 3; i++) {
        UiButtonStyle st = (cfg->wins_to_advance == i + 1) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE;
        ui_draw_button(
            setup_series_pill_rect(i), i18n_get(bo_strs[i]), 26.0f, st, state->setup_focus == SETUP_FOCUS_SERIES + i, 1,
            pointer
        );
    }

    draw_text_2d(i18n_get(STR_INNINGS_PER_PERIOD), rp.x + 28.0f, rp.y + 516.0f, 30.0f, TEXT_ALIGN_LEFT);
    const int inn_vals[3] = {1, 2, 4};
    const char* inn_strs[3] = {"1", "2", "4"};
    for (int i = 0; i < 3; i++) {
        UiButtonStyle st = (cfg->innings_per_period == inn_vals[i]) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE;
        ui_draw_button(
            setup_innings_pill_rect(i), inn_strs[i], 28.0f, st, state->setup_focus == SETUP_FOCUS_INNINGS + i, 1,
            pointer
        );
    }

    // Concise live summary card
    render_draw_rect_2d(rp.x + 28.0f, rp.y + 602.0f, rp.w - 56.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);
    char summary[160];
    int season_clubs = (catalog_count > SEASON_MAX_CLUBS) ? SEASON_MAX_CLUBS : catalog_count;
    int base_rounds = (season_clubs & 1) ? season_clubs : (season_clubs - 1);
    const char* inn_unit = (i18n_get_language() == LANG_FI) ? "vp" : "inn";
    if (cfg->has_regular_season) {
        snprintf(
            summary, sizeof(summary), "%d · %dx (%d) · Top %d · %s · %d %s", season_clubs, cfg->rounds_multiplier,
            base_rounds * cfg->rounds_multiplier, cfg->playoff_teams, i18n_get(bo_strs[cfg->wins_to_advance - 1]),
            cfg->innings_per_period, inn_unit
        );
    } else {
        snprintf(
            summary, sizeof(summary), "%s · %d · %s · %d %s", i18n_get(STR_SEASON_FMT_PLAYOFFS), cfg->playoff_teams,
            i18n_get(bo_strs[cfg->wins_to_advance - 1]), cfg->innings_per_period, inn_unit
        );
    }
    draw_text_2d_fit(summary, rp.x + 28.0f, rp.y + 634.0f, rp.w - 56.0f, 30.0f, TEXT_ALIGN_LEFT);

    const char* cta = (!cfg->has_regular_season && catalog_count > cfg->playoff_teams) ? i18n_get(STR_SEASON_PICK_CLUBS)
                                                                                       : i18n_get(STR_SEASON_START);
    ui_draw_button(
        setup_start_btn_rect(), cta, 34.0f, UI_BTN_PRIMARY, state->setup_focus == SETUP_FOCUS_START, 1, pointer
    );
}

static void draw_pick_clubs(
    const SeasonMenuState* state, const TeamData* catalog, int catalog_count, const PointerState* pointer,
    const RenderState* rs
)
{
    ui_draw_back_button(pointer);
    draw_text_2d(i18n_get(STR_SEASON_PICK_CLUBS_TITLE), VIRTUAL_WIDTH * 0.5f, 26.0f, 58.0f, TEXT_ALIGN_CENTER);

    int need = state->setup_config.playoff_teams;
    int picked = count_picked_clubs(state, catalog_count);
    char count_buf[64];
    snprintf(count_buf, sizeof(count_buf), i18n_get(STR_SEASON_PICK_COUNT_FMT), picked, need);
    draw_text_2d(count_buf, VIRTUAL_WIDTH * 0.5f, 102.0f, 28.0f, TEXT_ALIGN_CENTER);

    ui_draw_panel(pick_panel_rect());
    const int count = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
    const UiRect vp = pick_grid_viewport();
    const float content_h = pick_grid_content_height(count);
    render_set_scissor_2d(rs, vp.x, vp.y, vp.w, vp.h);
    for (int i = 0; i < count; i++) {
        UiRect r = pick_club_card_rect(i, state->pick_scroll.scroll_y);
        if (r.y + r.h < vp.y || r.y > vp.y + vp.h) continue;
        UiButtonResult st = ui_button_interact(r, pointer, i != state->setup_user_club);
        int is_picked = state->picked_clubs[i] ? 1 : 0;
        int is_user = (i == state->setup_user_club);
        int light = ui_draw_row_bg(r, state->pick_cursor == i, is_picked, st.hovered, st.pressed, 0);
        float tr = light ? 0.96f : 0.08f;
        float tg = light ? 0.99f : 0.12f;
        float tb = light ? 0.86f : 0.05f;

        ui_draw_kit_swatch((UiRect){r.x + 16.0f, r.y + 17.0f, 30.0f, 40.0f}, &catalog[i].kit);
        const char* name = catalog[i].name;
        unsigned int len = (unsigned int)strlen(name);
        float f = font_atlas_fit_size(get_font_atlas(), name, len, r.w - 150.0f, 30.0f, 18.0f);
        print_text_2d_rgba(name, len, r.x + 62.0f, r.y + (r.h - f) * 0.5f, f, tr, tg, tb, 1.0f);

        const char* tag = is_user ? "*" : (is_picked ? "OK" : "");
        if (tag[0] != '\0') {
            print_text_2d_rgba(tag, (unsigned int)strlen(tag), r.x + r.w - 58.0f, r.y + 22.0f, 26.0f, tr, tg, tb, 0.9f);
        }
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, content_h, 16.0f, &state->pick_scroll, pointer);

    ui_draw_button(
        pick_random_btn_rect(), i18n_get(STR_SETUP_RANDOM), 30.0f, UI_BTN_SUBTLE, state->pick_cursor == count, 1,
        pointer
    );
    ui_draw_button(
        pick_start_btn_rect(), i18n_get(STR_SEASON_START), 34.0f, UI_BTN_PRIMARY, state->pick_cursor == count + 1,
        picked == need, pointer
    );
}

static void draw_hub_standings(
    const SeasonMenuState* state, const Season* season, const RenderState* rs, const PointerState* pointer
)
{
    UiRect c = hub_card_rect();
    SeasonStandingRow rows[SEASON_MAX_CLUBS];
    season_compute_standings(season, rows);

    // Header row
    const float hy = c.y + 24.0f;
    const float col_rank = c.x + 34.0f;
    const float col_club = c.x + 136.0f;
    const float col_o = c.x + 680.0f;
    const float col_v = c.x + 780.0f;
    const float col_h = c.x + 880.0f;
    const float col_3p = c.x + 985.0f;
    const float col_2p = c.x + 1085.0f;
    const float col_1p = c.x + 1185.0f;
    const float col_0p = c.x + 1285.0f;
    const float col_j = c.x + 1415.0f;
    const float col_p = c.x + 1620.0f;

    draw_text_2d("#", col_rank, hy, 26.0f, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_NAME), col_club, hy, 26.0f, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_SEASON_COL_O), col_o, hy, 26.0f, TEXT_ALIGN_CENTER);
    draw_text_2d(i18n_get(STR_SEASON_COL_V), col_v, hy, 26.0f, TEXT_ALIGN_CENTER);
    draw_text_2d(i18n_get(STR_SEASON_COL_H), col_h, hy, 26.0f, TEXT_ALIGN_CENTER);
    draw_text_2d("3p", col_3p, hy, 26.0f, TEXT_ALIGN_CENTER);
    draw_text_2d("2p", col_2p, hy, 26.0f, TEXT_ALIGN_CENTER);
    draw_text_2d("1p", col_1p, hy, 26.0f, TEXT_ALIGN_CENTER);
    draw_text_2d("0p", col_0p, hy, 26.0f, TEXT_ALIGN_CENTER);
    draw_text_2d(i18n_get(STR_SEASON_COL_J), col_j, hy, 26.0f, TEXT_ALIGN_CENTER);
    draw_text_2d(i18n_get(STR_SEASON_COL_P), col_p, hy, 26.0f, TEXT_ALIGN_CENTER);
    render_draw_rect_2d(c.x + 24.0f, c.y + 66.0f, c.w - 48.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.22f);

    UiRect vp = {c.x + 20.0f, c.y + 78.0f, c.w - 40.0f, c.h - 96.0f};
    float content_h = (float)season->num_clubs * 48.0f + 16.0f;

    render_set_scissor_2d(rs, vp.x, vp.y, vp.w, vp.h);
    for (int i = 0; i < season->num_clubs; i++) {
        const SeasonStandingRow* r = &rows[i];
        float ry = vp.y + (float)i * 48.0f - state->hub_scroll.scroll_y;
        if (ry + 44.0f < vp.y || ry > vp.y + vp.h) continue;

        int is_user = (r->club_index == season->user_club);
        UiRect row_rect = {vp.x + 4.0f, ry, vp.w - 28.0f, 42.0f};
        if (is_user) {
            render_draw_rect_2d(row_rect.x, row_rect.y, row_rect.w, row_rect.h, 0.99f, 0.97f, 0.78f, 0.92f);
            ui_draw_border_2d(row_rect, 2.0f, 0.10f, 0.22f, 0.06f, 0.60f);
        } else if ((i & 1) == 0) {
            render_draw_rect_2d(row_rect.x, row_rect.y, row_rect.w, row_rect.h, 0.90f, 0.96f, 0.78f, 0.45f);
        }

        char buf[32];
        snprintf(buf, sizeof(buf), "%d.", i + 1);
        draw_text_2d(buf, col_rank, ry + 7.0f, 26.0f, TEXT_ALIGN_LEFT);

        ui_draw_kit_swatch((UiRect){col_club - 38.0f, ry + 7.0f, 24.0f, 28.0f}, &season->clubs[r->club_index].kit);
        draw_text_2d_fit(season->clubs[r->club_index].name, col_club, ry + 7.0f, 500.0f, 26.0f, TEXT_ALIGN_LEFT);

        snprintf(buf, sizeof(buf), "%d", r->played);
        draw_text_2d(buf, col_o, ry + 7.0f, 26.0f, TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->wins);
        draw_text_2d(buf, col_v, ry + 7.0f, 26.0f, TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->losses);
        draw_text_2d(buf, col_h, ry + 7.0f, 26.0f, TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->wins_3p);
        draw_text_2d(buf, col_3p, ry + 7.0f, 24.0f, TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->wins_2p);
        draw_text_2d(buf, col_2p, ry + 7.0f, 24.0f, TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->losses_1p);
        draw_text_2d(buf, col_1p, ry + 7.0f, 24.0f, TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->losses_0p);
        draw_text_2d(buf, col_0p, ry + 7.0f, 24.0f, TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d-%d", r->runs_for, r->runs_against);
        draw_text_2d(buf, col_j, ry + 7.0f, 24.0f, TEXT_ALIGN_CENTER);
        snprintf(buf, sizeof(buf), "%d", r->points);
        draw_text_2d(buf, col_p, ry + 6.0f, 28.0f, TEXT_ALIGN_CENTER);

        // Crisp playoff cutoff line right below the last qualifying spot.
        if (i + 1 == season->config.playoff_teams && i + 1 < season->num_clubs) {
            render_draw_rect_2d(vp.x + 8.0f, ry + 44.0f, vp.w - 36.0f, 3.0f, 0.14f, 0.44f, 0.16f, 0.80f);
        }
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, content_h, 16.0f, &state->hub_scroll, pointer);
}

static void format_match_scoreline(const SeasonMatch* m, char* out, size_t out_size)
{
    if (!m->played) {
        snprintf(out, out_size, "vs");
        return;
    }
    if (m->decided_in == SEASON_DECIDED_REGULATION) {
        snprintf(
            out, out_size, "%d-%d (%d-%d, %d-%d)", m->periods_won[0], m->periods_won[1], m->p0_runs[0], m->p0_runs[1],
            m->p1_runs[0], m->p1_runs[1]
        );
    } else if (m->decided_in == SEASON_DECIDED_SUPER) {
        snprintf(
            out, out_size, "%d-%ds (%d-%d, %d-%d, %d-%d)", m->periods_won[0], m->periods_won[1], m->p0_runs[0],
            m->p0_runs[1], m->p1_runs[0], m->p1_runs[1], m->super_runs[0], m->super_runs[1]
        );
    } else {
        snprintf(
            out, out_size, "%d-%dk (%d-%d, %d-%d, %d-%d)", m->periods_won[0], m->periods_won[1], m->p0_runs[0],
            m->p0_runs[1], m->p1_runs[0], m->p1_runs[1], m->contest_runs[0], m->contest_runs[1]
        );
    }
}

static void draw_hub_schedule(const SeasonMenuState* state, const Season* season, const PointerState* pointer)
{
    UiRect c = hub_card_rect();
    if (!season->config.has_regular_season || season->num_regular_rounds <= 0) {
        // Playoffs-only schedule: list today's active series cleanly.
        draw_text_2d(
            playoff_step_name(season->playoff_round_step), c.x + c.w * 0.5f, c.y + 30.0f, 38.0f, TEXT_ALIGN_CENTER
        );
        SeasonScheduledSlot slots[SEASON_MAX_DAY_MATCHES];
        int count = season_get_todays_matches(season, slots, SEASON_MAX_DAY_MATCHES);
        for (int i = 0; i < count; i++) {
            UiRect row = {c.x + 120.0f, c.y + 116.0f + (float)i * 116.0f, c.w - 240.0f, 96.0f};
            int is_user = (slots[i].club_a == season->user_club || slots[i].club_b == season->user_club);
            render_draw_rect_2d(
                row.x, row.y, row.w, row.h, is_user ? 0.99f : 0.93f, is_user ? 0.97f : 0.97f, is_user ? 0.78f : 0.85f,
                0.92f
            );
            ui_draw_border_2d(row, 2.0f, 0.08f, 0.12f, 0.05f, 0.55f);

            ui_draw_kit_swatch(
                (UiRect){row.x + 28.0f, row.y + 24.0f, 32.0f, 48.0f}, &season->clubs[slots[i].club_a].kit
            );
            draw_text_2d_fit(
                season->clubs[slots[i].club_a].name, row.x + 76.0f, row.y + 30.0f, 440.0f, 32.0f, TEXT_ALIGN_LEFT
            );

            char mid[48];
            snprintf(mid, sizeof(mid), "%d - %d", slots[i].wins_a, slots[i].wins_b);
            draw_text_2d(mid, row.x + row.w * 0.5f, row.y + 28.0f, 34.0f, TEXT_ALIGN_CENTER);

            ui_draw_kit_swatch(
                (UiRect){row.x + row.w - 60.0f, row.y + 24.0f, 32.0f, 48.0f}, &season->clubs[slots[i].club_b].kit
            );
            const char* bname = season->clubs[slots[i].club_b].name;
            float bw = get_text_width_2d(bname, (unsigned int)strlen(bname), 32.0f);
            if (bw > 440.0f) bw = 440.0f;
            draw_text_2d_fit(bname, row.x + row.w - 76.0f - bw, row.y + 30.0f, 440.0f, 32.0f, TEXT_ALIGN_LEFT);
        }
        return;
    }

    int rnd = state->schedule_round_view;
    if (rnd < 0) rnd = 0;
    if (rnd >= season->num_regular_rounds) rnd = season->num_regular_rounds - 1;

    ui_draw_button(
        hub_sched_prev_rect(), i18n_get(STR_UI_PREV), 26.0f, UI_BTN_SUBTLE, state->hub_focus == HUB_FOCUS_ROUND_PREV,
        rnd > 0, pointer
    );
    ui_draw_button(
        hub_sched_next_rect(), i18n_get(STR_UI_NEXT), 26.0f, UI_BTN_SUBTLE, state->hub_focus == HUB_FOCUS_ROUND_NEXT,
        rnd + 1 < season->num_regular_rounds, pointer
    );

    char title[64];
    snprintf(title, sizeof(title), i18n_get(STR_SEASON_ROUND_FMT), rnd + 1, season->num_regular_rounds);
    draw_text_2d(title, c.x + c.w * 0.5f, c.y + 28.0f, 36.0f, TEXT_ALIGN_CENTER);
    render_draw_rect_2d(c.x + 24.0f, c.y + 88.0f, c.w - 48.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

    int base = rnd * season->games_per_round;
    int drawn = 0;
    for (int g = 0; g < season->games_per_round && drawn < 8; g++) {
        const SeasonMatch* m = &season->regular_matches[base + g];
        if (m->club_a < 0 || m->club_b < 0) continue;

        float ry = c.y + 112.0f + (float)drawn * 92.0f;
        UiRect row = {c.x + 60.0f, ry, c.w - 120.0f, 78.0f};
        int is_user = (m->club_a == season->user_club || m->club_b == season->user_club);
        render_draw_rect_2d(
            row.x, row.y, row.w, row.h, is_user ? 0.99f : 0.93f, is_user ? 0.97f : 0.97f, is_user ? 0.78f : 0.85f, 0.90f
        );
        ui_draw_border_2d(row, is_user ? 2.5f : 1.5f, 0.08f, 0.12f, 0.05f, is_user ? 0.75f : 0.40f);

        ui_draw_kit_swatch((UiRect){row.x + 24.0f, row.y + 18.0f, 28.0f, 42.0f}, &season->clubs[m->club_a].kit);
        draw_text_2d_fit(season->clubs[m->club_a].name, row.x + 68.0f, row.y + 23.0f, 420.0f, 30.0f, TEXT_ALIGN_LEFT);

        char score[64];
        format_match_scoreline(m, score, sizeof(score));
        draw_text_2d_fit(score, row.x + row.w * 0.5f, row.y + 24.0f, 520.0f, 28.0f, TEXT_ALIGN_CENTER);

        ui_draw_kit_swatch((UiRect){row.x + row.w - 52.0f, row.y + 18.0f, 28.0f, 42.0f}, &season->clubs[m->club_b].kit);
        const char* bname = season->clubs[m->club_b].name;
        unsigned int blen = (unsigned int)strlen(bname);
        float bf = font_atlas_fit_size(get_font_atlas(), bname, blen, 420.0f, 30.0f, 18.0f);
        float bw = get_text_width_2d(bname, blen, bf);
        draw_text_2d_fit(bname, row.x + row.w - 68.0f - bw, row.y + 23.0f, 420.0f, 30.0f, TEXT_ALIGN_LEFT);

        drawn++;
    }
}

static void draw_series_card(
    UiRect r, const Season* season, const char* header, int club_a, int club_b, int seed_a, int seed_b, int wins_a,
    int wins_b, int winner_club
)
{
    int user_in = (club_a == season->user_club || club_b == season->user_club);
    render_draw_rect_2d(
        r.x, r.y, r.w, r.h, user_in ? 0.99f : 0.94f, user_in ? 0.97f : 0.98f, user_in ? 0.80f : 0.86f, 0.94f
    );
    ui_draw_border_2d(r, user_in ? 2.5f : 1.5f, 0.08f, 0.12f, 0.05f, user_in ? 0.80f : 0.45f);

    if (header && header[0] != '\0') {
        draw_text_2d_fit(header, r.x + 14.0f, r.y + 6.0f, r.w - 28.0f, 20.0f, TEXT_ALIGN_LEFT);
    }

    int clubs[2] = {club_a, club_b};
    int seeds[2] = {seed_a, seed_b};
    int wins[2] = {wins_a, wins_b};
    float row_y0 = r.y + (header ? 32.0f : 14.0f);
    float row_h = (r.h - (header ? 38.0f : 22.0f)) * 0.5f;

    for (int side = 0; side < 2; side++) {
        float y = row_y0 + (float)side * row_h;
        int c = clubs[side];
        if (side == 1) {
            render_draw_rect_2d(r.x + 12.0f, y - 2.0f, r.w - 24.0f, 1.5f, 0.08f, 0.12f, 0.05f, 0.16f);
        }
        int is_win = (winner_club >= 0 && winner_club == c);
        if (is_win) {
            render_draw_rect_2d(r.x + 4.0f, y + 1.0f, r.w - 8.0f, row_h - 4.0f, 0.78f, 0.93f, 0.56f, 0.55f);
        }

        if (c >= 0 && c < season->num_clubs) {
            float x = r.x + 14.0f;
            if (seeds[side] > 0) {
                char sb[16];
                snprintf(sb, sizeof(sb), "#%d", seeds[side]);
                draw_text_2d(sb, x, y + (row_h - 22.0f) * 0.5f, 22.0f, TEXT_ALIGN_LEFT);
                x += 38.0f;
            }
            ui_draw_kit_swatch((UiRect){x, y + (row_h - 24.0f) * 0.5f, 20.0f, 24.0f}, &season->clubs[c].kit);
            x += 28.0f;
            draw_text_2d_fit(
                season->clubs[c].name, x, y + (row_h - 24.0f) * 0.5f, r.w - (x - r.x) - 52.0f, 24.0f, TEXT_ALIGN_LEFT
            );

            char wb[8];
            snprintf(wb, sizeof(wb), "%d", wins[side]);
            draw_text_2d(wb, r.x + r.w - 26.0f, y + (row_h - 26.0f) * 0.5f, 26.0f, TEXT_ALIGN_CENTER);
        } else {
            draw_text_2d("-", r.x + 20.0f, y + (row_h - 24.0f) * 0.5f, 24.0f, TEXT_ALIGN_LEFT);
        }
    }
}

static void draw_hub_playoffs(const Season* season)
{
    UiRect c = hub_card_rect();
    const int n = season->config.playoff_teams;

    // Live projected seeding during Regular Season so the Playoffs tab is informative from Round 1!
    int projected = (season->phase == SEASON_PHASE_REGULAR);
    int proj_seeds[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    if (projected) {
        SeasonStandingRow rows[SEASON_MAX_CLUBS];
        season_compute_standings(season, rows);
        for (int i = 0; i < n && i < season->num_clubs; i++) {
            proj_seeds[i] = rows[i].club_index;
        }
        draw_text_2d_fit(
            i18n_get(STR_SEASON_PROJECTED_NOTE), c.x + c.w * 0.5f, c.y + 18.0f, c.w - 80.0f, 26.0f, TEXT_ALIGN_CENTER
        );
    } else if (season->config.has_regular_season && n == 8) {
        draw_text_2d_fit(
            i18n_get(STR_SEASON_RESEED_NOTE), c.x + c.w * 0.5f, c.y + 18.0f, c.w - 80.0f, 24.0f, TEXT_ALIGN_CENTER
        );
    }

    if (n == 8) {
        const float col_w = 480.0f;
        const float col0_x = c.x + 56.0f;
        const float col1_x = c.x + 636.0f;
        const float col2_x = c.x + 1216.0f;
        const float card_h = 116.0f;

        draw_text_2d(i18n_get(STR_SEASON_PHASE_QF), col0_x + col_w * 0.5f, c.y + 56.0f, 28.0f, TEXT_ALIGN_CENTER);
        draw_text_2d(i18n_get(STR_SEASON_PHASE_SF), col1_x + col_w * 0.5f, c.y + 56.0f, 28.0f, TEXT_ALIGN_CENTER);
        draw_text_2d(i18n_get(STR_SEASON_PHASE_FINAL), col2_x + col_w * 0.5f, c.y + 56.0f, 28.0f, TEXT_ALIGN_CENTER);

        const int qf_pairs[4][2] = {{0, 7}, {1, 6}, {2, 5}, {3, 4}};
        for (int i = 0; i < 4; i++) {
            UiRect r = {col0_x, c.y + 104.0f + (float)i * 144.0f, col_w, card_h};
            const PlayoffSeries* s = &season->series[SEASON_SERIES_QF0 + i];
            if (projected) {
                draw_series_card(
                    r, season, NULL, proj_seeds[qf_pairs[i][0]], proj_seeds[qf_pairs[i][1]], qf_pairs[i][0] + 1,
                    qf_pairs[i][1] + 1, 0, 0, -1
                );
            } else {
                draw_series_card(
                    r, season, NULL, s->club_a, s->club_b, s->seed_a, s->seed_b, s->wins_a, s->wins_b, s->winner_club
                );
            }
        }

        UiRect sf0 = {col1_x, c.y + 176.0f, col_w, card_h};
        UiRect sf1 = {col1_x, c.y + 464.0f, col_w, card_h};
        const PlayoffSeries* s0 = &season->series[SEASON_SERIES_SF0];
        const PlayoffSeries* s1 = &season->series[SEASON_SERIES_SF1];
        draw_series_card(
            sf0, season, NULL, s0->club_a, s0->club_b, s0->seed_a, s0->seed_b, s0->wins_a, s0->wins_b, s0->winner_club
        );
        draw_series_card(
            sf1, season, NULL, s1->club_a, s1->club_b, s1->seed_a, s1->seed_b, s1->wins_a, s1->wins_b, s1->winner_club
        );

        UiRect fin = {col2_x, c.y + 236.0f, col_w, 134.0f};
        UiRect brz = {col2_x, c.y + 464.0f, col_w, 134.0f};
        const PlayoffSeries* sf = &season->series[SEASON_SERIES_FINAL];
        const PlayoffSeries* sb = &season->series[SEASON_SERIES_BRONZE];
        draw_series_card(
            fin, season, i18n_get(STR_SEASON_PHASE_FINAL), sf->club_a, sf->club_b, sf->seed_a, sf->seed_b, sf->wins_a,
            sf->wins_b, sf->winner_club
        );
        draw_series_card(
            brz, season, i18n_get(STR_SEASON_PHASE_BRONZE), sb->club_a, sb->club_b, sb->seed_a, sb->seed_b, sb->wins_a,
            sb->wins_b, sb->winner_club
        );

        // Clean connecting lines SF -> Final
        ui_draw_line_2d(
            col1_x + col_w, sf0.y + sf0.h * 0.5f, col2_x, fin.y + fin.h * 0.35f, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
        );
        ui_draw_line_2d(
            col1_x + col_w, sf1.y + sf1.h * 0.5f, col2_x, fin.y + fin.h * 0.65f, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
        );
    } else if (n == 4) {
        const float col_w = 560.0f;
        const float col0_x = c.x + 216.0f;
        const float col1_x = c.x + 976.0f;

        draw_text_2d(i18n_get(STR_SEASON_PHASE_SF), col0_x + col_w * 0.5f, c.y + 66.0f, 32.0f, TEXT_ALIGN_CENTER);
        draw_text_2d(
            i18n_get(STR_SEASON_PHASE_FINALS_DAY), col1_x + col_w * 0.5f, c.y + 66.0f, 32.0f, TEXT_ALIGN_CENTER
        );

        UiRect sf0 = {col0_x, c.y + 152.0f, col_w, 140.0f};
        UiRect sf1 = {col0_x, c.y + 422.0f, col_w, 140.0f};
        const PlayoffSeries* s0 = &season->series[SEASON_SERIES_SF0];
        const PlayoffSeries* s1 = &season->series[SEASON_SERIES_SF1];
        if (projected) {
            draw_series_card(sf0, season, NULL, proj_seeds[0], proj_seeds[3], 1, 4, 0, 0, -1);
            draw_series_card(sf1, season, NULL, proj_seeds[1], proj_seeds[2], 2, 3, 0, 0, -1);
        } else {
            draw_series_card(
                sf0, season, NULL, s0->club_a, s0->club_b, s0->seed_a, s0->seed_b, s0->wins_a, s0->wins_b,
                s0->winner_club
            );
            draw_series_card(
                sf1, season, NULL, s1->club_a, s1->club_b, s1->seed_a, s1->seed_b, s1->wins_a, s1->wins_b,
                s1->winner_club
            );
        }

        UiRect fin = {col1_x, c.y + 152.0f, col_w, 152.0f};
        UiRect brz = {col1_x, c.y + 422.0f, col_w, 152.0f};
        const PlayoffSeries* sf = &season->series[SEASON_SERIES_FINAL];
        const PlayoffSeries* sb = &season->series[SEASON_SERIES_BRONZE];
        draw_series_card(
            fin, season, i18n_get(STR_SEASON_PHASE_FINAL), sf->club_a, sf->club_b, sf->seed_a, sf->seed_b, sf->wins_a,
            sf->wins_b, sf->winner_club
        );
        draw_series_card(
            brz, season, i18n_get(STR_SEASON_PHASE_BRONZE), sb->club_a, sb->club_b, sb->seed_a, sb->seed_b, sb->wins_a,
            sb->wins_b, sb->winner_club
        );

        ui_draw_line_2d(
            col0_x + col_w, sf0.y + sf0.h * 0.5f, col1_x, fin.y + fin.h * 0.4f, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
        );
        ui_draw_line_2d(
            col0_x + col_w, sf1.y + sf1.h * 0.5f, col1_x, fin.y + fin.h * 0.6f, 2.5f, 0.10f, 0.16f, 0.06f, 0.40f
        );
    } else {
        // 2-club Final
        UiRect fin = {c.x + (c.w - 680.0f) * 0.5f, c.y + 220.0f, 680.0f, 190.0f};
        const PlayoffSeries* sf = &season->series[SEASON_SERIES_FINAL];
        if (projected) {
            draw_series_card(
                fin, season, i18n_get(STR_SEASON_PHASE_FINAL), proj_seeds[0], proj_seeds[1], 1, 2, 0, 0, -1
            );
        } else {
            draw_series_card(
                fin, season, i18n_get(STR_SEASON_PHASE_FINAL), sf->club_a, sf->club_b, sf->seed_a, sf->seed_b,
                sf->wins_a, sf->wins_b, sf->winner_club
            );
        }
    }
}

static void
draw_hub_stats(const SeasonMenuState* state, const Season* season, const RenderState* rs, const PointerState* pointer)
{
    UiRect c = hub_card_rect();
    ui_draw_button(
        hub_stats_toggle_rect(0), i18n_get(STR_SEASON_STATS_BATTERS), 25.0f,
        (state->stats_mode == 0) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->hub_focus == HUB_FOCUS_STATS_BATTERS, 1,
        pointer
    );
    ui_draw_button(
        hub_stats_toggle_rect(1), i18n_get(STR_SEASON_STATS_RUNNERS), 25.0f,
        (state->stats_mode == 1) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->hub_focus == HUB_FOCUS_STATS_RUNNERS, 1,
        pointer
    );

    SeasonLeaderboardEntry entries[20];
    int count = (state->stats_mode == 0) ? season_get_top_batters(season, entries, 20)
                                         : season_get_top_runners(season, entries, 20);
    if (count == 0) {
        draw_text_2d(i18n_get(STR_SEASON_NO_STATS_YET), c.x + c.w * 0.5f, c.y + 320.0f, 34.0f, TEXT_ALIGN_CENTER);
        return;
    }

    const float hy = c.y + 92.0f;
    draw_text_2d("#", c.x + 44.0f, hy, 25.0f, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_COL_NAME), c.x + 120.0f, hy, 25.0f, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_CLUBS_TITLE), c.x + 680.0f, hy, 25.0f, TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(STR_SEASON_COL_O), c.x + 1220.0f, hy, 25.0f, TEXT_ALIGN_CENTER);
    if (state->stats_mode == 0) {
        draw_text_2d(i18n_get(STR_SEASON_COL_KT), c.x + 1420.0f, hy, 25.0f, TEXT_ALIGN_CENTER);
        draw_text_2d(i18n_get(STR_SEASON_COL_YHT), c.x + 1610.0f, hy, 25.0f, TEXT_ALIGN_CENTER);
    } else {
        draw_text_2d(i18n_get(STR_SEASON_COL_TUODUT), c.x + 1540.0f, hy, 25.0f, TEXT_ALIGN_CENTER);
    }
    render_draw_rect_2d(c.x + 24.0f, c.y + 128.0f, c.w - 48.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

    UiRect vp = {c.x + 20.0f, c.y + 138.0f, c.w - 40.0f, c.h - 156.0f};
    float content_h = (float)count * 46.0f + 16.0f;

    render_set_scissor_2d(rs, vp.x, vp.y, vp.w, vp.h);
    for (int i = 0; i < count; i++) {
        const SeasonLeaderboardEntry* e = &entries[i];
        float ry = vp.y + (float)i * 46.0f - state->hub_scroll.scroll_y;
        if (ry + 42.0f < vp.y || ry > vp.y + vp.h) continue;

        int is_user = (e->club_index == season->user_club);
        if (is_user) {
            render_draw_rect_2d(vp.x + 4.0f, ry, vp.w - 28.0f, 40.0f, 0.99f, 0.97f, 0.78f, 0.90f);
        } else if ((i & 1) == 0) {
            render_draw_rect_2d(vp.x + 4.0f, ry, vp.w - 28.0f, 40.0f, 0.90f, 0.96f, 0.78f, 0.45f);
        }

        char buf[32];
        snprintf(buf, sizeof(buf), "%d.", i + 1);
        draw_text_2d(buf, c.x + 44.0f, ry + 6.0f, 25.0f, TEXT_ALIGN_LEFT);

        const TeamData* club = &season->clubs[e->club_index];
        const char* pname = (e->player_index < club->num_players) ? club->players[e->player_index].name : "?";
        draw_text_2d_fit(pname, c.x + 120.0f, ry + 6.0f, 520.0f, 26.0f, TEXT_ALIGN_LEFT);

        ui_draw_kit_swatch((UiRect){c.x + 642.0f, ry + 7.0f, 22.0f, 26.0f}, &club->kit);
        draw_text_2d_fit(club->name, c.x + 680.0f, ry + 6.0f, 460.0f, 25.0f, TEXT_ALIGN_LEFT);

        snprintf(buf, sizeof(buf), "%d", e->matches);
        draw_text_2d(buf, c.x + 1220.0f, ry + 6.0f, 25.0f, TEXT_ALIGN_CENTER);

        if (state->stats_mode == 0) {
            snprintf(buf, sizeof(buf), "%d+%d", e->kunnarit, e->tavalliset);
            draw_text_2d(buf, c.x + 1420.0f, ry + 6.0f, 25.0f, TEXT_ALIGN_CENTER);
            snprintf(buf, sizeof(buf), "%d", e->kunnarit + e->tavalliset);
            draw_text_2d(buf, c.x + 1610.0f, ry + 5.0f, 27.0f, TEXT_ALIGN_CENTER);
        } else {
            snprintf(buf, sizeof(buf), "%d", e->tuodut);
            draw_text_2d(buf, c.x + 1540.0f, ry + 5.0f, 27.0f, TEXT_ALIGN_CENTER);
        }
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, content_h, 16.0f, &state->hub_scroll, pointer);
}

static void
draw_hub(const SeasonMenuState* state, const Season* season, const PointerState* pointer, const RenderState* rs)
{
    ui_draw_back_button(pointer);
    ui_draw_button(
        hub_save_btn_rect(), i18n_get(STR_SEASON_SAVE), 28.0f, UI_BTN_SUBTLE, state->hub_focus == HUB_FOCUS_SAVE, 1,
        pointer
    );

    const int has_reg = season->config.has_regular_season;
    UiTabStripSpec tabs = hub_tab_spec(has_reg);
    const char* tab_labels_full[4] = {
        i18n_get(STR_SEASON_TAB_STANDINGS),
        i18n_get(STR_SEASON_TAB_SCHEDULE),
        i18n_get(STR_SEASON_TAB_PLAYOFFS),
        i18n_get(STR_SEASON_TAB_STATS),
    };
    const char* tab_labels_po[3] = {
        i18n_get(STR_SEASON_TAB_PLAYOFFS),
        i18n_get(STR_SEASON_TAB_SCHEDULE),
        i18n_get(STR_SEASON_TAB_STATS),
    };
    ui_draw_tab_strip(
        &tabs, has_reg ? tab_labels_full : tab_labels_po, hub_enum_to_visible_tab(has_reg, state->hub_tab), 27.0f,
        state->hub_focus < HUB_FOCUS_TAB + tabs.count, pointer
    );

    ui_draw_panel(hub_card_rect());
    switch (state->hub_tab) {
    case SEASON_HUB_TAB_STANDINGS:
        draw_hub_standings(state, season, rs, pointer);
        break;
    case SEASON_HUB_TAB_SCHEDULE:
        draw_hub_schedule(state, season, pointer);
        break;
    case SEASON_HUB_TAB_PLAYOFFS:
        draw_hub_playoffs(season);
        break;
    case SEASON_HUB_TAB_STATS:
    default:
        draw_hub_stats(state, season, rs, pointer);
        break;
    }
    if (state->hub_focus == HUB_FOCUS_BODY) {
        ui_draw_focus_ring(hub_body_viewport());
    }
    const int main_focused = (state->hub_focus == HUB_FOCUS_MAIN);

    // Bottom Action Dock
    UiRect dock = hub_dock_rect();
    ui_draw_panel(dock);

    if (season_is_finished(season)) {
        char champ_buf[96];
        const char* cname = (season->gold_club >= 0 && season->gold_club < season->num_clubs)
                                ? season->clubs[season->gold_club].name
                                : "";
        snprintf(champ_buf, sizeof(champ_buf), i18n_get(STR_SEASON_FINISHED_BANNER_FMT), cname);
        if (season->gold_club >= 0 && season->gold_club < season->num_clubs) {
            ui_draw_kit_swatch(
                (UiRect){dock.x + 32.0f, dock.y + 36.0f, 36.0f, 54.0f}, &season->clubs[season->gold_club].kit
            );
        }
        draw_text_2d_fit(champ_buf, dock.x + 88.0f, dock.y + 40.0f, 1180.0f, 40.0f, TEXT_ALIGN_LEFT);
        ui_draw_button(
            hub_cta_btn_rect(), i18n_get(STR_SEASON_PODIUM_BTN), 32.0f, UI_BTN_PRIMARY, main_focused, 1, pointer
        );
        return;
    }

    SeasonScheduledSlot user_slot;
    if (season_find_user_match_today(season, &user_slot)) {
        char meta[96];
        if (!user_slot.is_playoff) {
            snprintf(
                meta, sizeof(meta), i18n_get(STR_SEASON_ROUND_FMT), season->current_round + 1,
                season->num_regular_rounds
            );
        } else {
            const char* stage_lbl =
                (user_slot.index == SEASON_SERIES_BRONZE)
                    ? i18n_get(STR_SEASON_PHASE_BRONZE)
                    : ((user_slot.index == SEASON_SERIES_FINAL) ? i18n_get(STR_SEASON_PHASE_FINAL)
                                                                : playoff_step_name(season->playoff_round_step));
            snprintf(meta, sizeof(meta), "%s  ·  %d - %d", stage_lbl, user_slot.wins_a, user_slot.wins_b);
        }
        draw_text_2d(meta, dock.x + 32.0f, dock.y + 18.0f, 24.0f, TEXT_ALIGN_LEFT);

        ui_draw_kit_swatch(
            (UiRect){dock.x + 32.0f, dock.y + 56.0f, 30.0f, 44.0f}, &season->clubs[user_slot.club_a].kit
        );
        const char* name_a = season->clubs[user_slot.club_a].name;
        const char* name_b = season->clubs[user_slot.club_b].name;
        char matchup_a[96];
        snprintf(matchup_a, sizeof(matchup_a), "%s   vs", name_a);
        float w_a = get_text_width_2d(matchup_a, (unsigned int)strlen(matchup_a), 36.0f);
        if (w_a > 540.0f) w_a = 540.0f;
        draw_text_2d_fit(matchup_a, dock.x + 78.0f, dock.y + 58.0f, 540.0f, 36.0f, TEXT_ALIGN_LEFT);
        float swatch_b_x = dock.x + 78.0f + w_a + 24.0f;
        ui_draw_kit_swatch((UiRect){swatch_b_x, dock.y + 56.0f, 30.0f, 44.0f}, &season->clubs[user_slot.club_b].kit);
        draw_text_2d_fit(name_b, swatch_b_x + 44.0f, dock.y + 58.0f, 540.0f, 36.0f, TEXT_ALIGN_LEFT);

        ui_draw_button(
            hub_cta_btn_rect(), i18n_get(STR_SEASON_PLAY_MATCH), 34.0f, UI_BTN_PRIMARY, main_focused, 1, pointer
        );
    } else {
        const char* msg = (season->phase == SEASON_PHASE_REGULAR) ? i18n_get(STR_SEASON_BYE_DAY)
                                                                  : i18n_get(STR_SEASON_ELIMINATED_DAY);
        draw_text_2d_fit(msg, dock.x + 36.0f, dock.y + 44.0f, 1200.0f, 34.0f, TEXT_ALIGN_LEFT);
        ui_draw_button(
            hub_cta_btn_rect(), i18n_get(STR_SEASON_SIM_ROUND), 32.0f, UI_BTN_PRIMARY, main_focused, 1, pointer
        );
    }
}

static void draw_podium(const SeasonMenuState* state, const Season* season, const PointerState* pointer)
{
    ui_draw_back_button(pointer);
    draw_text_2d(i18n_get(STR_SEASON_PODIUM_TITLE), VIRTUAL_WIDTH * 0.5f, 64.0f, 72.0f, TEXT_ALIGN_CENTER);

    // Gold / Silver / Bronze podium cards
    const int medal_clubs[3] = {season->silver_club, season->gold_club, season->bronze_club};
    const StringId medal_titles[3] = {STR_SEASON_SILVER, STR_SEASON_GOLD, STR_SEASON_BRONZE};
    const float medal_y[3] = {246.0f, 186.0f, 276.0f};
    const float medal_h[3] = {294.0f, 354.0f, 264.0f};
    const float medal_rgb[3][3] = {{0.76f, 0.79f, 0.82f}, {0.95f, 0.78f, 0.20f}, {0.80f, 0.52f, 0.28f}};

    for (int i = 0; i < 3; i++) {
        if (medal_clubs[i] < 0 || medal_clubs[i] >= season->num_clubs) continue;
        UiRect r = {160.0f + (float)i * 548.0f, medal_y[i], 504.0f, medal_h[i]};
        ui_draw_panel(r);
        render_draw_rect_2d(
            r.x + 4.0f, r.y + 4.0f, r.w - 8.0f, 52.0f, medal_rgb[i][0], medal_rgb[i][1], medal_rgb[i][2], 0.92f
        );
        draw_text_2d(i18n_get(medal_titles[i]), r.x + r.w * 0.5f, r.y + 14.0f, 32.0f, TEXT_ALIGN_CENTER);

        const TeamData* club = &season->clubs[medal_clubs[i]];
        ui_draw_kit_swatch((UiRect){r.x + r.w * 0.5f - 32.0f, r.y + 84.0f, 64.0f, 84.0f}, &club->kit);
        draw_text_2d_fit(club->name, r.x + r.w * 0.5f, r.y + 190.0f, r.w - 48.0f, 40.0f, TEXT_ALIGN_CENTER);
    }

    // Season individual awards (Lyöjäkuningas & Etenijäkuningas)
    SeasonLeaderboardEntry top_bat[1];
    SeasonLeaderboardEntry top_run[1];
    int has_bat = season_get_top_batters(season, top_bat, 1);
    int has_run = season_get_top_runners(season, top_run, 1);

    UiRect aw_l = {160.0f, 578.0f, 780.0f, 168.0f};
    UiRect aw_r = {980.0f, 578.0f, 780.0f, 168.0f};
    ui_draw_panel(aw_l);
    ui_draw_panel(aw_r);

    draw_text_2d(i18n_get(STR_SEASON_AWARD_BATTER), aw_l.x + 28.0f, aw_l.y + 20.0f, 30.0f, TEXT_ALIGN_LEFT);
    if (has_bat) {
        const TeamData* c = &season->clubs[top_bat[0].club_index];
        char line[96];
        snprintf(
            line, sizeof(line), "%s (%s)  ·  %d+%d = %d", c->players[top_bat[0].player_index].name, c->name,
            top_bat[0].kunnarit, top_bat[0].tavalliset, top_bat[0].kunnarit + top_bat[0].tavalliset
        );
        ui_draw_kit_swatch((UiRect){aw_l.x + 28.0f, aw_l.y + 78.0f, 32.0f, 48.0f}, &c->kit);
        draw_text_2d_fit(line, aw_l.x + 76.0f, aw_l.y + 84.0f, aw_l.w - 104.0f, 34.0f, TEXT_ALIGN_LEFT);
    }

    draw_text_2d(i18n_get(STR_SEASON_AWARD_RUNNER), aw_r.x + 28.0f, aw_r.y + 20.0f, 30.0f, TEXT_ALIGN_LEFT);
    if (has_run) {
        const TeamData* c = &season->clubs[top_run[0].club_index];
        char line[96];
        snprintf(
            line, sizeof(line), "%s (%s)  ·  %d", c->players[top_run[0].player_index].name, c->name, top_run[0].tuodut
        );
        ui_draw_kit_swatch((UiRect){aw_r.x + 28.0f, aw_r.y + 78.0f, 32.0f, 48.0f}, &c->kit);
        draw_text_2d_fit(line, aw_r.x + 76.0f, aw_r.y + 84.0f, aw_r.w - 104.0f, 34.0f, TEXT_ALIGN_LEFT);
    }

    // Classic scrolling credits ribbon when the user won Gold!
    if (season->gold_club == season->user_club) {
        draw_text_2d(i18n_get(STR_SEASON_CREDITS), state->credits_scroll_x, 792.0f, 34.0f, TEXT_ALIGN_LEFT);
    }

    ui_draw_button(podium_continue_rect(), i18n_get(STR_CONTINUE), 36.0f, UI_BTN_PRIMARY, 1, 1, pointer);
}

static void draw_load_save(const SeasonMenuState* state, const PointerState* pointer)
{
    const int is_save = (state->screen == SEASON_SCREEN_SAVE);
    ui_draw_back_button(pointer);
    draw_text_2d(
        i18n_get(is_save ? STR_SEASON_SAVE_TITLE : STR_SEASON_LOAD_TITLE), VIRTUAL_WIDTH * 0.5f, 70.0f, 68.0f,
        TEXT_ALIGN_CENTER
    );

    for (int i = 0; i < 5; i++) {
        UiRect r = slot_card_rect(i);
        const SeasonSaveSlotInfo* info = &state->save_slots[i];
        int enabled = is_save || info->exists;
        UiButtonResult st = ui_button_interact(r, pointer, enabled);
        int light = ui_draw_row_bg(r, state->slot_pointer == i, 0, st.hovered, st.pressed, !enabled);
        float tr = light ? 0.96f : 0.08f;
        float tg = light ? 0.99f : 0.12f;
        float tb = light ? 0.86f : 0.05f;

        char slot_num[8];
        snprintf(slot_num, sizeof(slot_num), "%d.", i + 1);
        print_text_2d_rgba(slot_num, (unsigned int)strlen(slot_num), r.x + 28.0f, r.y + 38.0f, 34.0f, tr, tg, tb, 1.0f);

        if (!info->exists) {
            const char* empty = i18n_get(STR_SEASON_EMPTY_SLOT);
            print_text_2d_rgba(empty, (unsigned int)strlen(empty), r.x + 110.0f, r.y + 38.0f, 32.0f, tr, tg, tb, 0.70f);
        } else {
            ui_draw_kit_swatch((UiRect){r.x + 96.0f, r.y + 28.0f, 36.0f, 56.0f}, &info->user_club_kit);
            print_text_2d_rgba(
                info->user_club_name, (unsigned int)strlen(info->user_club_name), r.x + 154.0f, r.y + 20.0f, 34.0f, tr,
                tg, tb, 1.0f
            );

            char detail[128];
            if (info->phase == SEASON_PHASE_FINISHED) {
                snprintf(detail, sizeof(detail), i18n_get(STR_SEASON_SLOT_DONE_FMT), info->champion_name);
            } else if (info->phase == SEASON_PHASE_REGULAR) {
                snprintf(
                    detail, sizeof(detail), i18n_get(STR_SEASON_SLOT_REG_FMT), info->current_round + 1,
                    info->num_regular_rounds
                );
            } else {
                snprintf(
                    detail, sizeof(detail), i18n_get(STR_SEASON_SLOT_PO_FMT), playoff_step_name(info->playoff_step)
                );
            }
            print_text_2d_rgba(
                detail, (unsigned int)strlen(detail), r.x + 154.0f, r.y + 62.0f, 25.0f, tr, tg, tb, 0.85f
            );
        }
    }

    if (is_save && state->save_failed) {
        draw_text_2d(i18n_get(STR_SEASON_SAVE_FAILED), VIRTUAL_WIDTH * 0.5f, 896.0f, 32.0f, TEXT_ALIGN_CENTER);
    }
}

void draw_season_menu(
    const SeasonMenuState* state, const Season* season, const TeamData* catalog, int catalog_count,
    const PointerState* pointer, const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    switch (state->screen) {
    case SEASON_SCREEN_ENTRY:
        draw_entry(state, season, pointer);
        break;
    case SEASON_SCREEN_SETUP:
        draw_setup(state, catalog, catalog_count, pointer, rs);
        break;
    case SEASON_SCREEN_PICK_CLUBS:
        draw_pick_clubs(state, catalog, catalog_count, pointer, rs);
        break;
    case SEASON_SCREEN_HUB:
        if (season) draw_hub(state, season, pointer, rs);
        break;
    case SEASON_SCREEN_PODIUM:
        if (season) draw_podium(state, season, pointer);
        break;
    case SEASON_SCREEN_LOAD:
    case SEASON_SCREEN_SAVE:
        draw_load_save(state, pointer);
        break;
    }
}
