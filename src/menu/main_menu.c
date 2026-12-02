#include <stddef.h>
#include <string.h>
#include "display.h"
#include "key_states.h"
#include "tick_outputs.h"
#include "rules_state.h"
#include "session.h"
#include "render.h"

#include "main_menu.h"
#include "menu_types.h"
#include "team_selection_menu.h"
#include "batting_order_menu.h"
#include "hutunkeitto_menu.h"
#include "homerun_contest_menu.h"
#include "front_menu.h"
#include "period_summary_menu.h"
#include "game_over_menu.h"
#include "help_menu.h"
#include "menu_helpers.h"
#include "cup_menu.h"
#include "cup.h"
#include "input.h"

int init_main_menu(MenuData* menuData, MenuInfo* menuInfo, ResourceManager* rm)
{
    menuInfo->mode = MENU_ENTRY_NORMAL;

    resource_manager_load_all_menu_assets(rm);
    init_front_menu_state(&menuData->front_menu);

    return 0;
}

void update_main_menu(
    StateInfo* stateInfo, MenuData* menuData, MenuInfo* menuInfo, KeyStates* keyStates, unsigned int* rng_seed
)
{
    MenuStage next_stage;
    if (stateInfo->change_screen == 1) {
        stateInfo->change_screen = 0;
        stateInfo->updated = 1;
        switch (menuInfo->mode) {
        case MENU_ENTRY_NORMAL:
            reset_menu_for_new_game(menuData, stateInfo);
            break;
        case MENU_ENTRY_INTER_PERIOD:
        case MENU_ENTRY_SUPER_INNING:
        case MENU_ENTRY_HOMERUN_CONTEST:
            init_period_summary_state(&menuData->period_summary, menuInfo->mode, &stateInfo->rules->scoreboard);
            menuData->stage = MENU_STAGE_PERIOD_SUMMARY;
            break;
        case MENU_ENTRY_GAME_OVER:
            menuData->stage = MENU_STAGE_GAME_OVER;
            break;
        }
        // No sound on game over screen, it's played on exit
        if (menuInfo->mode != MENU_ENTRY_GAME_OVER) {
            stateInfo->play_sound_effect = SOUND_MENU;
        }
    }
    switch (menuData->stage) {
    case MENU_STAGE_FRONT: {
        next_stage = update_front_menu(&menuData->front_menu, keyStates);
        if (next_stage == MENU_STAGE_CUP) {
            init_cup_menu(&menuData->cup_menu, stateInfo);
        } else if (next_stage == MENU_STAGE_TEAM_SELECTION) {
            stateInfo->rules->scoreboard.is_cup_game = 0;
            init_team_selection_state(&menuData->team_selection, stateInfo->num_teams);
        } else if (next_stage == MENU_STAGE_HELP) {
            init_help_menu(&menuData->help_menu);
        } else if (next_stage == MENU_STAGE_QUIT) {
            stateInfo->screen = SCREEN_LOADING;
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_TEAM_SELECTION: {
        next_stage = update_team_selection_menu(&menuData->team_selection, keyStates, &menuData->pending_game_setup);
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_BATTING_ORDER_1) {
                init_batting_order_state(
                    &menuData->batting_order, menuData->pending_game_setup.team1,
                    menuData->pending_game_setup.team1_control, stateInfo, NULL
                );
            } else if (next_stage == MENU_STAGE_FRONT) {
                init_front_menu_state(&menuData->front_menu);
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_BATTING_ORDER_1: {
        next_stage = update_batting_order_menu(
            &menuData->batting_order, keyStates, menuData->stage, menuInfo->mode, &menuData->pending_game_setup
        );
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_BATTING_ORDER_2) {
                const int* saved_order =
                    (menuInfo->mode == MENU_ENTRY_INTER_PERIOD || menuInfo->mode == MENU_ENTRY_SUPER_INNING)
                        ? stateInfo->rules->scoreboard.teams[1].batter_order
                        : NULL;
                init_batting_order_state(
                    &menuData->batting_order, menuData->pending_game_setup.team2,
                    menuData->pending_game_setup.team2_control, stateInfo, saved_order
                );
            } else if (next_stage == MENU_STAGE_HUTUNKEITTO) {
                init_hutunkeitto_state(&menuData->hutunkeitto);
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_BATTING_ORDER_2: {
        next_stage = update_batting_order_menu(
            &menuData->batting_order, keyStates, menuData->stage, menuInfo->mode, &menuData->pending_game_setup
        );
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_HUTUNKEITTO) {
                init_hutunkeitto_state(&menuData->hutunkeitto);
            }
            if (next_stage == MENU_STAGE_GO_TO_GAME) {
                if (menuInfo->mode == MENU_ENTRY_INTER_PERIOD || menuInfo->mode == MENU_ENTRY_SUPER_INNING) {
                    menuData->pending_game_setup.launch_type = GAME_LAUNCH_RETURN_INTER_PERIOD;
                    launch_game_from_menu(stateInfo, &menuData->pending_game_setup, rng_seed);
                } else {
                    menuData->pending_game_setup.game_mode = GAME_MODE_NORMAL;
                    menuData->pending_game_setup.launch_type = GAME_LAUNCH_NEW;
                    launch_game_from_menu(stateInfo, &menuData->pending_game_setup, rng_seed);
                }
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_HUTUNKEITTO: {
        next_stage = update_hutunkeitto_menu(
            &menuData->hutunkeitto, keyStates, menuData->pending_game_setup.team1_control,
            menuData->pending_game_setup.team2_control, &menuData->pending_game_setup, rng_seed
        );
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_GO_TO_GAME) {
                if (menuInfo->mode == MENU_ENTRY_SUPER_INNING) {
                    menuData->pending_game_setup.launch_type = GAME_LAUNCH_RETURN_SUPER_INNING;
                } else {
                    menuData->pending_game_setup.game_mode = GAME_MODE_NORMAL;
                    menuData->pending_game_setup.launch_type = GAME_LAUNCH_NEW;
                }
                launch_game_from_menu(stateInfo, &menuData->pending_game_setup, rng_seed);
                menuInfo->mode = MENU_ENTRY_NORMAL;
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_PERIOD_SUMMARY: {
        next_stage = update_period_summary_menu(&menuData->period_summary, keyStates);
        if (next_stage != menuData->stage) {
            const Scoreboard* sb = &stateInfo->rules->scoreboard;
            int team1_index = sb->teams[0].value - 1;
            int team2_index = sb->teams[1].value - 1;
            menuData->pending_game_setup.team1 = team1_index;
            menuData->pending_game_setup.team2 = team2_index;
            menuData->pending_game_setup.team1_control = sb->teams[0].control;
            menuData->pending_game_setup.team2_control = sb->teams[1].control;
            if (next_stage == MENU_STAGE_BATTING_ORDER_1) {
                memcpy(
                    menuData->pending_game_setup.team1_batting_order, sb->teams[0].batter_order,
                    sizeof(menuData->pending_game_setup.team1_batting_order)
                );
                memcpy(
                    menuData->pending_game_setup.team2_batting_order, sb->teams[1].batter_order,
                    sizeof(menuData->pending_game_setup.team2_batting_order)
                );
                init_batting_order_state(
                    &menuData->batting_order, team1_index, sb->teams[0].control, stateInfo, sb->teams[0].batter_order
                );
            } else if (next_stage == MENU_STAGE_HOMERUN_CONTEST_1) {
                int total_picks = (sb->period == 4) ? 10 : 6;
                init_homerun_contest_state(&menuData->homerun1, team1_index, sb->teams[0].control, total_picks);
                init_homerun_contest_state(&menuData->homerun2, team2_index, sb->teams[1].control, total_picks);
            }
            menuData->stage = next_stage;
        }
        break;
    }
    case MENU_STAGE_GAME_OVER: {
        next_stage = update_game_over_menu(stateInfo->game_conclusion, keyStates);
        if (next_stage != menuData->stage) {
            stateInfo->play_sound_effect = SOUND_MENU;
            if (next_stage == MENU_STAGE_CUP) {
                if (stateInfo->game_conclusion->is_cup_game && stateInfo->cup != NULL) {
                    int winner_index = stateInfo->game_conclusion->winner;
                    TeamID winner_id = stateInfo->rules->scoreboard.teams[winner_index].value - 1;
                    cup_update_match_result(stateInfo->cup, stateInfo->currently_played_cup_match_index, winner_id);

                    int match_indices[CUP_MAX_DAY_MATCHES];
                    int match_count = 0;
                    cup_get_matches_for_day(
                        stateInfo->cup, stateInfo->cup->current_day, match_indices, CUP_MAX_DAY_MATCHES, &match_count
                    );

                    for (int i = 0; i < match_count; i++) {
                        const CupMatch* match = &stateInfo->cup->matches[match_indices[i]];
                        if (match->team_a_id != stateInfo->cup->user_team_id &&
                            match->team_b_id != stateInfo->cup->user_team_id) {
                            TeamID winner = cup_simulate_ai_match(
                                match->team_a_id, match->team_b_id, stateInfo->team_data, stateInfo->num_teams, rng_seed
                            );
                            cup_update_match_result(stateInfo->cup, match_indices[i], winner);
                        }
                    }

                    cup_advance_to_next_match_day(stateInfo->cup);
                }

                init_cup_menu(&menuData->cup_menu, stateInfo);

                if (stateInfo->cup != NULL) {
                    menuData->cup_menu.screen = CUP_MENU_SCREEN_ONGOING;
                    menuData->cup_menu.ongoing.pointer = 0;
                    if (stateInfo->cup->matches[0].winner_id != CUP_MATCH_NO_WINNER) {
                        menuData->cup_menu.ongoing.rem = 3;
                    } else {
                        menuData->cup_menu.ongoing.rem = 5;
                    }

                    int local_winner_index = stateInfo->game_conclusion->winner;
                    int winner_control = stateInfo->rules->scoreboard.teams[local_winner_index].control;

                    if (stateInfo->cup->matches[0].winner_id != CUP_MATCH_NO_WINNER && winner_control != 2) {
                        menuData->cup_menu.screen = CUP_MENU_SCREEN_END_CREDITS;
                        menuData->cup_menu.credits_menu.credits_scroll_x = VIRTUAL_WIDTH;
                    }
                }
            } else {
                reset_menu_for_new_game(menuData, stateInfo);
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_HOMERUN_CONTEST_1: {
        next_stage = update_homerun_contest_menu(
            &menuData->homerun1, keyStates, menuData->stage, &menuData->pending_game_setup, stateInfo->team_data
        );
        if (next_stage != menuData->stage) {
            menuData->stage = next_stage;
        }
        break;
    }
    case MENU_STAGE_HOMERUN_CONTEST_2: {
        next_stage = update_homerun_contest_menu(
            &menuData->homerun2, keyStates, menuData->stage, &menuData->pending_game_setup, stateInfo->team_data
        );
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_GO_TO_GAME) {
                menuData->pending_game_setup.launch_type = GAME_LAUNCH_RETURN_HOMERUN_CONTEST;
                launch_game_from_menu(stateInfo, &menuData->pending_game_setup, rng_seed);
            }
            menuData->stage = next_stage;
        }
        break;
    }
    case MENU_STAGE_CUP: {
        CupMenuOutput cup_output;
        next_stage = update_cup_menu(&menuData->cup_menu, stateInfo, keyStates, &cup_output, rng_seed);
        if (next_stage == MENU_STAGE_BATTING_ORDER_1) {
            menuData->pending_game_setup.team1 = cup_output.team1;
            menuData->pending_game_setup.team2 = cup_output.team2;
            menuData->pending_game_setup.team1_control = cup_output.team1_control;
            menuData->pending_game_setup.team2_control = cup_output.team2_control;
            menuData->pending_game_setup.half_innings_in_period = cup_output.innings;
            stateInfo->rules->scoreboard.is_cup_game = 1;
            init_batting_order_state(
                &menuData->batting_order, menuData->pending_game_setup.team1,
                menuData->pending_game_setup.team1_control, stateInfo, NULL
            );
        } else if (next_stage == MENU_STAGE_FRONT) {
            stateInfo->rules->scoreboard.is_cup_game = 0;
            init_front_menu_state(&menuData->front_menu);
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_HELP: {
        next_stage = update_help_menu(&menuData->help_menu, keyStates);
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_FRONT) {
                init_front_menu_state(&menuData->front_menu);
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_GO_TO_GAME:
    case MENU_STAGE_QUIT:
        break;
    }
    clear_released_keys(keyStates);
}

void draw_main_menu(
    const MenuData* menuData, const TeamData* team_data, int num_teams, const Cup* cup,
    const GameConclusion* conclusion, ResourceManager* rm, const RenderState* rs
)
{
    switch (menuData->stage) {
    case MENU_STAGE_FRONT:
        draw_front_menu(&menuData->front_menu, rs, rm);
        break;
    case MENU_STAGE_HELP:
        draw_help_menu(&menuData->help_menu, rs, rm);
        break;
    case MENU_STAGE_BATTING_ORDER_1:
    case MENU_STAGE_BATTING_ORDER_2:
        draw_batting_order_menu(&menuData->batting_order, menuData->stage, team_data, rs, rm);
        break;
    case MENU_STAGE_TEAM_SELECTION:
        draw_team_selection_menu(&menuData->team_selection, team_data, rs, rm);
        break;
    case MENU_STAGE_HUTUNKEITTO:
        draw_hutunkeitto_menu(
            &menuData->hutunkeitto, rs, rm, team_data, menuData->pending_game_setup.team1,
            menuData->pending_game_setup.team2, menuData->pending_game_setup.team1_control,
            menuData->pending_game_setup.team2_control
        );
        break;
    case MENU_STAGE_PERIOD_SUMMARY:
        draw_period_summary_menu(&menuData->period_summary, team_data, num_teams, rs, rm);
        break;
    case MENU_STAGE_GAME_OVER:
        draw_game_over_menu(conclusion, team_data, num_teams, rs, rm);
        break;
    case MENU_STAGE_HOMERUN_CONTEST_1:
        draw_homerun_contest_menu(&menuData->homerun1, rs, rm, team_data);
        break;
    case MENU_STAGE_HOMERUN_CONTEST_2:
        draw_homerun_contest_menu(&menuData->homerun2, rs, rm, team_data);
        break;
    case MENU_STAGE_CUP:
        draw_cup_menu(&menuData->cup_menu, cup, team_data, num_teams, rs, rm);
        break;
    case MENU_STAGE_GO_TO_GAME:
    case MENU_STAGE_QUIT:
        break;
    }
}

int clean_main_menu(void)
{
    return 0;
}
