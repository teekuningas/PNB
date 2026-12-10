#include "game_setup.h"
#include "tick_outputs.h"
#include "rules_state.h"
#include "session.h"
#include "rng.h"
#include "ai/ai_controller.h"
#include "sound.h"
#include <string.h>

void initialize_game_from_menu(StateInfo* stateInfo, const GameSetup* gameSetup, unsigned int* rng_seed)
{
    stateInfo->stop_sound_effect = SOUND_MENU;
    stateInfo->screen = SCREEN_GAME;
    stateInfo->change_screen = 1;
    stateInfo->updated = 0;

    // A match starts here, so this is where its random streams are born. The caller's seed is the
    // app-level stream (menus, season simulation); the match gets two independent children of it:
    // one for the engine (World state, snapshotted) and one for the AI controller (controller-
    // private, never synced). Both stay reproducible from the caller's seed alone, and the controller's whole
    // memory is born here with its stream: it lives exactly as long as the match.
    stateInfo->match->rng_seed = rng_split(rng_seed);
    if (stateInfo->ai_controller != NULL) {
        init_ai_controller(stateInfo->ai_controller, rng_split(rng_seed));
    }

    // Set teams and controls for all game modes (clamped defensively when roster count is known)
    int team1 = gameSetup->team1;
    int team2 = gameSetup->team2;
    if (stateInfo->num_teams > 0) {
        if (team1 < 0 || team1 >= stateInfo->num_teams) team1 = 0;
        if (team2 < 0 || team2 >= stateInfo->num_teams) team2 = (stateInfo->num_teams > 1) ? 1 : 0;
    }
    stateInfo->rules->scoreboard.teams[0].value = team1 + 1;
    stateInfo->rules->scoreboard.teams[1].value = team2 + 1;
    stateInfo->rules->scoreboard.teams[0].control = gameSetup->team1_control;
    stateInfo->rules->scoreboard.teams[1].control = gameSetup->team2_control;
    stateInfo->rules->scoreboard.half_innings_in_period = gameSetup->half_innings_in_period;

    if (gameSetup->game_mode == GAME_MODE_NORMAL) {
        stateInfo->rules->scoreboard.mode = GAME_MODE_NORMAL;
        stateInfo->rules->scoreboard.inning = 0;
        stateInfo->rules->scoreboard.period = 0;
        stateInfo->rules->scoreboard.plays_first = gameSetup->plays_first;
        stateInfo->rules->scoreboard.hutunkeitto_winner = gameSetup->hutunkeitto_winner;
        for (int i = 0; i < 2; i++) {
            stateInfo->rules->scoreboard.teams[i].runs = 0;
            stateInfo->rules->scoreboard.teams[i].period0_runs = 0;
            stateInfo->rules->scoreboard.teams[i].period1_runs = 0;
            stateInfo->rules->scoreboard.teams[i].period2_runs = 0;
            stateInfo->rules->scoreboard.teams[i].period3_runs = 0;
        }
    } else if (gameSetup->game_mode == GAME_MODE_HOMERUN_CONTEST && gameSetup->launch_type == GAME_LAUNCH_NEW) {
        // Standalone home-run contest: starts directly in Round 1 (period 4) with opening hutunkeitto winner.
        stateInfo->rules->scoreboard.mode = GAME_MODE_HOMERUN_CONTEST;
        stateInfo->rules->scoreboard.period = 4;
        stateInfo->rules->scoreboard.inning = 0;
        if (stateInfo->rules->scoreboard.half_innings_in_period <= 0) {
            stateInfo->rules->scoreboard.half_innings_in_period = 2;
        }
        stateInfo->rules->scoreboard.plays_first = gameSetup->plays_first;
        stateInfo->rules->scoreboard.hutunkeitto_winner = gameSetup->hutunkeitto_winner;
        for (int i = 0; i < 2; i++) {
            stateInfo->rules->scoreboard.teams[i].runs = 0;
            stateInfo->rules->scoreboard.teams[i].period0_runs = 0;
            stateInfo->rules->scoreboard.teams[i].period1_runs = 0;
            stateInfo->rules->scoreboard.teams[i].period2_runs = 0;
            stateInfo->rules->scoreboard.teams[i].period3_runs = 0;
        }
    }

    if (gameSetup->game_mode == GAME_MODE_NORMAL || gameSetup->game_mode == GAME_MODE_SUPER_INNING) {
        stateInfo->rules->scoreboard.plays_first = gameSetup->plays_first;
    }

    // Initialize batter_order for ALL game modes. Every period and the super inning start the order
    // from its first place (§8, §27). batter_order[0..8] are the regulars (JOKER_REGULAR) and
    // batter_order[9..11] the jokers (JOKER_AVAILABLE), set per half-inning in game_reset.c; the
    // number the HUD shows for a regular is his place here (game_screen.c, hud_figures).
    //
    // In GAME_MODE_HOMERUN_CONTEST, who bats comes from batter_runner_indices instead; fixtures that
    // start directly in the contest use the default order [0,1,2,...,11].
    stateInfo->rules->scoreboard.teams[0].batter_order_index = 0;
    stateInfo->rules->scoreboard.teams[1].batter_order_index = 0;
    memcpy(
        stateInfo->rules->scoreboard.teams[0].batter_order, gameSetup->team1_batting_order,
        sizeof(gameSetup->team1_batting_order)
    );
    memcpy(
        stateInfo->rules->scoreboard.teams[1].batter_order, gameSetup->team2_batting_order,
        sizeof(gameSetup->team2_batting_order)
    );

    if (gameSetup->game_mode == GAME_MODE_HOMERUN_CONTEST) {
        int half = gameSetup->homerun_choice_count;
        if (half < 0) half = 0;
        if (half > MAX_HOMERUN_PAIRS) half = MAX_HOMERUN_PAIRS;
        for (int i = 0; i < 2; i++) {
            for (int j = 0; j < half; j++) {
                stateInfo->rules->scoreboard.teams[0].batter_runner_indices[i][j] = gameSetup->homerun_choices1[i][j];
                stateInfo->rules->scoreboard.teams[1].batter_runner_indices[i][j] = gameSetup->homerun_choices2[i][j];
            }
            for (int j = half; j < MAX_HOMERUN_PAIRS; j++) {
                stateInfo->rules->scoreboard.teams[0].batter_runner_indices[i][j] = -1;
                stateInfo->rules->scoreboard.teams[1].batter_runner_indices[i][j] = -1;
            }
        }
        stateInfo->rules->scoreboard.pair_count = half;
        stateInfo->rules->homerun_contest.pair_index = 0;
    }

    // reset_for_new_half_inning is called via update_game_screen -> loadGameScreenSettings
    // because we set change_screen = 1
}

void return_to_game(StateInfo* stateInfo)
{
    stateInfo->stop_sound_effect = SOUND_MENU;
    stateInfo->screen = SCREEN_GAME;
    stateInfo->change_screen = 1;
    stateInfo->updated = 0;

    // Initialization will be handled by update_game_screen() → loadGameScreenSettings()
    // This makes the flow consistent with initialize_game_from_menu()
}