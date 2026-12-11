#include "fixtures.h"
#include <stdlib.h>
#include "rules_state.h"
#include <string.h>

// Default teams and controls
#define DEFAULT_FIXTURE_TEAM1 0
#define DEFAULT_FIXTURE_TEAM2 1
#define DEFAULT_FIXTURE_CONTROL1 0 // Player 1
#define DEFAULT_FIXTURE_CONTROL2 2 // AI

void fixture_create_super_inning(GameSetup* setup, int team1, int team2, int team1_control, int team2_control)
{
    memset(setup, 0, sizeof(GameSetup));

    setup->game_mode = GAME_MODE_SUPER_INNING;
    setup->teams[0].club = team1;
    setup->teams[1].club = team2;
    setup->teams[0].control = team1_control;
    setup->teams[1].control = team2_control;
    setup->half_innings_in_period = 4; // Standard
    setup->plays_first = 0; // Team 1 bats first

    // Initialize batting orders (default sequential)
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        setup->teams[0].batting_order[i] = i;
        setup->teams[1].batting_order[i] = i;
    }

    setup->contest_pairs = 0;
}

void fixture_create_homerun_contest(GameSetup* setup, int team1, int team2, int team1_control, int team2_control)
{
    memset(setup, 0, sizeof(GameSetup));

    setup->game_mode = GAME_MODE_HOMERUN_CONTEST;
    setup->teams[0].club = team1;
    setup->teams[1].club = team2;
    setup->teams[0].control = team1_control;
    setup->teams[1].control = team2_control;
    setup->half_innings_in_period = 4;
    setup->plays_first = 0;

    // Initialize batting orders
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        setup->teams[0].batting_order[i] = i;
        setup->teams[1].batting_order[i] = i;
    }

    // Homerun contest needs player selections
    // First round: 5 batters + 5 runners = 10 total picks
    setup->contest_pairs = 5;

    // Default selections (indices 0-4 for batters, 5-9 for runners)
    for (int i = 0; i < 5; i++) {
        setup->teams[0].contest_line_up[0][i] = i; // Team 1 batters (0-4)
        setup->teams[0].contest_line_up[1][i] = i + 5; // Team 1 runners (5-9)
        setup->teams[1].contest_line_up[0][i] = i; // Team 2 batters (0-4)
        setup->teams[1].contest_line_up[1][i] = i + 5; // Team 2 runners (5-9)
    }
}

int fixture_parse_args(int argc, char* argv[], FixtureRequest* request)
{
    memset(request, 0, sizeof(FixtureRequest));
    request->enabled = 0;
    request->team1 = DEFAULT_FIXTURE_TEAM1;
    request->team2 = DEFAULT_FIXTURE_TEAM2;
    request->team1_control = DEFAULT_FIXTURE_CONTROL1;
    request->team2_control = DEFAULT_FIXTURE_CONTROL2;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--fixture") == 0 && i + 1 < argc) {
            request->enabled = 1;
            strncpy(request->name, argv[i + 1], sizeof(request->name) - 1);
            i++; // Skip next arg (the fixture name)
        } else if (strcmp(argv[i], "--team1") == 0 && i + 1 < argc) {
            request->team1 = atoi(argv[i + 1]);
            i++;
        } else if (strcmp(argv[i], "--team2") == 0 && i + 1 < argc) {
            request->team2 = atoi(argv[i + 1]);
            i++;
        } else if (strcmp(argv[i], "--control1") == 0 && i + 1 < argc) {
            request->team1_control = atoi(argv[i + 1]);
            i++;
        } else if (strcmp(argv[i], "--control2") == 0 && i + 1 < argc) {
            request->team2_control = atoi(argv[i + 1]);
            i++;
        }
    }

    return request->enabled;
}

void fixture_create_season_final_super_inning(
    GameSetup* gameSetup, int team1, int team2, int team1_control, int team2_control
)
{
    memset(gameSetup, 0, sizeof(GameSetup));

    gameSetup->game_mode = GAME_MODE_SUPER_INNING;
    gameSetup->launch_type = GAME_LAUNCH_NEW;
    gameSetup->teams[0].club = team1;
    gameSetup->teams[1].club = team2;
    gameSetup->teams[0].control = team1_control;
    gameSetup->teams[1].control = team2_control;
    gameSetup->plays_first = 0;
    gameSetup->half_innings_in_period = 4; // Standard innings for periods 0 and 1

    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        gameSetup->teams[0].batting_order[i] = i;
        gameSetup->teams[1].batting_order[i] = i;
    }
}
