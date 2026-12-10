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
#include "clubs_menu.h"
#include "controls_menu.h"
#include "help_menu.h"
#include "menu_helpers.h"
#include "season_menu.h"
#include "season.h"
#include "input.h"
#include "pointer.h"
#include "player_utils.h"
#include "sound.h"

// §11: the match opens with a hutunkeitto toss; before a super inning its winner chooses the batting
// side again, without a new toss.
static void start_hutunkeitto(HutunkeittoState* hutunkeitto, MenuMode mode, const Scoreboard* scoreboard)
{
    if (mode == MENU_ENTRY_SUPER_INNING) {
        init_hutunkeitto_winner_choice(hutunkeitto, scoreboard->hutunkeitto_winner);
    } else {
        init_hutunkeitto_state(hutunkeitto);
    }
}

int init_main_menu(MenuData* menuData, MenuInfo* menuInfo, ResourceManager* rm)
{
    menuInfo->mode = MENU_ENTRY_NORMAL;

    resource_manager_load_all_menu_assets(rm);
    init_front_menu_state(&menuData->front_menu);

    return 0;
}

void update_main_menu(
    StateInfo* stateInfo, MenuData* menuData, MenuInfo* menuInfo, KeyStates* keyStates, PointerState* pointer,
    InputRouter* inputRouter, const RawInputState* rawInput, unsigned int* rng_seed
)
{
    MenuStage next_stage;
    if (stateInfo->change_screen == 1) {
        stateInfo->change_screen = 0;
        stateInfo->updated = 1;
        switch (menuInfo->mode) {
        case MENU_ENTRY_NORMAL:
            if (inputRouter != NULL) {
                input_router_clear_match_routing(inputRouter);
            }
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
        // Swallow any key/pointer edge from the tick that triggered the screen transition so Period Summary
        // and Game Over are never dismissed before rendering a single frame.
        clear_released_keys(keyStates);
        pointer_clear_edges(pointer);
        if (inputRouter != NULL) {
            input_router_clear_edges(inputRouter);
        }
        return;
    }
    switch (menuData->stage) {
    case MENU_STAGE_FRONT: {
        next_stage = update_front_menu(&menuData->front_menu, keyStates, pointer);
        if (next_stage == MENU_STAGE_SEASON) {
            if (inputRouter != NULL) input_router_clear_match_routing(inputRouter);
            init_season_menu(&menuData->season_menu, &stateInfo->catalog);
        } else if (next_stage == MENU_STAGE_TEAM_SELECTION) {
            if (inputRouter != NULL) input_router_clear_match_routing(inputRouter);
            stateInfo->season_fixture = (SeasonFixture){0};
            match_rosters_from_catalog(stateInfo);
            init_team_selection_state(&menuData->team_selection, stateInfo->num_teams, QUICK_MATCH_NORMAL);
        } else if (next_stage == MENU_STAGE_CONTEST_SELECTION) {
            if (inputRouter != NULL) input_router_clear_match_routing(inputRouter);
            stateInfo->season_fixture = (SeasonFixture){0};
            match_rosters_from_catalog(stateInfo);
            init_team_selection_state(&menuData->team_selection, stateInfo->num_teams, QUICK_MATCH_HOMERUN_CONTEST);
            next_stage = MENU_STAGE_TEAM_SELECTION;
        } else if (next_stage == MENU_STAGE_CLUBS) {
            init_clubs_menu(&menuData->clubs_menu, stateInfo->catalog.count);
        } else if (next_stage == MENU_STAGE_CONTROLS) {
            init_controls_menu(&menuData->controls_menu);
        } else if (next_stage == MENU_STAGE_HELP) {
            init_help_menu(&menuData->help_menu);
        } else if (next_stage == MENU_STAGE_QUIT) {
            stateInfo->screen = SCREEN_LOADING;
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_TEAM_SELECTION: {
        next_stage = update_team_selection_menu(
            &menuData->team_selection, keyStates, pointer, inputRouter, &menuData->pending_game_setup, rng_seed
        );
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_BATTING_ORDER_1) {
                init_batting_order_state(
                    &menuData->batting_order, menuData->pending_game_setup.team1,
                    menuData->pending_game_setup.team1_control, stateInfo, NULL
                );
                menuData->batting_order.can_go_back = 1;
            } else if (next_stage == MENU_STAGE_HOMERUN_CONTEST_1) {
                int total_picks = menuData->pending_game_setup.homerun_choice_count * 2;
                const GameSetup* setup = &menuData->pending_game_setup;
                init_homerun_contest_state(
                    &menuData->homerun1, &stateInfo->team_data[setup->team1], setup->team1, setup->team1_control,
                    total_picks
                );
                init_homerun_contest_state(
                    &menuData->homerun2, &stateInfo->team_data[setup->team2], setup->team2, setup->team2_control,
                    total_picks
                );
                menuData->homerun1.can_go_back = 1;
                menuData->homerun2.can_go_back = 1;
            } else if (next_stage == MENU_STAGE_FRONT) {
                if (inputRouter != NULL) input_router_clear_match_routing(inputRouter);
                init_front_menu_state(&menuData->front_menu);
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_BATTING_ORDER_1: {
        next_stage = update_batting_order_menu(
            &menuData->batting_order, keyStates, pointer, menuData->stage, menuInfo->mode,
            stateInfo->season_fixture.active, &menuData->pending_game_setup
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
                menuData->batting_order.can_go_back =
                    (menuInfo->mode == MENU_ENTRY_NORMAL || !team_is_ai(menuData->pending_game_setup.team1_control));
            } else if (next_stage == MENU_STAGE_HUTUNKEITTO) {
                start_hutunkeitto(&menuData->hutunkeitto, menuInfo->mode, &stateInfo->rules->scoreboard);
            } else if (next_stage == MENU_STAGE_TEAM_SELECTION) {
                if (inputRouter != NULL) input_router_clear_match_routing(inputRouter);
            } else if (next_stage == MENU_STAGE_SEASON) {
                // Backing out before the first pitch: the fixture is not played.
                stateInfo->season_fixture = (SeasonFixture){0};
                open_season_hub(&menuData->season_menu, stateInfo->season);
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_BATTING_ORDER_2: {
        next_stage = update_batting_order_menu(
            &menuData->batting_order, keyStates, pointer, menuData->stage, menuInfo->mode,
            stateInfo->season_fixture.active, &menuData->pending_game_setup
        );
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_BATTING_ORDER_1) {
                init_batting_order_state(
                    &menuData->batting_order, menuData->pending_game_setup.team1,
                    menuData->pending_game_setup.team1_control, stateInfo,
                    menuData->pending_game_setup.team1_batting_order
                );
                menuData->batting_order.can_go_back = (menuInfo->mode == MENU_ENTRY_NORMAL);
            } else if (next_stage == MENU_STAGE_TEAM_SELECTION) {
                if (inputRouter != NULL) input_router_clear_match_routing(inputRouter);
            } else if (next_stage == MENU_STAGE_SEASON) {
                // Backing out before the first pitch: the fixture is not played.
                stateInfo->season_fixture = (SeasonFixture){0};
                open_season_hub(&menuData->season_menu, stateInfo->season);
            } else if (next_stage == MENU_STAGE_HUTUNKEITTO) {
                start_hutunkeitto(&menuData->hutunkeitto, menuInfo->mode, &stateInfo->rules->scoreboard);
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
                menuInfo->mode = MENU_ENTRY_NORMAL;
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_HUTUNKEITTO: {
        next_stage = update_hutunkeitto_menu(
            &menuData->hutunkeitto, keyStates, pointer, menuData->pending_game_setup.team1_control,
            menuData->pending_game_setup.team2_control, &menuData->pending_game_setup, rng_seed
        );
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_GO_TO_GAME) {
                if (menuInfo->mode == MENU_ENTRY_SUPER_INNING) {
                    menuData->pending_game_setup.launch_type = GAME_LAUNCH_RETURN_SUPER_INNING;
                } else {
                    if (menuData->pending_game_setup.game_mode != GAME_MODE_HOMERUN_CONTEST) {
                        menuData->pending_game_setup.game_mode = GAME_MODE_NORMAL;
                    }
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
        next_stage = update_period_summary_menu(&menuData->period_summary, keyStates, pointer);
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
                init_homerun_contest_state(
                    &menuData->homerun1, &stateInfo->team_data[team1_index], team1_index, sb->teams[0].control,
                    total_picks
                );
                init_homerun_contest_state(
                    &menuData->homerun2, &stateInfo->team_data[team2_index], team2_index, sb->teams[1].control,
                    total_picks
                );
            }
            menuData->stage = next_stage;
        }
        break;
    }
    case MENU_STAGE_GAME_OVER: {
        next_stage = update_game_over_menu(stateInfo->season_fixture.active, keyStates, pointer);
        if (next_stage != menuData->stage) {
            stateInfo->play_sound_effect = SOUND_MENU;
            menuInfo->mode = MENU_ENTRY_NORMAL;
            if (inputRouter != NULL) {
                input_router_clear_match_routing(inputRouter);
            }
            if (next_stage == MENU_STAGE_SEASON) {
                if (stateInfo->season_fixture.active && stateInfo->season != NULL) {
                    SeasonScheduledSlot slot;
                    memset(&slot, 0, sizeof(slot));
                    slot.is_playoff = stateInfo->season_fixture.is_playoff;
                    slot.index = stateInfo->season_fixture.match_index;
                    slot.club_a = stateInfo->season_fixture.club_a;
                    slot.club_b = stateInfo->season_fixture.club_b;
                    SeasonMatchResult res = season_result_from_conclusion(stateInfo->game_conclusion, 0);
                    season_record_match(stateInfo->season, &slot, &res, &stateInfo->game_conclusion->player_stats);
                    season_finish_day(stateInfo->season, rng_seed);
                }

                reset_menu_for_new_game(menuData, stateInfo);

                if (stateInfo->season != NULL && season_is_finished(stateInfo->season)) {
                    open_season_podium(&menuData->season_menu);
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
            &menuData->homerun1, keyStates, pointer, menuData->stage, &menuData->pending_game_setup
        );
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_TEAM_SELECTION && inputRouter != NULL) {
                input_router_clear_match_routing(inputRouter);
            }
            menuData->stage = next_stage;
        }
        break;
    }
    case MENU_STAGE_HOMERUN_CONTEST_2: {
        next_stage = update_homerun_contest_menu(
            &menuData->homerun2, keyStates, pointer, menuData->stage, &menuData->pending_game_setup
        );
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_HOMERUN_CONTEST_1) {
                if (team_is_ai(menuData->pending_game_setup.team1_control)) {
                    if (inputRouter != NULL) input_router_clear_match_routing(inputRouter);
                    next_stage = MENU_STAGE_TEAM_SELECTION;
                } else {
                    int total_picks = menuData->pending_game_setup.homerun_choice_count * 2;
                    const GameSetup* setup = &menuData->pending_game_setup;
                    init_homerun_contest_state(
                        &menuData->homerun1, &stateInfo->team_data[setup->team1], setup->team1, setup->team1_control,
                        total_picks
                    );
                    menuData->homerun1.can_go_back = (menuInfo->mode == MENU_ENTRY_NORMAL);
                }
            } else if (next_stage == MENU_STAGE_GO_TO_GAME) {
                if (menuInfo->mode == MENU_ENTRY_NORMAL) {
                    // Fresh standalone home-run contest: always opens with hutunkeitto (§11).
                    init_hutunkeitto_state(&menuData->hutunkeitto);
                    next_stage = MENU_STAGE_HUTUNKEITTO;
                } else {
                    menuData->pending_game_setup.launch_type = GAME_LAUNCH_RETURN_HOMERUN_CONTEST;
                    launch_game_from_menu(stateInfo, &menuData->pending_game_setup, rng_seed);
                    menuInfo->mode = MENU_ENTRY_NORMAL;
                }
            }
            menuData->stage = next_stage;
        }
        break;
    }
    case MENU_STAGE_SEASON: {
        SeasonMatchLaunch launch;
        memset(&launch, 0, sizeof(launch));
        next_stage = update_season_menu(
            &menuData->season_menu, &stateInfo->season, &stateInfo->catalog, keyStates, pointer, &launch, rng_seed
        );
        if (next_stage == MENU_STAGE_BATTING_ORDER_1) {
            begin_season_fixture(stateInfo, &launch.slot);
            menuData->pending_game_setup.team1 = launch.team1;
            menuData->pending_game_setup.team2 = launch.team2;
            menuData->pending_game_setup.team1_control = launch.team1_control;
            menuData->pending_game_setup.team2_control = launch.team2_control;
            menuData->pending_game_setup.half_innings_in_period = launch.innings;
            menuData->pending_game_setup.game_mode = GAME_MODE_NORMAL;
            init_batting_order_state(
                &menuData->batting_order, menuData->pending_game_setup.team1,
                menuData->pending_game_setup.team1_control, stateInfo, NULL
            );
            menuData->batting_order.can_go_back = 1;
        } else if (next_stage == MENU_STAGE_FRONT) {
            stateInfo->season_fixture = (SeasonFixture){0};
            init_front_menu_state(&menuData->front_menu);
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_CLUBS: {
        next_stage = update_clubs_menu(&menuData->clubs_menu, &stateInfo->catalog, keyStates, pointer, rawInput);
        if (next_stage != menuData->stage) {
            // Copying or deleting a club moves the catalog; the match view follows it.
            match_rosters_from_catalog(stateInfo);
            if (next_stage == MENU_STAGE_FRONT) {
                init_front_menu_state(&menuData->front_menu);
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_CONTROLS: {
        next_stage = update_controls_menu(&menuData->controls_menu, keyStates, pointer, rawInput);
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_FRONT) {
                init_front_menu_state(&menuData->front_menu);
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_HELP: {
        next_stage = update_help_menu(&menuData->help_menu, keyStates, pointer);
        if (next_stage != menuData->stage) {
            if (next_stage == MENU_STAGE_FRONT) {
                init_front_menu_state(&menuData->front_menu);
            }
        }
        menuData->stage = next_stage;
        break;
    }
    case MENU_STAGE_CONTEST_SELECTION:
    case MENU_STAGE_GO_TO_GAME:
    case MENU_STAGE_QUIT:
        break;
    }
    clear_released_keys(keyStates);
    pointer_clear_edges(pointer);
    if (inputRouter != NULL) {
        input_router_clear_edges(inputRouter);
    }
}

void draw_main_menu(
    const MenuData* menuData, const TeamCatalog* catalog, const TeamData* team_data, int num_teams,
    const Season* season, const GameConclusion* conclusion, const PointerState* pointer, const InputRouter* inputRouter,
    ResourceManager* rm, const RenderState* rs
)
{
    const MatchTeams teams = {
        team_data, num_teams, {menuData->pending_game_setup.team1, menuData->pending_game_setup.team2}
    };
    switch (menuData->stage) {
    case MENU_STAGE_FRONT:
        draw_front_menu(&menuData->front_menu, pointer, rs, rm);
        break;
    case MENU_STAGE_CLUBS:
        draw_clubs_menu(&menuData->clubs_menu, catalog->teams, catalog->count, pointer, rs, rm);
        break;
    case MENU_STAGE_CONTROLS:
        draw_controls_menu(&menuData->controls_menu, inputRouter, pointer, rs, rm);
        break;
    case MENU_STAGE_HELP:
        draw_help_menu(&menuData->help_menu, pointer, rs, rm);
        break;
    case MENU_STAGE_BATTING_ORDER_1:
    case MENU_STAGE_BATTING_ORDER_2:
        draw_batting_order_menu(&menuData->batting_order, menuData->stage, &teams, pointer, rs, rm);
        break;
    case MENU_STAGE_TEAM_SELECTION:
        draw_team_selection_menu(&menuData->team_selection, team_data, pointer, inputRouter, rs, rm);
        break;
    case MENU_STAGE_HUTUNKEITTO:
        draw_hutunkeitto_menu(
            &menuData->hutunkeitto, &teams, menuData->pending_game_setup.team1_control,
            menuData->pending_game_setup.team2_control, pointer, rs, rm
        );
        break;
    case MENU_STAGE_PERIOD_SUMMARY:
        draw_period_summary_menu(&menuData->period_summary, team_data, num_teams, pointer, rs, rm);
        break;
    case MENU_STAGE_GAME_OVER:
        draw_game_over_menu(conclusion, team_data, num_teams, pointer, rs, rm);
        break;
    case MENU_STAGE_HOMERUN_CONTEST_1:
        draw_homerun_contest_menu(&menuData->homerun1, 0, &teams, pointer, rs, rm);
        break;
    case MENU_STAGE_HOMERUN_CONTEST_2:
        draw_homerun_contest_menu(&menuData->homerun2, 1, &teams, pointer, rs, rm);
        break;
    case MENU_STAGE_SEASON:
        draw_season_menu(&menuData->season_menu, season, catalog->teams, catalog->count, pointer, rs, rm);
        break;
    case MENU_STAGE_CONTEST_SELECTION:
    case MENU_STAGE_GO_TO_GAME:
    case MENU_STAGE_QUIT:
        break;
    }
}

int clean_main_menu(void)
{
    return 0;
}
