#include "cup_menu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "display.h"
#include "key_states.h"
#include "session.h"
#include "font.h"
#include "i18n.h"
#include "render.h"
#include "menu_helpers.h"
#include "cup.h"
#include "platform.h"
#include "rng.h"
#include "ui_draw.h"
#include "ui_layout.h"

static int save_cup(StateInfo* stateInfo, int slot);
static int load_cup(StateInfo* stateInfo, int slot);
static void scan_save_slots(CupMenuState* cupMenuState, int num_teams);

// The ongoing-cup menu, in screen order. One list read by both update and draw, so the cursor and the
// labels cannot drift apart. A won cup offers only the views and the way out.
typedef enum {
    CUP_ONGOING_NEXT_DAY,
    CUP_ONGOING_SCHEDULE,
    CUP_ONGOING_BRACKET,
    CUP_ONGOING_SAVE,
    CUP_ONGOING_MAIN_MENU,
    CUP_ONGOING_ITEM_COUNT
} CupOngoingItem;

static UiRect cup_initial_btn_rect(int index)
{
    const float btn_w = 500.0f;
    const float btn_h = 76.0f;
    return (UiRect){((float)VIRTUAL_WIDTH - btn_w) * 0.5f, 390.0f + (float)index * 96.0f, btn_w, btn_h};
}

static UiRect cup_ongoing_btn_rect(int index)
{
    const float btn_w = 540.0f;
    const float btn_h = 72.0f;
    return (UiRect){((float)VIRTUAL_WIDTH - btn_w) * 0.5f, 290.0f + (float)index * 90.0f, btn_w, btn_h};
}

static UiScrollListSpec cup_new_team_list_spec(int num_teams)
{
    return (UiScrollListSpec){
        .viewport = {160.0f, 270.0f, 760.0f, 580.0f},
        .item_count = num_teams,
        .row_height = 64.0f,
        .row_gap = 8.0f,
        .scrollbar_w = 18.0f,
    };
}

static UiRect cup_new_scout_card_rect(void)
{
    return (UiRect){1000.0f, 328.0f, 760.0f, 424.0f};
}

static UiRect cup_new_option_btn_rect(int index)
{
    const float btn_w = 520.0f;
    const float btn_h = 76.0f;
    return (UiRect){((float)VIRTUAL_WIDTH - btn_w) * 0.5f, 320.0f + (float)index * 96.0f, btn_w, btn_h};
}

static UiRect cup_slot_card_rect(int index)
{
    const float card_w = 1100.0f;
    const float card_h = 108.0f;
    return (UiRect){((float)VIRTUAL_WIDTH - card_w) * 0.5f, 224.0f + (float)index * 124.0f, card_w, card_h};
}

static UiRect cup_view_continue_rect(void)
{
    return (UiRect){((float)VIRTUAL_WIDTH - 380.0f) * 0.5f, 900.0f, 380.0f, 62.0f};
}

static int cup_ongoing_items(const Cup* cup, CupOngoingItem items[CUP_ONGOING_ITEM_COUNT])
{
    const int finished = cup_is_finished(cup);
    int count = 0;
    if (!finished) items[count++] = CUP_ONGOING_NEXT_DAY;
    items[count++] = CUP_ONGOING_SCHEDULE;
    items[count++] = CUP_ONGOING_BRACKET;
    if (!finished) items[count++] = CUP_ONGOING_SAVE;
    items[count++] = CUP_ONGOING_MAIN_MENU;
    return count;
}

static StringId cup_ongoing_item_label(CupOngoingItem item)
{
    switch (item) {
    case CUP_ONGOING_NEXT_DAY:
        return STR_CUP_NEXT_DAY;
    case CUP_ONGOING_SCHEDULE:
        return STR_CUP_SCHEDULE;
    case CUP_ONGOING_BRACKET:
        return STR_CUP_TREE;
    case CUP_ONGOING_SAVE:
        return STR_CUP_SAVE;
    case CUP_ONGOING_MAIN_MENU:
    case CUP_ONGOING_ITEM_COUNT:
        break;
    }
    return STR_MAIN_MENU;
}

// Shows the ongoing menu with the cursor on `focus`, or on the first item if this cup does not offer it.
static void show_cup_ongoing_menu(CupMenuState* cupMenuState, const Cup* cup, CupOngoingItem focus)
{
    CupOngoingItem items[CUP_ONGOING_ITEM_COUNT];
    int count = cup_ongoing_items(cup, items);
    cupMenuState->screen = CUP_MENU_SCREEN_ONGOING;
    cupMenuState->ongoing.rem = count;
    cupMenuState->ongoing.pointer = 0;
    for (int i = 0; i < count; i++) {
        if (items[i] == focus) cupMenuState->ongoing.pointer = i;
    }
}

void open_cup_ongoing_menu(CupMenuState* cupMenuState, const Cup* cup)
{
    show_cup_ongoing_menu(cupMenuState, cup, CUP_ONGOING_NEXT_DAY);
}

static int cup_team_ids_in_range(const Cup* cup, int num_teams)
{
    if (cup == NULL || num_teams <= 0) return 0;
    if (cup->user_team_id < 0 || cup->user_team_id >= num_teams) return 0;
    for (int i = 0; i < cup->num_matches; i++) {
        const CupMatch* m = &cup->matches[i];
        if (m->team_a_id != -1 && (m->team_a_id < 0 || m->team_a_id >= num_teams)) return 0;
        if (m->team_b_id != -1 && (m->team_b_id < 0 || m->team_b_id >= num_teams)) return 0;
        if (m->winner_id != CUP_MATCH_NO_WINNER && (m->winner_id < 0 || m->winner_id >= num_teams)) return 0;
    }
    return 1;
}

static void init_cup_view_tree_state(CupViewTreeState* view_tree_state)
{
    view_tree_state->tree_coordinates[0].x = -0.65f;
    view_tree_state->tree_coordinates[0].y = -0.6f;
    view_tree_state->tree_coordinates[1].x = -0.65f;
    view_tree_state->tree_coordinates[1].y = -0.2f;
    view_tree_state->tree_coordinates[2].x = -0.65f;
    view_tree_state->tree_coordinates[2].y = 0.2f;
    view_tree_state->tree_coordinates[3].x = -0.65f;
    view_tree_state->tree_coordinates[3].y = 0.6f;
    view_tree_state->tree_coordinates[4].x = 0.65f;
    view_tree_state->tree_coordinates[4].y = -0.6f;
    view_tree_state->tree_coordinates[5].x = 0.65f;
    view_tree_state->tree_coordinates[5].y = -0.2f;
    view_tree_state->tree_coordinates[6].x = 0.65f;
    view_tree_state->tree_coordinates[6].y = 0.2f;
    view_tree_state->tree_coordinates[7].x = 0.65f;
    view_tree_state->tree_coordinates[7].y = 0.6f;
    view_tree_state->tree_coordinates[8].x = -0.45f;
    view_tree_state->tree_coordinates[8].y = -0.4f;
    view_tree_state->tree_coordinates[9].x = -0.45f;
    view_tree_state->tree_coordinates[9].y = 0.4f;
    view_tree_state->tree_coordinates[10].x = 0.45f;
    view_tree_state->tree_coordinates[10].y = -0.4f;
    view_tree_state->tree_coordinates[11].x = 0.45f;
    view_tree_state->tree_coordinates[11].y = 0.4f;
    view_tree_state->tree_coordinates[12].x = -0.25f;
    view_tree_state->tree_coordinates[12].y = 0.0f;
    view_tree_state->tree_coordinates[13].x = 0.25f;
    view_tree_state->tree_coordinates[13].y = 0.0f;
}

// =============================================================================
// Screen-specific Update Functions
// =============================================================================

static void activate_initial_item(CupMenuState* cupMenuState, StateInfo* stateInfo)
{
    int menu_offset = (stateInfo->cup != NULL) ? 1 : 0;

    if (cupMenuState->initial.pointer == 0 && stateInfo->cup != NULL) {
        open_cup_ongoing_menu(cupMenuState, stateInfo->cup);
    } else if (cupMenuState->initial.pointer == (0 + menu_offset)) {
        cupMenuState->screen = CUP_MENU_SCREEN_NEW_CUP;
        cupMenuState->new_cup.new_cup_stage = NEW_CUP_STAGE_TEAM_SELECTION;
        cupMenuState->new_cup.rem = stateInfo->num_teams;
        cupMenuState->new_cup.pointer = 0;
        memset(&cupMenuState->new_cup.scroll, 0, sizeof(cupMenuState->new_cup.scroll));
    } else if (cupMenuState->initial.pointer == (1 + menu_offset)) {
        cupMenuState->screen = CUP_MENU_SCREEN_LOAD_CUP;
        cupMenuState->load_save.rem = 5;
        cupMenuState->load_save.pointer = 0;
        scan_save_slots(cupMenuState, stateInfo->num_teams);
    }
}

static MenuStage update_screen_initial(
    CupMenuState* cupMenuState, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer
)
{
    if (pointer && pointer->active) {
        if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            return MENU_STAGE_FRONT;
        }
        for (int i = 0; i < cupMenuState->initial.rem; i++) {
            UiButtonResult res = ui_button_interact(cup_initial_btn_rect(i), pointer, 1);
            if (res.hovered && pointer->moved) {
                cupMenuState->initial.pointer = i;
            }
            if (res.clicked) {
                cupMenuState->initial.pointer = i;
                activate_initial_item(cupMenuState, stateInfo);
                return MENU_STAGE_CUP;
            }
        }
    }

    if (keyStates->released[0][KEY_1]) {
        return MENU_STAGE_FRONT;
    } else if (keyStates->released[0][KEY_2]) {
        activate_initial_item(cupMenuState, stateInfo);
    } else if (keyStates->released[0][KEY_DOWN]) {
        cupMenuState->initial.pointer = (cupMenuState->initial.pointer + 1) % cupMenuState->initial.rem;
    } else if (keyStates->released[0][KEY_UP]) {
        cupMenuState->initial.pointer =
            (cupMenuState->initial.pointer - 1 + cupMenuState->initial.rem) % cupMenuState->initial.rem;
    }
    return MENU_STAGE_CUP;
}

static MenuStage
update_screen_ongoing(CupMenuState* cupMenuState, StateInfo* stateInfo, CupMenuOutput* output, unsigned int* rng_seed)
{
    if (stateInfo->cup == NULL) {
        cupMenuState->screen = CUP_MENU_SCREEN_INITIAL;
        cupMenuState->initial.pointer = 0;
        cupMenuState->initial.rem = 2;
        return MENU_STAGE_CUP;
    }

    CupOngoingItem items[CUP_ONGOING_ITEM_COUNT];
    const int count = cup_ongoing_items(stateInfo->cup, items);
    const int pointer = cupMenuState->ongoing.pointer;
    if (pointer < 0 || pointer >= count) return MENU_STAGE_CUP;

    switch (items[pointer]) {
    case CUP_ONGOING_NEXT_DAY: {
        int user_match_index = -1;
        int match_indices[CUP_MAX_DAY_MATCHES];
        int match_count = 0;
        cup_get_matches_for_day(
            stateInfo->cup, stateInfo->cup->current_day, match_indices, CUP_MAX_DAY_MATCHES, &match_count
        );
        for (int i = 0; i < match_count; i++) {
            const CupMatch* match = &stateInfo->cup->matches[match_indices[i]];
            if (match->team_a_id == stateInfo->cup->user_team_id || match->team_b_id == stateInfo->cup->user_team_id) {
                user_match_index = match_indices[i];
                break;
            }
        }

        if (user_match_index != -1) {
            const CupMatch* match = &stateInfo->cup->matches[user_match_index];
            const int user_is_team_a = (match->team_a_id == stateInfo->cup->user_team_id);
            output->team1 = match->team_a_id;
            output->team2 = match->team_b_id;
            output->team1_control = user_is_team_a ? CONTROL_PLAYER_1 : CONTROL_AI;
            output->team2_control = user_is_team_a ? CONTROL_AI : CONTROL_PLAYER_1;
            output->innings = stateInfo->cup->innings_per_period;
            stateInfo->currently_played_cup_match_index = user_match_index;
            return MENU_STAGE_BATTING_ORDER_1;
        }
        // The user's team rests today (or is out): the day plays itself.
        cup_finish_day(stateInfo->cup, stateInfo->team_data, stateInfo->num_teams, rng_seed);
        if (cup_is_finished(stateInfo->cup)) {
            open_cup_ongoing_menu(cupMenuState, stateInfo->cup);
        }
        break;
    }
    case CUP_ONGOING_SCHEDULE:
        cupMenuState->screen = CUP_MENU_SCREEN_VIEW_SCHEDULE;
        break;
    case CUP_ONGOING_BRACKET:
        cupMenuState->screen = CUP_MENU_SCREEN_VIEW_TREE;
        break;
    case CUP_ONGOING_SAVE:
        cupMenuState->screen = CUP_MENU_SCREEN_SAVE_CUP;
        cupMenuState->load_save.pointer = 0;
        cupMenuState->load_save.rem = 5;
        cupMenuState->load_save.save_failed = 0;
        scan_save_slots(cupMenuState, stateInfo->num_teams);
        break;
    case CUP_ONGOING_MAIN_MENU:
    case CUP_ONGOING_ITEM_COUNT:
        return MENU_STAGE_FRONT;
    }
    return MENU_STAGE_CUP;
}

static void confirm_new_cup_step(CupMenuState* cupMenuState, StateInfo* stateInfo, unsigned int* rng_seed)
{
    if (cupMenuState->new_cup.new_cup_stage == NEW_CUP_STAGE_TEAM_SELECTION) {
        cupMenuState->new_cup.new_cup_stage = NEW_CUP_STAGE_WINS_TO_ADVANCE;
        cupMenuState->new_cup.team_selection = cupMenuState->new_cup.pointer;
        cupMenuState->new_cup.pointer = 0;
        cupMenuState->new_cup.rem = 3;
    } else if (cupMenuState->new_cup.new_cup_stage == NEW_CUP_STAGE_WINS_TO_ADVANCE) {
        cupMenuState->new_cup.wins_to_advance = cupMenuState->new_cup.pointer + 1;
        cupMenuState->new_cup.new_cup_stage = NEW_CUP_STAGE_INNINGS;
        cupMenuState->new_cup.pointer = 0;
        cupMenuState->new_cup.rem = 3;
    } else if (cupMenuState->new_cup.new_cup_stage == NEW_CUP_STAGE_INNINGS) {
        int innings_per_period;
        if (cupMenuState->new_cup.pointer == 0)
            innings_per_period = 2;
        else if (cupMenuState->new_cup.pointer == 1)
            innings_per_period = 4;
        else
            innings_per_period = 8;

        TeamID* initial_team_ids = (TeamID*)malloc(sizeof(TeamID) * (size_t)stateInfo->num_teams);
        if (initial_team_ids == NULL) {
            perror("Failed to allocate initial_team_ids");
            return;
        }
        for (int i = 0; i < stateInfo->num_teams; ++i) {
            initial_team_ids[i] = i;
        }

        cup_shuffle_teams(initial_team_ids, stateInfo->num_teams, rng_split(rng_seed));

        Cup* new_cup = cup_create(
            stateInfo->num_teams, cupMenuState->new_cup.wins_to_advance, cupMenuState->new_cup.team_selection,
            innings_per_period, initial_team_ids
        );

        free(initial_team_ids);

        if (new_cup == NULL) {
            fprintf(stderr, "Error: Failed to create new cup.\n");
            return;
        }

        if (stateInfo->cup != NULL) {
            cup_destroy(stateInfo->cup);
        }
        stateInfo->cup = new_cup;

        open_cup_ongoing_menu(cupMenuState, stateInfo->cup);
    }
}

static void step_back_new_cup(CupMenuState* cupMenuState, const StateInfo* stateInfo)
{
    if (cupMenuState->new_cup.new_cup_stage == NEW_CUP_STAGE_TEAM_SELECTION) {
        cupMenuState->screen = CUP_MENU_SCREEN_INITIAL;
        cupMenuState->initial.pointer = 0;
        cupMenuState->initial.rem = (stateInfo->cup != NULL) ? 3 : 2;
    } else if (cupMenuState->new_cup.new_cup_stage == NEW_CUP_STAGE_WINS_TO_ADVANCE) {
        cupMenuState->new_cup.new_cup_stage = NEW_CUP_STAGE_TEAM_SELECTION;
        cupMenuState->new_cup.pointer = cupMenuState->new_cup.team_selection;
        cupMenuState->new_cup.rem = stateInfo->num_teams;
        memset(&cupMenuState->new_cup.scroll, 0, sizeof(cupMenuState->new_cup.scroll));
    } else if (cupMenuState->new_cup.new_cup_stage == NEW_CUP_STAGE_INNINGS) {
        cupMenuState->new_cup.new_cup_stage = NEW_CUP_STAGE_WINS_TO_ADVANCE;
        cupMenuState->new_cup.pointer =
            (cupMenuState->new_cup.wins_to_advance >= 1 && cupMenuState->new_cup.wins_to_advance <= 3)
                ? (cupMenuState->new_cup.wins_to_advance - 1)
                : 0;
        cupMenuState->new_cup.rem = 3;
    }
}

static MenuStage update_screen_new_cup(
    CupMenuState* cupMenuState, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer,
    unsigned int* rng_seed
)
{
    if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
        step_back_new_cup(cupMenuState, stateInfo);
        return MENU_STAGE_CUP;
    }

    if (cupMenuState->new_cup.new_cup_stage == NEW_CUP_STAGE_TEAM_SELECTION) {
        UiScrollListSpec spec = cup_new_team_list_spec(stateInfo->num_teams);
        UiScrollListResult list_res = ui_scroll_list_update(&cupMenuState->new_cup.scroll, &spec, pointer);
        if (list_res.hovered_index >= 0) {
            cupMenuState->new_cup.pointer = list_res.hovered_index;
        }
        if (list_res.clicked_index >= 0) {
            cupMenuState->new_cup.pointer = list_res.clicked_index;
            confirm_new_cup_step(cupMenuState, stateInfo, rng_seed);
            return MENU_STAGE_CUP;
        }
    } else if (pointer && pointer->active) {
        for (int i = 0; i < 3; i++) {
            UiButtonResult res = ui_button_interact(cup_new_option_btn_rect(i), pointer, 1);
            if (res.hovered && pointer->moved) {
                cupMenuState->new_cup.pointer = i;
            }
            if (res.clicked) {
                cupMenuState->new_cup.pointer = i;
                confirm_new_cup_step(cupMenuState, stateInfo, rng_seed);
                return MENU_STAGE_CUP;
            }
        }
    }

    if (keyStates->released[0][KEY_1]) {
        step_back_new_cup(cupMenuState, stateInfo);
    } else if (keyStates->released[0][KEY_2]) {
        confirm_new_cup_step(cupMenuState, stateInfo, rng_seed);
    } else if (keyStates->released[0][KEY_DOWN]) {
        cupMenuState->new_cup.pointer = (cupMenuState->new_cup.pointer + 1) % cupMenuState->new_cup.rem;
        if (cupMenuState->new_cup.new_cup_stage == NEW_CUP_STAGE_TEAM_SELECTION) {
            UiScrollListSpec spec = cup_new_team_list_spec(stateInfo->num_teams);
            ui_scroll_list_ensure_visible(&cupMenuState->new_cup.scroll, &spec, cupMenuState->new_cup.pointer);
        }
    } else if (keyStates->released[0][KEY_UP]) {
        cupMenuState->new_cup.pointer =
            (cupMenuState->new_cup.pointer - 1 + cupMenuState->new_cup.rem) % cupMenuState->new_cup.rem;
        if (cupMenuState->new_cup.new_cup_stage == NEW_CUP_STAGE_TEAM_SELECTION) {
            UiScrollListSpec spec = cup_new_team_list_spec(stateInfo->num_teams);
            ui_scroll_list_ensure_visible(&cupMenuState->new_cup.scroll, &spec, cupMenuState->new_cup.pointer);
        }
    }
    return MENU_STAGE_CUP;
}

static MenuStage update_screen_load_cup(
    CupMenuState* cupMenuState, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer
)
{
    if (pointer && pointer->active) {
        if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            cupMenuState->screen = CUP_MENU_SCREEN_INITIAL;
            cupMenuState->initial.rem = (stateInfo->cup != NULL) ? 3 : 2;
            cupMenuState->initial.pointer = (stateInfo->cup != NULL) ? 2 : 1;
            return MENU_STAGE_CUP;
        }
        for (int i = 0; i < 5; i++) {
            UiButtonResult res = ui_button_interact(cup_slot_card_rect(i), pointer, 1);
            if (res.hovered && pointer->moved) {
                cupMenuState->load_save.pointer = i;
            }
            if (res.clicked) {
                cupMenuState->load_save.pointer = i;
                if (load_cup(stateInfo, i)) {
                    open_cup_ongoing_menu(cupMenuState, stateInfo->cup);
                }
                return MENU_STAGE_CUP;
            }
        }
    }

    if (keyStates->released[0][KEY_1]) {
        cupMenuState->screen = CUP_MENU_SCREEN_INITIAL;
        cupMenuState->initial.rem = (stateInfo->cup != NULL) ? 3 : 2;
        cupMenuState->initial.pointer = (stateInfo->cup != NULL) ? 2 : 1;
    } else if (keyStates->released[0][KEY_2]) {
        if (load_cup(stateInfo, cupMenuState->load_save.pointer)) {
            open_cup_ongoing_menu(cupMenuState, stateInfo->cup);
        }
    } else if (keyStates->released[0][KEY_DOWN]) {
        cupMenuState->load_save.pointer = (cupMenuState->load_save.pointer + 1) % cupMenuState->load_save.rem;
    } else if (keyStates->released[0][KEY_UP]) {
        cupMenuState->load_save.pointer =
            (cupMenuState->load_save.pointer - 1 + cupMenuState->load_save.rem) % cupMenuState->load_save.rem;
    }
    return MENU_STAGE_CUP;
}

static MenuStage update_screen_save_cup(
    CupMenuState* cupMenuState, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer
)
{
    if (pointer && pointer->active) {
        if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
            show_cup_ongoing_menu(cupMenuState, stateInfo->cup, CUP_ONGOING_SAVE);
            cupMenuState->load_save.save_failed = 0;
            return MENU_STAGE_CUP;
        }
        for (int i = 0; i < 5; i++) {
            UiButtonResult res = ui_button_interact(cup_slot_card_rect(i), pointer, 1);
            if (res.hovered && pointer->moved) {
                cupMenuState->load_save.pointer = i;
                cupMenuState->load_save.save_failed = 0;
            }
            if (res.clicked) {
                cupMenuState->load_save.pointer = i;
                cupMenuState->load_save.save_failed = !save_cup(stateInfo, i);
                scan_save_slots(cupMenuState, stateInfo->num_teams);
                return MENU_STAGE_CUP;
            }
        }
    }

    if (keyStates->released[0][KEY_1]) {
        show_cup_ongoing_menu(cupMenuState, stateInfo->cup, CUP_ONGOING_SAVE);
        cupMenuState->load_save.save_failed = 0;
    } else if (keyStates->released[0][KEY_2]) {
        cupMenuState->load_save.save_failed = !save_cup(stateInfo, cupMenuState->load_save.pointer);
        scan_save_slots(cupMenuState, stateInfo->num_teams);
    } else if (keyStates->released[0][KEY_DOWN]) {
        cupMenuState->load_save.pointer = (cupMenuState->load_save.pointer + 1) % cupMenuState->load_save.rem;
        cupMenuState->load_save.save_failed = 0;
    } else if (keyStates->released[0][KEY_UP]) {
        cupMenuState->load_save.pointer =
            (cupMenuState->load_save.pointer - 1 + cupMenuState->load_save.rem) % cupMenuState->load_save.rem;
        cupMenuState->load_save.save_failed = 0;
    }
    return MENU_STAGE_CUP;
}

static MenuStage update_screen_view(CupMenuState* cupMenuState, const KeyStates* keyStates, const PointerState* pointer)
{
    if (keyStates->released[0][KEY_2] || keyStates->released[0][KEY_1] ||
        ui_button_interact(ui_back_button_rect(), pointer, 1).clicked ||
        ui_button_interact(cup_view_continue_rect(), pointer, 1).clicked) {
        cupMenuState->screen = CUP_MENU_SCREEN_ONGOING;
    }
    return MENU_STAGE_CUP;
}

// =============================================================================
// Screen-specific Draw Functions
// =============================================================================

static void draw_screen_initial(
    const CupInitialState* initialState, const Cup* cup, const PointerState* pointer, ResourceManager* rm
)
{
    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = VIRTUAL_HEIGHT * 0.1f;
    const float title_fontsize = 110.0f;
    const float menu_fontsize = 44.0f;

    float img_height = VIRTUAL_HEIGHT * 0.8f;
    float y_pos = VIRTUAL_HEIGHT - img_height - (VIRTUAL_HEIGHT * 0.10f);
    float batter_img_width = img_height * 0.5f;
    float batter_x = VIRTUAL_WIDTH * 0.1f;
    draw_texture_2d(
        resource_manager_get_texture(rm, "data/textures/batter.png"), batter_x, y_pos, batter_img_width, img_height
    );

    float catcher_img_width = img_height * 0.8f;
    float catcher_x = VIRTUAL_WIDTH * 1.05f - catcher_img_width;
    draw_texture_2d(
        resource_manager_get_texture(rm, "data/textures/catcher.png"), catcher_x, y_pos, catcher_img_width, img_height
    );

    ui_draw_back_button(pointer);
    draw_text_2d(i18n_get(STR_MENU_CUP), center_x, title_y, title_fontsize, TEXT_ALIGN_CENTER);

    const char* items[3];
    int item_count = 0;
    if (cup != NULL) {
        items[item_count++] = i18n_get(STR_CUP_RESUME);
    }
    items[item_count++] = i18n_get(STR_CUP_NEW);
    items[item_count++] = i18n_get(STR_CUP_LOAD);

    for (int i = 0; i < item_count; i++) {
        UiButtonStyle style = (initialState->pointer == i) ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(cup_initial_btn_rect(i), items[i], menu_fontsize, style, initialState->pointer == i, 1, pointer);
    }

    draw_menu_key_hint_2d(VIRTUAL_HEIGHT * 0.93f);
}

static void draw_screen_ongoing(
    const CupOngoingState* ongoingState, const Cup* cup, const TeamData* team_data, int num_teams,
    const PointerState* pointer
)
{
    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = 82.0f;
    const float title_fontsize = 74.0f;
    const float menu_fontsize = 40.0f;

    ui_draw_back_button(pointer);
    draw_text_2d(i18n_get(STR_CUP_MENU_TITLE), center_x, title_y, title_fontsize, TEXT_ALIGN_CENTER);

    if (cup == NULL) {
        draw_text_2d(i18n_get(STR_CUP_NO_CUP), center_x, VIRTUAL_HEIGHT * 0.5f, 40.0f, TEXT_ALIGN_CENTER);
        draw_continue_key_hint_2d(VIRTUAL_HEIGHT * 0.93f);
        return;
    }

    CupOngoingItem item_ids[CUP_ONGOING_ITEM_COUNT];
    const int item_count = cup_ongoing_items(cup, item_ids);

    for (int i = 0; i < item_count; i++) {
        UiButtonStyle style = (ongoingState->pointer == i) ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(
            cup_ongoing_btn_rect(i), i18n_get(cup_ongoing_item_label(item_ids[i])), menu_fontsize, style,
            ongoingState->pointer == i, 1, pointer
        );
    }

    if (cup_is_finished(cup)) {
        TeamID champ_id = cup->matches[0].winner_id;
        if (team_data != NULL && champ_id >= 0 && champ_id < num_teams) {
            char buffer[128];
            snprintf(buffer, sizeof(buffer), i18n_get(STR_CUP_WON_FMT), team_data[champ_id].name);
            draw_text_2d(buffer, center_x, 650.0f, 44.0f, TEXT_ALIGN_CENTER);
        }
    }

    draw_menu_key_hint_2d(VIRTUAL_HEIGHT * 0.93f);
}

static void draw_screen_new_cup(
    const CupNewState* newCupState, const TeamData* team_data, int num_teams, const PointerState* pointer,
    const RenderState* rs
)
{
    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = 84.0f;
    const float title_fontsize = 62.0f;

    ui_draw_back_button(pointer);

    if (newCupState->new_cup_stage == NEW_CUP_STAGE_TEAM_SELECTION) {
        draw_text_2d(i18n_get(STR_CUP_SELECT_TEAM), center_x, title_y, title_fontsize, TEXT_ALIGN_CENTER);

        UiScrollListSpec spec = cup_new_team_list_spec(num_teams);
        float content_h = ui_scroll_list_content_height(&spec);

        ui_draw_panel((UiRect){spec.viewport.x - 14.0f, spec.viewport.y - 14.0f, spec.viewport.w + 28.0f,
                               spec.viewport.h + 28.0f});

        render_set_scissor_2d(rs, spec.viewport.x, spec.viewport.y, spec.viewport.w, spec.viewport.h);
        for (int i = 0; i < num_teams; i++) {
            UiRect row = ui_scroll_list_row_rect(&spec, &newCupState->scroll, i);
            if (row.y + row.h < spec.viewport.y || row.y > spec.viewport.y + spec.viewport.h) {
                continue;
            }
            UiButtonResult st = ui_button_interact(row, pointer, 1);
            int light = ui_draw_row_bg(row, newCupState->pointer == i, 0, st.hovered, st.pressed, 0);
            float tr = light ? 0.95f : 0.0f;
            float tg = light ? 0.99f : 0.0f;
            float tb = light ? 0.86f : 0.0f;

            const float bars_w = 196.0f;
            const char* name = team_data[i].name;
            unsigned int len = (unsigned int)strlen(name);
            float fitted = font_atlas_fit_size(get_font_atlas(), name, len, row.w - bars_w - 44.0f, 36.0f, 18.0f);
            print_text_2d_rgba(name, len, row.x + 24.0f, row.y + (row.h - fitted) * 0.5f, fitted, tr, tg, tb, 1.0f);

            float avg_speed = 0.0f;
            float avg_power = 0.0f;
            cup_team_stat_averages(&team_data[i], &avg_speed, &avg_power);
            float bx = row.x + row.w - bars_w - 14.0f;
            ui_draw_rating_bar(bx, row.y + 15.0f, 88.0f, 13.0f, avg_speed, 5.0f, 0);
            ui_draw_rating_bar(bx + 100.0f, row.y + 15.0f, 88.0f, 13.0f, avg_power, 5.0f, 1);

            char mini[24];
            snprintf(mini, sizeof(mini), "%.1f", avg_speed);
            print_text_2d_rgba(mini, (unsigned int)strlen(mini), bx + 26.0f, row.y + 34.0f, 19.0f, tr, tg, tb, 0.85f);
            snprintf(mini, sizeof(mini), "%.1f", avg_power);
            print_text_2d_rgba(mini, (unsigned int)strlen(mini), bx + 126.0f, row.y + 34.0f, 19.0f, tr, tg, tb, 0.85f);
        }
        render_clear_scissor_2d();

        ui_draw_scrollbar(spec.viewport, content_h, spec.scrollbar_w, &newCupState->scroll, pointer);

        if (newCupState->pointer >= 0 && newCupState->pointer < num_teams) {
            ui_draw_team_scout_card(cup_new_scout_card_rect(), &team_data[newCupState->pointer]);
        }
    } else if (newCupState->new_cup_stage == NEW_CUP_STAGE_WINS_TO_ADVANCE) {
        draw_text_2d(i18n_get(STR_CUP_WINS_TO_ADVANCE), center_x, title_y, title_fontsize, TEXT_ALIGN_CENTER);
        const char* opts[3] = {i18n_get(STR_NUM_ONE), i18n_get(STR_NUM_TWO), i18n_get(STR_NUM_THREE)};
        for (int i = 0; i < 3; i++) {
            ui_draw_button(
                cup_new_option_btn_rect(i), opts[i], 42.0f, UI_BTN_NORMAL, newCupState->pointer == i, 1, pointer
            );
        }
    } else if (newCupState->new_cup_stage == NEW_CUP_STAGE_INNINGS) {
        draw_text_2d(i18n_get(STR_INNINGS_PER_PERIOD), center_x, title_y, title_fontsize, TEXT_ALIGN_CENTER);
        const char* opts[3] = {"1", "2", "4"};
        for (int i = 0; i < 3; i++) {
            ui_draw_button(
                cup_new_option_btn_rect(i), opts[i], 42.0f, UI_BTN_NORMAL, newCupState->pointer == i, 1, pointer
            );
        }
    }

    draw_menu_key_hint_2d(VIRTUAL_HEIGHT * 0.93f);
}

static int cup_match_slot_indices(int match_index, int* out_slot_a, int* out_slot_b)
{
    if (match_index == 0) {
        *out_slot_a = 12;
        *out_slot_b = 13;
        return 1;
    }
    if (match_index >= 1 && match_index <= 2) {
        *out_slot_a = 8 + (match_index - 1) * 2;
        *out_slot_b = 9 + (match_index - 1) * 2;
        return 1;
    }
    if (match_index >= 3 && match_index <= 6) {
        *out_slot_a = (match_index - 3) * 2;
        *out_slot_b = (match_index - 3) * 2 + 1;
        return 1;
    }
    return 0;
}

static void draw_screen_view_tree(
    const CupViewTreeState* viewTreeState, const Cup* cup, const TeamData* team_data, int num_teams,
    const PointerState* pointer, ResourceManager* rm
)
{
    const float center_x = VIRTUAL_WIDTH * 0.5f;
    const float text_size = 24.0f;
    const float slot_width = VIRTUAL_WIDTH * 0.22f;
    const float slot_height = VIRTUAL_HEIGHT * 0.12f;
    const float slot_name_max_width = slot_width * 0.65f;
    const RenderTexture slot_texture = resource_manager_get_texture(rm, "data/textures/cup_tree_slot.png");

    ui_draw_back_button(pointer);
    draw_text_2d(i18n_get(STR_CUP_TREE_TITLE), center_x, VIRTUAL_HEIGHT * 0.035f, 52.0f, TEXT_ALIGN_CENTER);

    if (cup == NULL) {
        draw_text_2d(i18n_get(STR_CUP_NO_CUP), center_x, VIRTUAL_HEIGHT * 0.5f, 40.0f, TEXT_ALIGN_CENTER);
        ui_draw_button(cup_view_continue_rect(), i18n_get(STR_CONTINUE), 34.0f, UI_BTN_PRIMARY, 1, 1, pointer);
        return;
    }

    // 8-team tournament bracket: 14 slots (0-7 QF, 8-11 SF, 12-13 Final)
    // Match indices follow binary heap ordering (0 Final, 1-2 SF, 3-6 QF).
    int num_slots_to_draw = cup->num_matches * 2;
    if (num_slots_to_draw > SLOT_COUNT) num_slots_to_draw = SLOT_COUNT;

    int slot_is_user[SLOT_COUNT] = {0};
    for (int i = 0; i < cup->num_matches; i++) {
        int slot_a_idx = -1, slot_b_idx = -1;
        if (!cup_match_slot_indices(i, &slot_a_idx, &slot_b_idx)) continue;
        if (cup->matches[i].team_a_id == cup->user_team_id && cup->user_team_id >= 0) {
            slot_is_user[slot_a_idx] = 1;
        }
        if (cup->matches[i].team_b_id == cup->user_team_id && cup->user_team_id >= 0) {
            slot_is_user[slot_b_idx] = 1;
        }
    }

    for (int i = 0; i < num_slots_to_draw; i++) {
        float x = (viewTreeState->tree_coordinates[i].x + 1.0f) / 2.0f * VIRTUAL_WIDTH - (slot_width / 2.0f);
        float y = (1.0f - viewTreeState->tree_coordinates[i].y) / 2.0f * VIRTUAL_HEIGHT - (slot_height / 2.0f);
        draw_texture_2d(slot_texture, x, y, slot_width, slot_height);
        if (slot_is_user[i]) {
            // Warm sunlit tint tucked cleanly inside the rounded black pill of cup_tree_slot.png.
            render_draw_rect_2d(
                x + slot_width * 0.045f, y + slot_height * 0.33f, slot_width * 0.91f, slot_height * 0.34f, 1.0f, 0.94f,
                0.45f, 0.72f
            );
        }
    }

    for (int i = 0; i < cup->num_matches; i++) {
        const CupMatch* match = &cup->matches[i];
        int slot_a_idx = -1, slot_b_idx = -1;
        if (!cup_match_slot_indices(i, &slot_a_idx, &slot_b_idx)) continue;

        if (match->team_a_id >= 0 && match->team_a_id < num_teams) {
            float text_center_x = (viewTreeState->tree_coordinates[slot_a_idx].x + 1.0f) / 2.0f * VIRTUAL_WIDTH;
            float text_center_y = (1.0f - viewTreeState->tree_coordinates[slot_a_idx].y) / 2.0f * VIRTUAL_HEIGHT;
            float team_name_x = text_center_x - slot_width * 0.12f;
            float text_y = text_center_y - text_size * 0.5f;
            draw_text_2d_fit(
                team_data[match->team_a_id].name, team_name_x, text_y, slot_name_max_width, text_size, TEXT_ALIGN_CENTER
            );
            char wins_str[16];
            snprintf(wins_str, sizeof(wins_str), "%d", match->wins_a);
            float wins_x = text_center_x + slot_width * 0.35f;
            draw_text_2d(wins_str, wins_x, text_y, text_size, TEXT_ALIGN_LEFT);
        }
        if (match->team_b_id >= 0 && match->team_b_id < num_teams) {
            float text_center_x = (viewTreeState->tree_coordinates[slot_b_idx].x + 1.0f) / 2.0f * VIRTUAL_WIDTH;
            float text_center_y = (1.0f - viewTreeState->tree_coordinates[slot_b_idx].y) / 2.0f * VIRTUAL_HEIGHT;
            float team_name_x = text_center_x - slot_width * 0.12f;
            float text_y = text_center_y - text_size * 0.5f;
            draw_text_2d_fit(
                team_data[match->team_b_id].name, team_name_x, text_y, slot_name_max_width, text_size, TEXT_ALIGN_CENTER
            );
            char wins_str[16];
            snprintf(wins_str, sizeof(wins_str), "%d", match->wins_b);
            float wins_x = text_center_x + slot_width * 0.35f;
            draw_text_2d(wins_str, wins_x, text_y, text_size, TEXT_ALIGN_LEFT);
        }
    }

    // Champion banner in the open lower-center area below the semi-final slots once the final is decided.
    TeamID champ_id = cup->matches[0].winner_id;
    if (champ_id >= 0 && champ_id < num_teams) {
        const float banner_w = 560.0f;
        const float banner_h = 80.0f;
        const float banner_x = center_x - banner_w * 0.5f;
        const float banner_y = VIRTUAL_HEIGHT * 0.74f;
        render_draw_rect_2d(
            banner_x - 3.0f, banner_y - 3.0f, banner_w + 6.0f, banner_h + 6.0f, 0.0f, 0.0f, 0.0f, 0.85f
        );
        render_draw_rect_2d(banner_x, banner_y, banner_w, banner_h, 0.96f, 0.94f, 0.56f, 0.95f);

        char champ_buf[128];
        snprintf(champ_buf, sizeof(champ_buf), i18n_get(STR_CUP_CHAMPION_BANNER_FMT), team_data[champ_id].name);
        draw_text_2d_fit(champ_buf, center_x, banner_y + 18.0f, banner_w - 40.0f, 40.0f, TEXT_ALIGN_CENTER);
    }

    // Subtle legend swatch matching the highlighted pill interior.
    if (cup->user_team_id >= 0 && cup->user_team_id < num_teams) {
        const float swatch_x = 56.0f;
        const float swatch_y = 922.0f;
        render_draw_rect_2d(swatch_x - 2.0f, swatch_y - 2.0f, 26.0f, 22.0f, 0.0f, 0.0f, 0.0f, 0.85f);
        render_draw_rect_2d(swatch_x, swatch_y, 22.0f, 18.0f, 0.92f, 0.94f, 0.42f, 1.0f);
        draw_text_2d(i18n_get(STR_CUP_YOUR_TEAM_TAG), swatch_x + 34.0f, 918.0f, 24.0f, TEXT_ALIGN_LEFT);
    }

    ui_draw_button(cup_view_continue_rect(), i18n_get(STR_CONTINUE), 34.0f, UI_BTN_PRIMARY, 1, 1, pointer);
}

static void
draw_screen_view_schedule(const Cup* cup, const TeamData* team_data, int num_teams, const PointerState* pointer)
{
    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = 86.0f;
    const float list_start_y = 320.0f;
    const float list_spacing = 104.0f;
    const float title_fontsize = 60.0f;
    const float text_fontsize = 38.0f;
    const float team_name_offset = VIRTUAL_WIDTH * 0.2f;

    ui_draw_back_button(pointer);
    draw_text_2d(i18n_get(STR_CUP_SCHEDULE), center_x, title_y, title_fontsize, TEXT_ALIGN_CENTER);

    if (cup == NULL) {
        draw_text_2d(i18n_get(STR_CUP_NO_CUP), center_x, VIRTUAL_HEIGHT / 2.0f, 40.0f, TEXT_ALIGN_CENTER);
        ui_draw_button(cup_view_continue_rect(), i18n_get(STR_CONTINUE), 34.0f, UI_BTN_PRIMARY, 1, 1, pointer);
        return;
    }

    if (cup_is_finished(cup)) {
        draw_text_2d(i18n_get(STR_CUP_FINISHED), center_x, VIRTUAL_HEIGHT / 2.0f, 40.0f, TEXT_ALIGN_CENTER);
        ui_draw_button(cup_view_continue_rect(), i18n_get(STR_CONTINUE), 34.0f, UI_BTN_PRIMARY, 1, 1, pointer);
        return;
    }

    char day_text[48];
    snprintf(day_text, sizeof(day_text), i18n_get(STR_CUP_DAY_FMT), cup->current_day + 1);
    draw_text_2d(day_text, center_x, title_y + 94.0f, 34.0f, TEXT_ALIGN_CENTER);

    ui_draw_panel((UiRect){240.0f, 270.0f, 1440.0f, 520.0f});

    int match_indices[CUP_MAX_DAY_MATCHES];
    int count = 0;
    cup_get_matches_for_day(cup, cup->current_day, match_indices, CUP_MAX_DAY_MATCHES, &count);

    for (int i = 0; i < count; i++) {
        const CupMatch* match = &cup->matches[match_indices[i]];
        if (team_data != NULL && match->team_a_id >= 0 && match->team_a_id < num_teams && match->team_b_id >= 0 &&
            match->team_b_id < num_teams) {
            float current_y = list_start_y + (float)i * list_spacing;
            draw_text_2d_fit(
                team_data[match->team_a_id].name, center_x - team_name_offset, current_y, VIRTUAL_WIDTH * 0.34f,
                text_fontsize, TEXT_ALIGN_CENTER
            );
            draw_text_2d("-", center_x, current_y, text_fontsize, TEXT_ALIGN_CENTER);
            draw_text_2d_fit(
                team_data[match->team_b_id].name, center_x + team_name_offset, current_y, VIRTUAL_WIDTH * 0.34f,
                text_fontsize, TEXT_ALIGN_CENTER
            );
        }
    }

    ui_draw_button(cup_view_continue_rect(), i18n_get(STR_CONTINUE), 34.0f, UI_BTN_PRIMARY, 1, 1, pointer);
}

static void draw_screen_load_or_save_cup(
    const CupLoadSaveState* loadSaveState, CupMenuScreen screen, const CupMenuState* cupMenuState,
    const TeamData* team_data, int num_teams, const PointerState* pointer
)
{
    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = 74.0f;
    const float title_fontsize = 68.0f;
    const float main_fontsize = 38.0f;
    const float detail_fontsize = 26.0f;

    ui_draw_back_button(pointer);
    draw_text_2d(
        (screen == CUP_MENU_SCREEN_LOAD_CUP) ? i18n_get(STR_CUP_LOAD_TITLE) : i18n_get(STR_CUP_SAVE_TITLE), center_x,
        title_y, title_fontsize, TEXT_ALIGN_CENTER
    );

    for (int i = 0; i < 5; i++) {
        UiRect card = cup_slot_card_rect(i);
        UiButtonResult st = ui_button_interact(card, pointer, 1);
        int light = ui_draw_row_bg(card, loadSaveState->pointer == i, 0, st.hovered, st.pressed, 0);
        float tr = light ? 0.95f : 0.0f;
        float tg = light ? 0.99f : 0.0f;
        float tb = light ? 0.86f : 0.0f;

        const SaveSlotInfo* slot_info = &cupMenuState->save_slots[i];

        if (slot_info->exists && team_data != NULL && slot_info->user_team_id >= 0 &&
            slot_info->user_team_id < num_teams) {
            const char* team_name = team_data[slot_info->user_team_id].name;
            unsigned int nlen = (unsigned int)strlen(team_name);
            float nf = font_atlas_fit_size(get_font_atlas(), team_name, nlen, card.w - 80.0f, main_fontsize, 20.0f);
            float nw = get_text_width_2d(team_name, nlen, nf);
            print_text_2d_rgba(team_name, nlen, center_x - nw * 0.5f, card.y + 18.0f, nf, tr, tg, tb, 1.0f);

            char details[128];
            if (slot_info->is_finished) {
                snprintf(details, sizeof(details), i18n_get(STR_CUP_SLOT_FINISHED_FMT), slot_info->current_day + 1);
            } else if (slot_info->opponent_team_id >= 0 && slot_info->opponent_team_id < num_teams) {
                snprintf(
                    details, sizeof(details), i18n_get(STR_CUP_SLOT_NEXT_FMT), slot_info->current_day + 1,
                    team_data[slot_info->opponent_team_id].name
                );
            } else {
                snprintf(details, sizeof(details), i18n_get(STR_CUP_SLOT_IN_PROGRESS_FMT), slot_info->current_day + 1);
            }
            unsigned int dlen = (unsigned int)strlen(details);
            float df = font_atlas_fit_size(get_font_atlas(), details, dlen, card.w - 80.0f, detail_fontsize, 18.0f);
            float dw = get_text_width_2d(details, dlen, df);
            print_text_2d_rgba(details, dlen, center_x - dw * 0.5f, card.y + 66.0f, df, tr, tg, tb, 0.86f);
        } else {
            const char* empty_label = i18n_get(STR_CUP_EMPTY_SLOT);
            unsigned int elen = (unsigned int)strlen(empty_label);
            float ew = get_text_width_2d(empty_label, elen, main_fontsize);
            print_text_2d_rgba(
                empty_label, elen, center_x - ew * 0.5f, card.y + (card.h - main_fontsize) * 0.5f, main_fontsize, tr,
                tg, tb, 0.78f
            );
        }
    }

    if (screen == CUP_MENU_SCREEN_SAVE_CUP && loadSaveState->save_failed) {
        draw_text_2d_fit(
            i18n_get(STR_CUP_SAVE_FAILED), center_x, VIRTUAL_HEIGHT * 0.875f, VIRTUAL_WIDTH - 120.0f, 28.0f,
            TEXT_ALIGN_CENTER
        );
    }
    draw_menu_key_hint_2d(VIRTUAL_HEIGHT * 0.93f);
}

static void draw_screen_end_credits(
    const CreditsMenuState* creditsState, const Cup* cup, const TeamData* team_data, int num_teams,
    const PointerState* pointer, ResourceManager* rm
)
{
    const float center_x = VIRTUAL_WIDTH / 2.0f;
    const float title_y = VIRTUAL_HEIGHT * 0.08f;
    const float title_fontsize = 60.0f;
    const float text_fontsize = 30.0f;

    const float trophy_size = VIRTUAL_HEIGHT * 0.40f;
    const float trophy_x = center_x - trophy_size / 2.0f;
    const float trophy_y = VIRTUAL_HEIGHT * 0.18f;
    draw_texture_2d(
        resource_manager_get_texture(rm, "data/textures/menu_trophy.png"), trophy_x, trophy_y, trophy_size, trophy_size
    );

    draw_text_2d(i18n_get(STR_CUP_CHAMPION_TITLE), center_x, title_y, title_fontsize, TEXT_ALIGN_CENTER);

    if (cup != NULL && team_data != NULL && cup->matches[0].winner_id >= 0 && cup->matches[0].winner_id < num_teams) {
        char champ_buf[128];
        snprintf(champ_buf, sizeof(champ_buf), i18n_get(STR_CUP_WON_FMT), team_data[cup->matches[0].winner_id].name);
        draw_text_2d_fit(champ_buf, center_x, VIRTUAL_HEIGHT * 0.63f, VIRTUAL_WIDTH - 160.0f, 52.0f, TEXT_ALIGN_CENTER);
    }

    draw_text_2d(
        i18n_get(STR_CUP_CREDITS), creditsState->credits_scroll_x, VIRTUAL_HEIGHT * 0.78f, text_fontsize,
        TEXT_ALIGN_LEFT
    );
    ui_draw_button(cup_view_continue_rect(), i18n_get(STR_CONTINUE), 34.0f, UI_BTN_PRIMARY, 1, 1, pointer);
}

// =============================================================================
// Main Public Functions
// =============================================================================

static void scan_save_slots(CupMenuState* cupMenuState, int num_teams)
{
    for (int i = 0; i < 5; i++) {
        cupMenuState->save_slots[i].exists = 0;
        cupMenuState->save_slots[i].user_team_id = -1;
        cupMenuState->save_slots[i].opponent_team_id = -1;
        cupMenuState->save_slots[i].is_finished = 0;
        cupMenuState->save_slots[i].current_day = 0;

        char filename[PATH_MAX];
        if (platform_get_save_path(filename, sizeof(filename), i) != 0) {
            continue;
        }

        Cup* saved_cup = cup_load(filename);
        if (saved_cup != NULL && cup_team_ids_in_range(saved_cup, num_teams)) {
            cupMenuState->save_slots[i].exists = 1;
            cupMenuState->save_slots[i].user_team_id = saved_cup->user_team_id;
            cupMenuState->save_slots[i].current_day = saved_cup->current_day;

            if (cup_is_finished(saved_cup)) {
                cupMenuState->save_slots[i].is_finished = 1;
            } else {
                int user_match_index = cup_get_user_match_index(saved_cup);
                if (user_match_index != -1) {
                    const CupMatch* match = &saved_cup->matches[user_match_index];
                    TeamID opponent_id =
                        (match->team_a_id == saved_cup->user_team_id) ? match->team_b_id : match->team_a_id;
                    cupMenuState->save_slots[i].opponent_team_id = opponent_id;
                }
            }
        }
        if (saved_cup != NULL) {
            cup_destroy(saved_cup);
        }
    }
}

static int save_cup(StateInfo* stateInfo, int slot)
{
    if (stateInfo->cup == NULL) {
        printf("No cup in progress to save.\n");
        return 0;
    }

    if (platform_ensure_save_dir() != 0) {
        fprintf(stderr, "Error: Could not create save directory.\n");
        return 0;
    }

    char filename[PATH_MAX];
    if (platform_get_save_path(filename, sizeof(filename), slot) != 0) {
        fprintf(stderr, "Error: Could not get save path.\n");
        return 0;
    }

    if (cup_save(stateInfo->cup, filename) == 0) {
        platform_sync_saves();
        printf("Cup saved to slot %d (%s).\n", slot, filename);
        return 1;
    } else {
        printf("Failed to save cup to slot %d.\n", slot);
        return 0;
    }
}

static int load_cup(StateInfo* stateInfo, int slot)
{
    char filename[PATH_MAX];
    if (platform_get_save_path(filename, sizeof(filename), slot) != 0) {
        fprintf(stderr, "Error: Could not get save path.\n");
        return 0;
    }

    Cup* loaded_cup = cup_load(filename);
    if (loaded_cup != NULL && cup_team_ids_in_range(loaded_cup, stateInfo->num_teams)) {
        if (stateInfo->cup != NULL) {
            cup_destroy(stateInfo->cup);
        }
        stateInfo->cup = loaded_cup;
        printf("Cup loaded from slot %d (%s).\n", slot, filename);
        return 1;
    }

    if (loaded_cup != NULL) {
        cup_destroy(loaded_cup);
    }
    printf("Failed to load cup from slot %d, or slot is empty.\n", slot);
    return 0;
}

void init_cup_menu(CupMenuState* cupMenuState, const StateInfo* stateInfo)
{
    memset(&cupMenuState->initial, 0, sizeof(CupInitialState));
    memset(&cupMenuState->ongoing, 0, sizeof(CupOngoingState));
    memset(&cupMenuState->new_cup, 0, sizeof(CupNewState));
    memset(&cupMenuState->load_save, 0, sizeof(CupLoadSaveState));
    memset(&cupMenuState->credits_menu, 0, sizeof(CreditsMenuState));

    init_cup_view_tree_state(&cupMenuState->view_tree);

    cupMenuState->screen = CUP_MENU_SCREEN_INITIAL;
    cupMenuState->initial.pointer = 0;
    cupMenuState->initial.rem = (stateInfo->cup != NULL) ? 3 : 2;
}

MenuStage update_cup_menu(
    CupMenuState* cupMenuState, StateInfo* stateInfo, const KeyStates* keyStates, const PointerState* pointer,
    CupMenuOutput* output, unsigned int* rng_seed
)
{
    switch (cupMenuState->screen) {
    case CUP_MENU_SCREEN_INITIAL:
        return update_screen_initial(cupMenuState, stateInfo, keyStates, pointer);
    case CUP_MENU_SCREEN_ONGOING: {
        if (stateInfo->cup == NULL) {
            cupMenuState->screen = CUP_MENU_SCREEN_INITIAL;
            cupMenuState->initial.pointer = 0;
            cupMenuState->initial.rem = 2;
            return MENU_STAGE_CUP;
        }
        if (pointer && pointer->active) {
            if (ui_button_interact(ui_back_button_rect(), pointer, 1).clicked) {
                cupMenuState->screen = CUP_MENU_SCREEN_INITIAL;
                cupMenuState->initial.pointer = 0;
                cupMenuState->initial.rem = 3;
                return MENU_STAGE_CUP;
            }
            for (int i = 0; i < cupMenuState->ongoing.rem; i++) {
                UiButtonResult res = ui_button_interact(cup_ongoing_btn_rect(i), pointer, 1);
                if (res.hovered && pointer->moved) {
                    cupMenuState->ongoing.pointer = i;
                }
                if (res.clicked) {
                    cupMenuState->ongoing.pointer = i;
                    return update_screen_ongoing(cupMenuState, stateInfo, output, rng_seed);
                }
            }
        }
        if (keyStates->released[0][KEY_1]) {
            cupMenuState->screen = CUP_MENU_SCREEN_INITIAL;
            cupMenuState->initial.pointer = 0;
            cupMenuState->initial.rem = 3;
            return MENU_STAGE_CUP;
        } else if (keyStates->released[0][KEY_2]) {
            return update_screen_ongoing(cupMenuState, stateInfo, output, rng_seed);
        } else if (keyStates->released[0][KEY_DOWN]) {
            cupMenuState->ongoing.pointer = (cupMenuState->ongoing.pointer + 1) % cupMenuState->ongoing.rem;
        } else if (keyStates->released[0][KEY_UP]) {
            cupMenuState->ongoing.pointer =
                (cupMenuState->ongoing.pointer - 1 + cupMenuState->ongoing.rem) % cupMenuState->ongoing.rem;
        }
        return MENU_STAGE_CUP;
    }
    case CUP_MENU_SCREEN_NEW_CUP:
        return update_screen_new_cup(cupMenuState, stateInfo, keyStates, pointer, rng_seed);
    case CUP_MENU_SCREEN_LOAD_CUP:
        return update_screen_load_cup(cupMenuState, stateInfo, keyStates, pointer);
    case CUP_MENU_SCREEN_SAVE_CUP:
        return update_screen_save_cup(cupMenuState, stateInfo, keyStates, pointer);
    case CUP_MENU_SCREEN_VIEW_SCHEDULE:
    case CUP_MENU_SCREEN_VIEW_TREE:
        return update_screen_view(cupMenuState, keyStates, pointer);
    case CUP_MENU_SCREEN_END_CREDITS: {
        const float text_fontsize = 30.0f;
        const char* credits = i18n_get(STR_CUP_CREDITS);
        float text_width = get_text_width_2d(credits, (unsigned int)strlen(credits), text_fontsize);
        cupMenuState->credits_menu.credits_scroll_x -= 1.0f;
        if (cupMenuState->credits_menu.credits_scroll_x < -text_width) {
            cupMenuState->credits_menu.credits_scroll_x = VIRTUAL_WIDTH;
        }
        return update_screen_view(cupMenuState, keyStates, pointer);
    }
    }
    return MENU_STAGE_CUP;
}

void draw_cup_menu(
    const CupMenuState* cupMenuState, const Cup* cup, const TeamData* team_data, int num_teams,
    const PointerState* pointer, const RenderState* rs, ResourceManager* rm
)
{
    begin_2d_render(rs);
    draw_menu_layout_2d(rm);

    switch (cupMenuState->screen) {
    case CUP_MENU_SCREEN_INITIAL:
        draw_screen_initial(&cupMenuState->initial, cup, pointer, rm);
        break;
    case CUP_MENU_SCREEN_ONGOING:
        draw_screen_ongoing(&cupMenuState->ongoing, cup, team_data, num_teams, pointer);
        break;
    case CUP_MENU_SCREEN_NEW_CUP:
        draw_screen_new_cup(&cupMenuState->new_cup, team_data, num_teams, pointer, rs);
        break;
    case CUP_MENU_SCREEN_VIEW_TREE:
        draw_screen_view_tree(&cupMenuState->view_tree, cup, team_data, num_teams, pointer, rm);
        break;
    case CUP_MENU_SCREEN_VIEW_SCHEDULE:
        draw_screen_view_schedule(cup, team_data, num_teams, pointer);
        break;
    case CUP_MENU_SCREEN_LOAD_CUP:
    case CUP_MENU_SCREEN_SAVE_CUP:
        draw_screen_load_or_save_cup(
            &cupMenuState->load_save, cupMenuState->screen, cupMenuState, team_data, num_teams, pointer
        );
        break;
    case CUP_MENU_SCREEN_END_CREDITS:
        draw_screen_end_credits(&cupMenuState->credits_menu, cup, team_data, num_teams, pointer, rm);
        break;
    }
}
