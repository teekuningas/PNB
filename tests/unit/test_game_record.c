#include "test_helpers.h"
#include "game_record.h"
#include "world.h"
#include "rules_pure/player_utils.h"
#include <string.h>

/*
 * The game's record (game_record.c): phases opened with their line-ups, runs credited to their half-inning and to
 * the players' lines by identity, half-innings closed. Inning numbering as the Scoreboard counts it: period 0 starts at
 * half-inning 0 and the home side (plays_first 0) bats first.
 */

static Scoreboard period_start(int period, int inning)
{
    Scoreboard sb;
    memset(&sb, 0, sizeof(sb));
    sb.half_innings_in_period = 4;
    sb.period = period;
    sb.inning = inning;
    for (int side = 0; side < 2; side++) {
        for (int place = 0; place < ROSTER_SIZE; place++) {
            sb.teams[side].batter_order[place] = place;
        }
    }
    return sb;
}

// A side whose batting order is not its roster order: every stat goes to the player who earned it, by identity,
// never to whoever holds his roster number's place in the order.
int test_game_record_credits_players_by_identity_whatever_the_order(void)
{
    Scoreboard sb = period_start(0, 0);
    const int order[ROSTER_SIZE] = {7, 3, 0, 1, 2, 4, 5, 6, 8, 11, 9, 10};
    memcpy(sb.teams[0].batter_order, order, sizeof(order));
    GameRecord record = {0};
    game_record_open_phase(&record, &sb);
    ASSERT_EQ(7, record.phases[0].batting_order[0][0], "the line-up is the order as it stands at the phase's start");

    // Roster slot 3 hits; roster slot 7 runs home on it.
    game_record_credit_run(&record, &sb, team_player_id(0, 7), RUN_KIND_REGULAR, team_player_id(0, 3));
    ASSERT_EQ(1, record.lines[0][7].tuodut, "the runner brought the run home");
    ASSERT_EQ(1, record.lines[0][3].lyodyt, "the batter batted it in");
    ASSERT_EQ(0, record.lines[0][order[7]].tuodut, "not the player at the runner's number's place in the order");
    ASSERT_EQ(0, record.lines[0][order[3]].lyodyt, "not the player at the batter's number's place in the order");
    return TEST_PASSED;
}

int test_game_record_a_kunnari_is_its_batters_own(void)
{
    Scoreboard sb = period_start(0, 0);
    GameRecord record = {0};
    game_record_open_phase(&record, &sb);
    const int batter = team_player_id(0, 4);
    game_record_credit_run(&record, &sb, batter, RUN_KIND_KUNNARI, batter);
    ASSERT_EQ(1, record.lines[0][4].kunnarit, "K");
    ASSERT_EQ(0, record.lines[0][4].lyodyt, "no L: a kunnari is not another's run batted in");
    ASSERT_EQ(1, record.lines[0][4].tuodut, "T");

    // A run no hit brought, as on a free walk, is its runner's alone.
    game_record_credit_run(&record, &sb, team_player_id(0, 2), RUN_KIND_REGULAR, -1);
    int lyodyt = 0;
    for (int slot = 0; slot < ROSTER_SIZE; slot++)
        lyodyt += record.lines[0][slot].lyodyt;
    ASSERT_EQ(0, lyodyt, "nobody batted in a run no hit brought");
    ASSERT_EQ(1, record.lines[0][2].tuodut, "its runner brought it home");
    return TEST_PASSED;
}

// Runs land in the half-inning being played, the sides alternate from the one that batted first, and a half-inning
// counts as played once closed.
int test_game_record_keeps_the_line_score_half_inning_by_half_inning(void)
{
    Scoreboard sb = period_start(1, 4);
    GameRecord record = {0};
    game_record_open_phase(&record, &sb);
    const RecordPhase* phase = &record.phases[0];
    const int first = phase->first_batting_side;
    ASSERT_EQ(get_batting_team_index(&sb), first, "the side batting as the phase opens batted first");
    ASSERT_EQ(1, phase->period, "the phase is the Scoreboard's period");
    ASSERT_EQ(4, phase->first_inning, "and begins at its half-inning");

    game_record_credit_run(&record, &sb, team_player_id(first, 0), RUN_KIND_REGULAR, -1);
    game_record_credit_run(&record, &sb, team_player_id(first, 1), RUN_KIND_REGULAR, -1);
    game_record_close_half_inning(&record, &sb);
    sb.inning = 5;
    game_record_credit_run(&record, &sb, team_player_id(1 - first, 0), RUN_KIND_REGULAR, -1);
    ASSERT_EQ(1, phase->half_innings, "one half-inning played to its end");
    ASSERT_EQ(2, phase->runs[0], "the first half-inning's runs");
    ASSERT_EQ(1, phase->runs[1], "the second's");
    ASSERT_EQ(2, game_record_phase_runs(phase, first), "the side that batted first scored in the first");
    ASSERT_EQ(1, game_record_phase_runs(phase, 1 - first), "the other side in the second");
    game_record_close_half_inning(&record, &sb);
    ASSERT_EQ(2, phase->half_innings, "both played");

    // Entering the field again inside the phase changes nothing; the next period opens the next phase.
    game_record_open_phase(&record, &sb);
    ASSERT_EQ(1, record.phase_count, "a phase opens once");
    Scoreboard super = period_start(2, 8);
    game_record_open_phase(&record, &super);
    ASSERT_EQ(2, record.phase_count, "the super inning is the next phase");
    return TEST_PASSED;
}

// The kotiutuskilpailu's runs are in its rounds' line score, and in no player's line (Superpesis).
int test_game_record_counts_contest_runs_in_no_players_line(void)
{
    Scoreboard sb = period_start(4, 10);
    GameRecord record = {0};
    game_record_open_phase(&record, &sb);
    const int first = record.phases[0].first_batting_side;
    game_record_credit_run(&record, &sb, team_player_id(first, 0), RUN_KIND_REGULAR, team_player_id(first, 1));
    ASSERT_EQ(1, game_record_phase_runs(&record.phases[0], first), "the round's run is in its line score");
    for (int side = 0; side < 2; side++) {
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const PlayerLine* line = &record.lines[side][slot];
            ASSERT_EQ(0, line->kunnarit + line->lyodyt + line->tuodut, "and in no player's line");
        }
    }
    return TEST_PASSED;
}

int test_game_record_keeps_the_deciding_run_after_many_tied_rounds(void)
{
    GameRecord record = {0};
    Scoreboard sb = period_start(4, 10);
    const int tied_rounds = GAME_RECORD_MAX_PHASES + 2;
    for (int round = 0; round < tied_rounds; round++) {
        game_record_open_phase(&record, &sb);
        for (int half = 0; half < 2; half++) {
            game_record_credit_run(&record, &sb, 0, RUN_KIND_REGULAR, -1);
            game_record_close_half_inning(&record, &sb);
            if (half == 0) sb.inning++;
        }
        game_record_finish_phase(&record, &sb);
        sb.inning++;
        sb.period++;
    }
    game_record_open_phase(&record, &sb);
    sb.inning++;
    const int winner = get_batting_team_index(&sb);
    game_record_credit_run(&record, &sb, team_player_id(winner, 0), RUN_KIND_REGULAR, -1);
    ASSERT_EQ(1, game_record_current_runs(&record, &sb, winner), "a late round still has a live score");
    game_record_close_half_inning(&record, &sb);
    game_record_finish_phase(&record, &sb);
    ASSERT_EQ(0, game_record_current_runs(&record, &sb, winner), "the final score is no longer live");
    ASSERT_EQ(tied_rounds + 1, game_record_completed_runs(&record, 3, winner), "the deciding run and all tied rounds");
    ASSERT_EQ(tied_rounds, game_record_completed_runs(&record, 3, 1 - winner), "the other side keeps its tied runs");
    return TEST_PASSED;
}

int test_game_record_final_roles_use_the_last_played_half(void)
{
    GameRecord record = {0};
    Scoreboard sb = period_start(1, 8);
    sb.teams[0].batter_order[0] = PLAYERS_IN_TEAM;
    sb.teams[0].batter_order[PLAYERS_IN_TEAM] = 0;
    game_record_open_phase(&record, &sb);
    const int batting = get_batting_team_index(&sb);
    game_record_close_half_inning(&record, &sb);
    game_record_finish_phase(&record, &sb);
    // At an early finish the scoreboard has stepped on, but the second half never started.
    sb.inning++;
    ASSERT_EQ(RECORD_ROLE_JOKER, game_record_final_role(&record, 0, 0), "the report uses the reordered lineup");
    ASSERT_EQ(RECORD_ROLE_BATTING, game_record_final_role(&record, batting, 1), "the first half's batters stayed in");
    ASSERT_EQ(RECORD_ROLE_FIELDING, game_record_final_role(&record, 1 - batting, 1), "no fielding-side switch");
    return TEST_PASSED;
}
