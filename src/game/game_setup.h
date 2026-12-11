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

// One side of the match being set up: its club, who plays it, and the line-ups chosen for it.
typedef struct {
    TeamID club;
    TeamControlMode control;
    int batting_order[PLAYERS_IN_TEAM + JOKER_COUNT];
    int contest_line_up[2][MAX_HOMERUN_PAIRS]; // [0] batters, [1] runners; -1 is a free slot
} GameSetupTeam;

// Everything a match needs from the menus: why it starts, its two sides, and how it is played.
typedef struct GameSetup {
    GameLaunchType launch_type;
    GameMode game_mode;
    GameSetupTeam teams[2];
    int half_innings_in_period;
    int plays_first;
    int hutunkeitto_winner; // team slot (0 or 1) whose captain won the opening hutunkeitto
    int contest_pairs; // batter-runner pairs per team in a home-run contest round
} GameSetup;

void initialize_game_from_menu(StateInfo* stateInfo, const GameSetup* gameSetup, unsigned int* rng_seed);
// Loads stored settings (e.g. after a menu sequence)
void return_to_game(StateInfo* stateInfo);

#endif