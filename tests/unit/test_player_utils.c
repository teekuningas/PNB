#include "test_helpers.h"
#include "player_utils.h"
#include "rules_state.h"
#include "world.h"
#include <string.h>

int test_get_active_batter_index(void)
{
    MatchSession game;
    memset(&game, 0, sizeof(MatchSession));

    ASSERT_EQ(-1, get_active_batter_index(NULL), "NULL game returns -1");
    ASSERT_EQ(-1, get_active_batter_index(&game), "Empty game returns -1");

    game.players[5].batting.presence.state = PLAYER_STATE_AT_BAT;
    ASSERT_EQ(5, get_active_batter_index(&game), "Returns index of AT_BAT player");

    // Clear and test another
    game.players[5].batting.presence.state = PLAYER_STATE_IDLE;
    game.players[PLAYERS_IN_TEAM + JOKER_COUNT - 1].batting.presence.state = PLAYER_STATE_AT_BAT;
    ASSERT_EQ(PLAYERS_IN_TEAM + JOKER_COUNT - 1, get_active_batter_index(&game), "Returns index for last valid player");

    // Fielders (Team 1 when Team 0 bats) should not be considered
    game.players[ROSTER_SIZE - 1].batting.presence.state = PLAYER_STATE_IDLE;
    game.players[ROSTER_SIZE].batting.presence.state = PLAYER_STATE_AT_BAT;
    ASSERT_EQ(-1, get_active_batter_index(&game), "Fielding players are ignored even if incorrectly marked");

    // Team 1 batting: returns permanent PlayerId in [12, 23] and ignores Team 0
    game.batting_team = 1;
    ASSERT_EQ(ROSTER_SIZE, get_active_batter_index(&game), "Team 1 AT_BAT player returns permanent PlayerId 12");
    game.players[ROSTER_SIZE].batting.presence.state = PLAYER_STATE_IDLE;
    game.players[2].batting.presence.state = PLAYER_STATE_AT_BAT;
    ASSERT_EQ(-1, get_active_batter_index(&game), "Team 0 ignored while Team 1 is batting");

    return TEST_PASSED;
}

int test_player_identity_helpers(void)
{
    MatchSession game;
    memset(&game, 0, sizeof(MatchSession));
    game.batting_team = 0;

    ASSERT_EQ(0, team_player_begin(0), "Team 0 begins at 0");
    ASSERT_EQ(ROSTER_SIZE, team_player_end(0), "Team 0 ends at 12");
    ASSERT_EQ(ROSTER_SIZE, team_player_begin(1), "Team 1 begins at 12");
    ASSERT_EQ(TOTAL_PLAYERS, team_player_end(1), "Team 1 ends at 24");
    ASSERT_EQ(17, team_player_id(1, 5), "team_player_id maps (1,5) -> 17");
    ASSERT_EQ(0, player_team(11), "player 11 belongs to Team 0");
    ASSERT_EQ(1, player_team(12), "player 12 belongs to Team 1");
    ASSERT_EQ(5, player_slot(17), "player 17 has roster slot 5");

    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        if (i < ROSTER_SIZE) {
            game.players[i].side = TEAM_BATTING;
            game.players[i].fielding.post = FIELDING_POST_BENCH;
        } else if (i < ROSTER_SIZE + PLAYERS_IN_TEAM) {
            game.players[i].side = TEAM_CATCHING;
            game.players[i].fielding.post = i - ROSTER_SIZE;
        } else {
            game.players[i].side = TEAM_CATCHING;
            game.players[i].fielding.post = FIELDING_POST_BENCH;
        }
    }

    ASSERT_EQ(1, player_is_batting(&game, 0), "Team 0 player is batting when batting_team == 0");
    ASSERT_EQ(0, player_is_fielding(&game, 0), "batting player is not fielding");
    ASSERT_EQ(0, player_is_bench_joker(&game, 0), "batting player is not a bench joker");

    ASSERT_EQ(0, player_is_batting(&game, 12), "Team 1 active fielder is not batting");
    ASSERT_EQ(1, player_is_fielding(&game, 12), "Team 1 post 0 is fielding");
    ASSERT_EQ(0, player_is_bench_joker(&game, 12), "active fielder is not a bench joker");

    ASSERT_EQ(0, player_is_batting(&game, 21), "Team 1 bench joker is not batting");
    ASSERT_EQ(0, player_is_fielding(&game, 21), "Team 1 bench joker is not fielding");
    ASSERT_EQ(1, player_is_bench_joker(&game, 21), "Team 1 catching player with post -1 is bench joker");

    ASSERT_EQ(0, player_is_batting(&game, -1), "out-of-range -1 is not batting");
    ASSERT_EQ(0, player_is_fielding(&game, TOTAL_PLAYERS), "out-of-range TOTAL_PLAYERS is not fielding");
    ASSERT_EQ(0, player_is_bench_joker(&game, -1), "out-of-range -1 is not bench joker");

    return TEST_PASSED;
}

int test_get_batting_team_index(void)
{
    Scoreboard sb;
    memset(&sb, 0, sizeof(Scoreboard));

    // Period 0, inning 0, plays_first 0 → (0+0+0) % 2 = 0
    sb.inning = 0;
    sb.period = 0;
    sb.plays_first = 0;
    ASSERT_EQ(0, get_batting_team_index(&sb), "Period 0, inning 0, plays_first 0 → team 0 bats");

    // Period 0, inning 1 → (1+0+0) % 2 = 1
    sb.inning = 1;
    ASSERT_EQ(1, get_batting_team_index(&sb), "Period 0, inning 1 → team 1 bats");

    // Period 0, inning 2 → (2+0+0) % 2 = 0
    sb.inning = 2;
    ASSERT_EQ(0, get_batting_team_index(&sb), "Period 0, inning 2 → team 0 bats again");

    // plays_first flips the order: inning 0, plays_first 1 → (0+1+0) % 2 = 1
    sb.inning = 0;
    sb.plays_first = 1;
    ASSERT_EQ(1, get_batting_team_index(&sb), "plays_first=1 flips team 0→1");

    // Period 1 flips again: inning 0, plays_first 0, period 1 → (0+0+1) % 2 = 1
    sb.plays_first = 0;
    sb.period = 1;
    ASSERT_EQ(1, get_batting_team_index(&sb), "Period 1 flips batting team");

    // Super inning: period 2, inning 0 → same opener as Period 0 (team 0)
    sb.period = 2;
    sb.inning = 0;
    ASSERT_EQ(0, get_batting_team_index(&sb), "Super inning period 2, inning 0 → team 0");
    sb.inning = 1;
    ASSERT_EQ(1, get_batting_team_index(&sb), "Super inning period 2, inning 1 → team 1");

    // §8 HR contest Round 1: period 4 → starts with super inning's opener (team 0, then team 1 tasoittava)
    sb.period = 4;
    sb.inning = 10;
    ASSERT_EQ(0, get_batting_team_index(&sb), "HR contest R1 (period 4, even inning) → team 0");
    sb.inning = 11;
    ASSERT_EQ(1, get_batting_team_index(&sb), "HR contest R1 (period 4, odd inning / tasoittava) → team 1");

    // §8 HR contest Round 2: period 5 → Round 1's tasoittava team (team 1) continues batting (1 → 0)
    sb.period = 5;
    sb.inning = 12;
    ASSERT_EQ(1, get_batting_team_index(&sb), "HR contest R2 (period 5, even inning) → team 1 continues");
    sb.inning = 13;
    ASSERT_EQ(0, get_batting_team_index(&sb), "HR contest R2 (period 5, odd inning) → team 0");

    // §8 HR contest Round 3+: normal inside/outside switch after R2 ends with team 0 → team 1 opens R3 and R4
    sb.period = 6;
    sb.inning = 14;
    ASSERT_EQ(1, get_batting_team_index(&sb), "HR contest R3 (period 6, even inning) → normal switch to team 1");
    sb.inning = 15;
    ASSERT_EQ(0, get_batting_team_index(&sb), "HR contest R3 (period 6, odd inning) → team 0");

    sb.period = 7;
    sb.inning = 16;
    ASSERT_EQ(1, get_batting_team_index(&sb), "HR contest R4 (period 7, even inning) → normal switch to team 1");

    // Verify symmetric parity when plays_first == 1 (team 1 opens R1, team 0 continues in R2 and opens R3)
    sb.plays_first = 1;
    sb.period = 4;
    sb.inning = 10;
    ASSERT_EQ(1, get_batting_team_index(&sb), "plays_first=1: HR contest R1 top → team 1");
    sb.period = 5;
    sb.inning = 12;
    ASSERT_EQ(0, get_batting_team_index(&sb), "plays_first=1: HR contest R2 top → team 0 continues");
    sb.period = 6;
    sb.inning = 14;
    ASSERT_EQ(0, get_batting_team_index(&sb), "plays_first=1: HR contest R3 top → normal switch to team 0");

    return TEST_PASSED;
}
// The jokers are whoever the batting team placed after its nine regulars, offered in roster order — and
// it is the BATTING team's order that is read, which changes with the half-inning.
int test_batting_team_jokers_are_the_order_after_the_regulars(void)
{
    Scoreboard sb;
    memset(&sb, 0, sizeof(Scoreboard));
    const int order0[12] = {3, 0, 1, 2, 4, 5, 6, 7, 8, 11, 9, 10};
    const int order1[12] = {0, 1, 2, 3, 4, 5, 6, 10, 8, 7, 11, 9};
    memcpy(sb.teams[0].batter_order, order0, sizeof(order0));
    memcpy(sb.teams[1].batter_order, order1, sizeof(order1));

    int jokers[JOKER_COUNT];
    sb.inning = 0; // team 0 bats
    batting_team_jokers(&sb, jokers);
    ASSERT_EQ(9, jokers[0], "team 0: places 10-12 hold 11, 9, 10 — offered in roster order");
    ASSERT_EQ(10, jokers[1], "team 0: second joker");
    ASSERT_EQ(11, jokers[2], "team 0: third joker");

    sb.inning = 1; // team 1 bats
    batting_team_jokers(&sb, jokers);
    ASSERT_EQ(7, jokers[0], "team 1: its own order's places 10-12 hold 7, 11, 9");
    ASSERT_EQ(9, jokers[1], "team 1: second joker");
    ASSERT_EQ(11, jokers[2], "team 1: third joker");

    return TEST_PASSED;
}
