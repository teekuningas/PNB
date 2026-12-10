#ifndef GAME_SETUP_H
#define GAME_SETUP_H

#include "rules_state.h"
#include "session.h"
#include "team_data.h"

// Enum to represent the game mode, decoupling game logic from menu specifics.
typedef GamePeriodMode GameMode;

typedef enum {
    GAME_LAUNCH_NEW,
    GAME_LAUNCH_RETURN_INTER_PERIOD,
    GAME_LAUNCH_RETURN_SUPER_INNING,
    GAME_LAUNCH_RETURN_HOMERUN_CONTEST
} GameLaunchType;

// This struct holds all the parameters needed to initialize a a game.
// It is populated from the menu and used to set up the game state.
typedef struct GameSetup {
    GameLaunchType launch_type;
    GameMode game_mode;
    TeamID team1;
    TeamID team2;
    TeamControlMode team1_control;
    TeamControlMode team2_control;
    int half_innings_in_period;
    int plays_first;
    int hutunkeitto_winner; // team slot (0 or 1) whose captain won the opening hutunkeitto
    int team1_batting_order[PLAYERS_IN_TEAM + JOKER_COUNT];
    int team2_batting_order[PLAYERS_IN_TEAM + JOKER_COUNT];
    int homerun_choices1[2][MAX_HOMERUN_PAIRS];
    int homerun_choices2[2][MAX_HOMERUN_PAIRS];
    int homerun_choice_count;
} GameSetup;

void initialize_game_from_menu(StateInfo* stateInfo, const GameSetup* gameSetup, unsigned int* rng_seed);
// Loads stored settings (e.g. after a menu sequence)
void return_to_game(StateInfo* stateInfo);

#endif