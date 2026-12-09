#include "test_helpers.h"
#include "cup.h"
#include "fill_player_data.h"
#include "session.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

// Helper to check if a value is a power of two
static int is_power_of_two(int n)
{
    return (n > 0) && ((n & (n - 1)) == 0);
}

// Test the creation and initial state of a cup
int test_cup_creation(void)
{
    int initial_teams[] = {0, 1, 2, 3, 4, 5, 6, 7};
    int num_teams = 8;
    Cup* cup = cup_create(num_teams, 1, 0, 4, initial_teams);

    ASSERT_NOT_NULL(cup, "Cup should not be null");
    ASSERT_EQ(num_teams, cup->num_teams, "Number of teams should be set correctly");
    ASSERT_EQ(1, cup->wins_to_advance, "Wins to advance should be set correctly");
    ASSERT_EQ(0, cup->user_team_id, "User team ID should be set correctly");
    ASSERT_TRUE(is_power_of_two(cup->num_teams), "Number of teams should be a power of two");
    ASSERT_EQ(num_teams - 1, cup->num_matches, "Number of matches should be num_teams - 1");

    // Check initial pairings in the first round (quarter-finals for 8 teams)
    // First round matches are at the end of the array
    int first_round_start_index = num_teams - 1 - (num_teams / 2);
    ASSERT_EQ(0, cup->matches[first_round_start_index + 0].team_a_id, "QF 1 Team A");
    ASSERT_EQ(1, cup->matches[first_round_start_index + 0].team_b_id, "QF 1 Team B");
    ASSERT_EQ(6, cup->matches[first_round_start_index + 3].team_a_id, "QF 4 Team A");
    ASSERT_EQ(7, cup->matches[first_round_start_index + 3].team_b_id, "QF 4 Team B");

    // Check that later-round matches are unpopulated
    ASSERT_EQ(-1, cup->matches[0].team_a_id, "Final should not have teams yet");
    ASSERT_EQ(-1, cup->matches[0].team_b_id, "Final should not have teams yet");

    cup_destroy(cup);
    return TEST_PASSED;
}

// Test the progression of winners through the tournament tree
int test_cup_progression(void)
{
    int initial_teams[] = {0, 1, 2, 3, 4, 5, 6, 7};
    int num_teams = 8;
    Cup* cup = cup_create(num_teams, 1, 0, 4, initial_teams);

    // --- Simulate Quarter-Finals ---
    // Winners: 1, 3, 5, 7
    cup_update_match_result(cup, 3, 1); // Match 3 (0 vs 1), winner is 1
    cup_update_match_result(cup, 4, 3); // Match 4 (2 vs 3), winner is 3
    cup_update_match_result(cup, 5, 5); // Match 5 (4 vs 5), winner is 5
    cup_update_match_result(cup, 6, 7); // Match 6 (6 vs 7), winner is 7

    // Assert that winners have been promoted to the semi-finals (matches 1 and 2)
    ASSERT_EQ(1, cup->matches[1].team_a_id, "SF 1 Team A should be winner of QF 1");
    ASSERT_EQ(3, cup->matches[1].team_b_id, "SF 1 Team B should be winner of QF 2");
    ASSERT_EQ(5, cup->matches[2].team_a_id, "SF 2 Team A should be winner of QF 3");
    ASSERT_EQ(7, cup->matches[2].team_b_id, "SF 2 Team B should be winner of QF 4");

    // --- Simulate Semi-Finals ---
    // Winners: 3, 7
    cup_update_match_result(cup, 1, 3); // Match 1 (1 vs 3), winner is 3
    cup_update_match_result(cup, 2, 7); // Match 2 (5 vs 7), winner is 7

    // Assert that winners have been promoted to the final (match 0)
    ASSERT_EQ(3, cup->matches[0].team_a_id, "Final Team A should be winner of SF 1");
    ASSERT_EQ(7, cup->matches[0].team_b_id, "Final Team B should be winner of SF 2");

    // --- Simulate Final ---
    // Winner: 7
    cup_update_match_result(cup, 0, 7);

    // Assert that the final match has the correct winner
    ASSERT_EQ(7, cup->matches[0].winner_id, "Final winner should be team 7");

    cup_destroy(cup);
    return TEST_PASSED;
}

// Test "best of N" win condition
int test_cup_best_of_three(void)
{
    int initial_teams[] = {0, 1, 2, 3};
    int num_teams = 4;
    // Best of 3 means 2 wins are needed
    Cup* cup = cup_create(num_teams, 2, 0, 4, initial_teams);

    // --- Simulate Semi-Finals (Matches 1 and 2 for 4 teams) ---

    // Match 1 (0 vs 1): Team 1 wins the first game
    cup_update_match_result(cup, 1, 1);
    ASSERT_EQ(1, cup->matches[1].wins_b, "Bo3: Team 1 should have 1 win");
    ASSERT_EQ(-1, cup->matches[0].team_a_id, "Bo3: No team should advance after one game");

    // Match 1 (0 vs 1): Team 0 wins the second game
    cup_update_match_result(cup, 1, 0);
    ASSERT_EQ(1, cup->matches[1].wins_a, "Bo3: Team 0 should have 1 win");
    ASSERT_EQ(1, cup->matches[1].wins_b, "Bo3: Team 1 should still have 1 win");
    ASSERT_EQ(-1, cup->matches[0].team_a_id, "Bo3: No team should advance when tied 1-1");

    // Match 1 (0 vs 1): Team 1 wins the third game and the match
    cup_update_match_result(cup, 1, 1);
    ASSERT_EQ(2, cup->matches[1].wins_b, "Bo3: Team 1 should have 2 wins");
    ASSERT_EQ(1, cup->matches[1].winner_id, "Bo3: Team 1 should be the match winner");
    ASSERT_EQ(1, cup->matches[0].team_a_id, "Bo3: Team 1 should advance to the final");

    cup_destroy(cup);
    return TEST_PASSED;
}

// Test save and load functionality with round-trip verification
int test_cup_save_load(void)
{
    const char* test_filename = "/tmp/pnb_test_cup_save.xml";

    // Create a cup with some progress
    int initial_teams[] = {0, 1, 2, 3, 4, 5, 6, 7};
    int num_teams = 8;
    Cup* original_cup = cup_create(num_teams, 2, 3, 4, initial_teams);
    ASSERT_NOT_NULL(original_cup, "Original cup should be created");

    // Simulate some matches to create interesting state
    // Quarter-finals with best-of-3 (need 2 wins each to advance)
    // QF1: Team 1 beats Team 0 (2-0)
    cup_update_match_result(original_cup, 3, 1);
    cup_update_match_result(original_cup, 3, 1);
    // QF2: Team 2 beats Team 3 (2-1)
    cup_update_match_result(original_cup, 4, 2);
    cup_update_match_result(original_cup, 4, 3);
    cup_update_match_result(original_cup, 4, 2);
    // QF3: Team 5 beats Team 4 (2-0)
    cup_update_match_result(original_cup, 5, 5);
    cup_update_match_result(original_cup, 5, 5);
    // QF4: Team 6 beats Team 7 (2-0)
    cup_update_match_result(original_cup, 6, 6);
    cup_update_match_result(original_cup, 6, 6);

    // Semi-finals: partially played (match 1 has one game, 1-0)
    // Now teams 1, 2, 5, 6 have advanced to semis
    cup_update_match_result(original_cup, 1, 1);

    // Save the cup
    int save_result = cup_save(original_cup, test_filename);
    ASSERT_EQ(0, save_result, "Save should succeed");

    // Load the cup
    Cup* loaded_cup = cup_load(test_filename);
    ASSERT_NOT_NULL(loaded_cup, "Loaded cup should not be null");

    // Verify all attributes match
    ASSERT_EQ(original_cup->num_teams, loaded_cup->num_teams, "Loaded: num_teams should match");
    ASSERT_EQ(original_cup->wins_to_advance, loaded_cup->wins_to_advance, "Loaded: wins_to_advance should match");
    ASSERT_EQ(original_cup->user_team_id, loaded_cup->user_team_id, "Loaded: user_team_id should match");
    ASSERT_EQ(original_cup->num_rounds, loaded_cup->num_rounds, "Loaded: num_rounds should match");
    ASSERT_EQ(original_cup->num_matches, loaded_cup->num_matches, "Loaded: num_matches should match");

    // Verify all match states
    for (int i = 0; i < original_cup->num_matches; i++) {
        char msg[100];
        sprintf(msg, "Match %d: team_a_id should match", i);
        ASSERT_EQ(original_cup->matches[i].team_a_id, loaded_cup->matches[i].team_a_id, msg);

        sprintf(msg, "Match %d: team_b_id should match", i);
        ASSERT_EQ(original_cup->matches[i].team_b_id, loaded_cup->matches[i].team_b_id, msg);

        sprintf(msg, "Match %d: wins_a should match", i);
        ASSERT_EQ(original_cup->matches[i].wins_a, loaded_cup->matches[i].wins_a, msg);

        sprintf(msg, "Match %d: wins_b should match", i);
        ASSERT_EQ(original_cup->matches[i].wins_b, loaded_cup->matches[i].wins_b, msg);

        sprintf(msg, "Match %d: winner_id should match", i);
        ASSERT_EQ(original_cup->matches[i].winner_id, loaded_cup->matches[i].winner_id, msg);
    }

    // Verify specific match states we set up
    ASSERT_EQ(1, loaded_cup->matches[3].winner_id, "QF1: winner should be team 1");
    ASSERT_EQ(2, loaded_cup->matches[4].winner_id, "QF2: winner should be team 2");
    ASSERT_EQ(1, loaded_cup->matches[1].wins_a, "SF1: team 1 should have 1 win");
    ASSERT_EQ(0, loaded_cup->matches[1].wins_b, "SF1: team 2 should have 0 wins");
    ASSERT_EQ(-1, loaded_cup->matches[1].winner_id, "SF1: should not have a winner yet");

    // Continue playing on loaded cup to verify functionality
    cup_update_match_result(loaded_cup, 1, 1); // Second game in semi-final
    ASSERT_EQ(2, loaded_cup->matches[1].wins_a, "SF1: team 1 should now have 2 wins");
    ASSERT_EQ(1, loaded_cup->matches[1].winner_id, "SF1: team 1 should be the winner");
    ASSERT_EQ(1, loaded_cup->matches[0].team_a_id, "Final: team 1 should advance");

    // Clean up
    cup_destroy(original_cup);
    cup_destroy(loaded_cup);
    remove(test_filename);

    return TEST_PASSED;
}

// Test day-based progression and AI simulation
int test_cup_day_progression(void)
{

    int initial_teams[] = {0, 1, 2, 3};
    int num_teams = 4;
    int user_team_id = 0;
    // Best of 1 means 1 win to advance, which means 1 day per match
    Cup* cup = cup_create(num_teams, 1, user_team_id, 4, initial_teams);

    ASSERT_NOT_NULL(cup, "Cup should be created");
    ASSERT_EQ(0, cup->current_day, "Should start at day 0");

    // Day 0: Semi-finals (matches 1 and 2)
    int match_indices[CUP_MAX_DAY_MATCHES];
    int match_count = 0;
    cup_get_matches_for_day(cup, 0, match_indices, CUP_MAX_DAY_MATCHES, &match_count);
    ASSERT_EQ(2, match_count, "Day 0 should have 2 matches (both semis)");

    // User plays their match (match 1: team 0 vs 1)
    int user_match_idx = -1;
    for (int i = 0; i < match_count; i++) {
        const CupMatch* match = &cup->matches[match_indices[i]];
        if (match->team_a_id == user_team_id || match->team_b_id == user_team_id) {
            user_match_idx = match_indices[i];
            break;
        }
    }
    ASSERT_TRUE(user_match_idx != -1, "User should have a match on day 0");

    // User wins their match
    cup_update_match_result(cup, user_match_idx, user_team_id);

    // Now simulate AI matches explicitly (like after user's game)
    for (int i = 0; i < match_count; i++) {
        const CupMatch* match = &cup->matches[match_indices[i]];
        if (match->team_a_id != user_team_id && match->team_b_id != user_team_id) {
            // For deterministic test, explicitly choose winner
            // Let's say team_a wins (team 2 in match 2)
            cup_update_match_result(cup, match_indices[i], match->team_a_id);
        }
    }

    // Advance to next match day
    cup_advance_to_next_match_day(cup);

    // Consecutive round days: in best-of-1, semis run on day 0 and the final runs on day 1
    ASSERT_EQ(1, cup->current_day, "Should advance consecutively to day 1 (final day)");

    // Both semi-finals should be decided
    ASSERT_TRUE(cup->matches[1].winner_id != -1, "Semi 1 should be decided");
    ASSERT_TRUE(cup->matches[2].winner_id != -1, "Semi 2 should be decided");

    // Final should be populated with winners
    ASSERT_EQ(user_team_id, cup->matches[0].team_a_id, "User should advance to final");
    ASSERT_EQ(2, cup->matches[0].team_b_id, "Team 2 should advance to final");

    // Check that final is scheduled for day 1
    cup_get_matches_for_day(cup, 1, match_indices, CUP_MAX_DAY_MATCHES, &match_count);
    ASSERT_EQ(1, match_count, "Day 1 should have 1 match (final)");
    ASSERT_EQ(0, match_indices[0], "The match should be the final");

    cup_destroy(cup);
    return TEST_PASSED;
}

// cup_finish_day plays out exactly the matches the user is not in, then advances the day; a day the
// user is not playing (knocked out, or resting) plays itself through to the champion.
int test_cup_finish_day_simulates_only_other_matches_and_advances(void)
{
    int initial_teams[] = {0, 1, 2, 3};
    const int user_team_id = 0;
    Cup* cup = cup_create(4, 1, user_team_id, 4, initial_teams);
    ASSERT_NOT_NULL(cup, "Cup should be created");
    ASSERT_TRUE(!cup_is_finished(cup), "a new cup is not finished");

    int user_match_idx = cup_get_user_match_index(cup);
    ASSERT_TRUE(user_match_idx > 0, "user has a semi-final");
    const CupMatch* user_match = &cup->matches[user_match_idx];
    TeamID opponent = (user_match->team_a_id == user_team_id) ? user_match->team_b_id : user_match->team_a_id;

    // The user loses their semi; finishing the day must decide the other semi and leave theirs alone.
    cup_update_match_result(cup, user_match_idx, opponent);
    unsigned int rng = 12345u;
    cup_finish_day(cup, NULL, 4, &rng);
    ASSERT_EQ(opponent, cup->matches[user_match_idx].winner_id, "the user's own result is kept, not re-simulated");
    ASSERT_TRUE(cup->matches[1].winner_id != CUP_MATCH_NO_WINNER, "semi 1 decided");
    ASSERT_TRUE(cup->matches[2].winner_id != CUP_MATCH_NO_WINNER, "semi 2 decided");
    ASSERT_EQ(1, cup->current_day, "finishing day 0 advances to the final's day");
    ASSERT_TRUE(!cup_is_finished(cup), "the final is still to play");

    // The user is out, so the final day plays itself and crowns a champion.
    cup_finish_day(cup, NULL, 4, &rng);
    ASSERT_TRUE(cup_is_finished(cup), "finishing the final's day finishes the cup");
    ASSERT_TRUE(
        cup->matches[0].winner_id == cup->matches[0].team_a_id ||
            cup->matches[0].winner_id == cup->matches[0].team_b_id,
        "the champion is one of the finalists"
    );
    ASSERT_TRUE(!cup_is_finished(NULL), "no cup is never finished");
    cup_destroy(cup);

    // The user's game is theirs to play: finishing a day never simulates it, even one still on today's
    // schedule. Only the other series moves.
    cup = cup_create(4, 2, user_team_id, 4, initial_teams);
    ASSERT_NOT_NULL(cup, "best-of-three cup should be created");
    user_match_idx = cup_get_user_match_index(cup);
    cup_finish_day(cup, NULL, 4, &rng);
    const CupMatch* series = &cup->matches[user_match_idx];
    ASSERT_EQ(0, series->wins_a + series->wins_b, "the user's series is never simulated for them");
    const int other_idx = (user_match_idx == 1) ? 2 : 1;
    ASSERT_EQ(1, cup->matches[other_idx].wins_a + cup->matches[other_idx].wins_b, "the other series played one game");

    cup_destroy(cup);
    return TEST_PASSED;
}

// Test day progression with multi-game matches (best-of-3)
int test_cup_day_progression_best_of_three(void)
{

    int initial_teams[] = {0, 1, 2, 3};
    int num_teams = 4;
    int user_team_id = 0;
    // Best of 3 means 2 wins to advance, which means up to 3 days per round:
    // Semis: days 0-2, Final: days 3-5 (consecutive round windows)
    Cup* cup = cup_create(num_teams, 2, user_team_id, 4, initial_teams);

    ASSERT_EQ(0, cup->current_day, "Should start at day 0");

    // Day 0: First game of semi-finals
    int match_indices[CUP_MAX_DAY_MATCHES];
    int match_count = 0;
    cup_get_matches_for_day(cup, 0, match_indices, CUP_MAX_DAY_MATCHES, &match_count);
    ASSERT_EQ(2, match_count, "Day 0 should have 2 matches");

    // User wins first game (1-0)
    int user_match_idx = 1; // Match 1 has user (team 0 vs team 1)
    cup_update_match_result(cup, user_match_idx, user_team_id);

    // AI match: team 2 wins first game (1-0 for match 2)
    cup_update_match_result(cup, 2, 2); // team_a (2) wins

    cup_advance_to_next_match_day(cup);

    // Should be day 1, matches not decided yet
    ASSERT_EQ(1, cup->current_day, "Should be on day 1");
    ASSERT_EQ(-1, cup->matches[1].winner_id, "User's match not decided yet");
    ASSERT_EQ(1, cup->matches[1].wins_a, "User should have 1 win");

    // Day 1: Second game of semi-finals
    cup_get_matches_for_day(cup, 1, match_indices, CUP_MAX_DAY_MATCHES, &match_count);
    ASSERT_EQ(2, match_count, "Day 1 should have 2 matches (game 2 of each semi)");

    // User wins second game (2-0, advances)
    cup_update_match_result(cup, user_match_idx, user_team_id);

    // AI match: team 2 wins second game (2-0, advances)
    cup_update_match_result(cup, 2, 2);

    cup_advance_to_next_match_day(cup);

    // Both semis ended in 2 games (days 0-1), so day 2 is skipped and final starts on day 3
    ASSERT_EQ(3, cup->current_day, "Should skip unused day 2 and land on day 3 (final start)");

    // User's match should be decided now
    ASSERT_EQ(user_team_id, cup->matches[1].winner_id, "User should win the match");
    ASSERT_EQ(2, cup->matches[1].wins_a, "User should have 2 wins");

    // AI match should also be decided
    ASSERT_EQ(2, cup->matches[2].winner_id, "Team 2 should win the match");
    ASSERT_EQ(2, cup->matches[2].wins_a, "Team 2 should have 2 wins");

    // Final should be populated
    ASSERT_EQ(user_team_id, cup->matches[0].team_a_id, "User should be in final");
    ASSERT_EQ(2, cup->matches[0].team_b_id, "Team 2 should be in final");

    cup_destroy(cup);
    return TEST_PASSED;
}

int test_cup_team_ratings_and_weighted_simulation(void)
{
    StateInfo state;
    memset(&state, 0, sizeof(state));
    ASSERT_EQ(0, fill_player_data(&state, "data/teams.xml"), "teams.xml loads for cup rating test");
    ASSERT_EQ(12, state.num_teams, "twelve clubs loaded");

    // Verify team stat averages on real rosters (Huti = index 1, Murheilijat = index 4).
    float huti_spd = 0.0f, huti_pow = 0.0f;
    float murh_spd = 0.0f, murh_pow = 0.0f;
    cup_team_stat_averages(&state.team_data[1], &huti_spd, &huti_pow);
    cup_team_stat_averages(&state.team_data[4], &murh_spd, &murh_pow);
    ASSERT(huti_spd > murh_spd, "Tier I Huti has higher average speed than Tier III Murheilijat");
    ASSERT(huti_spd + huti_pow > murh_spd + murh_pow, "Tier I Huti has higher combined rating");

    // Equal teams -> 0.50; NULL -> 0.50; symmetry holds.
    float p_equal = cup_team_win_probability(&state.team_data[1], &state.team_data[1]);
    ASSERT(fabsf(p_equal - 0.5f) < 1e-5f, "identical teams have 0.50 win probability");
    ASSERT(fabsf(cup_team_win_probability(NULL, &state.team_data[1]) - 0.5f) < 1e-5f, "NULL team yields 0.50");

    float p_huti = cup_team_win_probability(&state.team_data[1], &state.team_data[4]);
    float p_murh = cup_team_win_probability(&state.team_data[4], &state.team_data[1]);
    ASSERT(p_huti > 0.65f && p_huti < 0.85f, "Tier I vs Tier III favorite win probability stays in realistic band");
    ASSERT(fabsf((p_huti + p_murh) - 1.0f) < 1e-5f, "win probability is symmetric");

    // Extreme mismatch clamps cleanly to [0.05, 0.95] so upsets stay possible.
    PlayerData min_p[12], max_p[12];
    for (int i = 0; i < 12; i++) {
        min_p[i] = (PlayerData){.id = "a", .name = "A", .speed = 1, .power = 1};
        max_p[i] = (PlayerData){.id = "b", .name = "B", .speed = 5, .power = 5};
    }
    TeamData weak = {.id = "w", .name = "Weak", .num_players = 12, .players = min_p};
    TeamData strong = {.id = "s", .name = "Strong", .num_players = 12, .players = max_p};
    ASSERT(fabsf(cup_team_win_probability(&strong, &weak) - 0.95f) < 1e-5f, "upper win probability clamps to 0.95");
    ASSERT(fabsf(cup_team_win_probability(&weak, &strong) - 0.05f) < 1e-5f, "lower win probability clamps to 0.05");

    // Monte Carlo check over 2,000 simulated games: stronger club wins clearly more often, underdog still wins some.
    unsigned int rng = 0xC0FFEE42u;
    int huti_wins = 0;
    const int trials = 2000;
    for (int i = 0; i < trials; i++) {
        TeamID winner = cup_simulate_ai_match(1, 4, state.team_data, state.num_teams, &rng);
        ASSERT(winner == 1 || winner == 4, "simulated winner must be one of the two teams");
        if (winner == 1) huti_wins++;
    }
    ASSERT(huti_wins > 1350 && huti_wins < 1700, "favorite wins ~77% of 2000 weighted AI Cup games");
    ASSERT(huti_wins < trials, "underdog still pulls off upsets");

    clean_player_data(&state);
    return TEST_PASSED;
}

static int write_temp_xml(const char* path, const char* content)
{
    FILE* fp = fopen(path, "wb");
    if (!fp) return -1;
    fwrite(content, 1, strlen(content), fp);
    fclose(fp);
    return 0;
}

int test_cup_hardening_and_unbiased_roll(void)
{
    // 1. cup_create rejects num_teams above CUP_MAX_TEAMS and invalid attributes
    ASSERT(cup_create(32, 1, 0, 4, NULL) == NULL, "cup_create rejects num_teams > CUP_MAX_TEAMS");
    ASSERT(cup_create(4, 0, 0, 4, NULL) == NULL, "cup_create rejects wins_to_advance == 0");
    ASSERT(cup_create(4, 1, MAX_LOADED_TEAMS, 4, NULL) == NULL, "cup_create rejects out-of-range user_team_id");
    ASSERT(cup_create(4, 1, -2, 4, NULL) == NULL, "cup_create rejects negative user_team_id < -1");

    // 2. cup_load rejects malformed/out-of-range save XML files
    const char* bad_path = "/tmp/pnb_test_cup_bad.xml";
    const char* bad_xmls[] = {
        // Oversized num_teams
        "<tournament num_teams=\"64\" wins_to_advance=\"1\" user_team_id=\"0\" innings_per_period=\"4\" "
        "current_day=\"0\"><matches/></tournament>",
        // Out-of-range team_a_id
        "<tournament num_teams=\"4\" wins_to_advance=\"1\" user_team_id=\"0\" innings_per_period=\"4\" "
        "current_day=\"0\"><matches><match index=\"1\" team_a_id=\"99\" team_b_id=\"1\" wins_a=\"0\" wins_b=\"0\" "
        "winner_id=\"-1\"/></matches></tournament>",
        // Excessive wins_a
        "<tournament num_teams=\"4\" wins_to_advance=\"1\" user_team_id=\"0\" innings_per_period=\"4\" "
        "current_day=\"0\"><matches><match index=\"1\" team_a_id=\"0\" team_b_id=\"1\" wins_a=\"5\" wins_b=\"0\" "
        "winner_id=\"-1\"/></matches></tournament>",
        // Invalid winner_id that doesn't match either team
        "<tournament num_teams=\"4\" wins_to_advance=\"1\" user_team_id=\"0\" innings_per_period=\"4\" "
        "current_day=\"0\"><matches><match index=\"1\" team_a_id=\"0\" team_b_id=\"1\" wins_a=\"1\" wins_b=\"0\" "
        "winner_id=\"3\"/></matches></tournament>",
        // Duplicate match index
        "<tournament num_teams=\"4\" wins_to_advance=\"1\" user_team_id=\"0\" innings_per_period=\"4\" "
        "current_day=\"0\"><matches><match index=\"1\" team_a_id=\"0\" team_b_id=\"1\" wins_a=\"0\" wins_b=\"0\" "
        "winner_id=\"-1\"/><match index=\"1\" team_a_id=\"2\" team_b_id=\"3\" wins_a=\"0\" wins_b=\"0\" "
        "winner_id=\"-1\"/></matches></tournament>",
        // Excessive current_day
        "<tournament num_teams=\"4\" wins_to_advance=\"1\" user_team_id=\"0\" innings_per_period=\"4\" "
        "current_day=\"99\"><matches/></tournament>",
    };
    for (size_t i = 0; i < sizeof(bad_xmls) / sizeof(bad_xmls[0]); i++) {
        ASSERT_EQ(0, write_temp_xml(bad_path, bad_xmls[i]), "temp bad cup XML written");
        ASSERT(cup_load(bad_path) == NULL, "cup_load must reject invalid/corrupt tournament XML");
    }
    remove(bad_path);

    // 3. cup_get_matches_for_day strictly obeys max_out capacity
    int initial_teams[] = {0, 1, 2, 3, 4, 5, 6, 7};
    Cup* cup = cup_create(8, 1, 0, 4, initial_teams);
    ASSERT_NOT_NULL(cup, "8-team cup created");
    int tiny_buf[2] = {-1, -1};
    int count = 0;
    cup_get_matches_for_day(cup, 0, tiny_buf, 1, &count);
    ASSERT_EQ(1, count, "cup_get_matches_for_day caps output at max_out");
    ASSERT_EQ(-1, tiny_buf[1], "buffer past max_out must remain untouched");

    // 4. cup_advance_to_next_match_day is bounded on stalled bracket and stops when final is decided
    Cup* stalled = cup_create(4, 1, 0, 4, NULL);
    ASSERT_NOT_NULL(stalled, "empty bracket created");
    cup_advance_to_next_match_day(stalled);
    ASSERT_EQ(0, stalled->current_day, "stalled bracket with no future matches terminates without drifting");
    cup_destroy(stalled);

    // Finish the 8-team cup on day 2 (QF day 0, SF day 1, Final day 2) and verify day stays at 2
    cup_update_match_result(cup, 3, 0);
    cup_update_match_result(cup, 4, 2);
    cup_update_match_result(cup, 5, 4);
    cup_update_match_result(cup, 6, 6);
    cup_advance_to_next_match_day(cup);
    ASSERT_EQ(1, cup->current_day, "8-team Bo1 advances QF day 0 -> SF day 1");
    cup_update_match_result(cup, 1, 0);
    cup_update_match_result(cup, 2, 4);
    cup_advance_to_next_match_day(cup);
    ASSERT_EQ(2, cup->current_day, "8-team Bo1 advances SF day 1 -> Final day 2");
    cup_update_match_result(cup, 0, 0);
    cup_advance_to_next_match_day(cup);
    ASSERT_EQ(2, cup->current_day, "decided final does not increment current_day past championship day");
    cup_destroy(cup);

    // 5. Equal-team AI simulation is unbiased (power-of-two roll)
    unsigned int rng = 0x1234567u;
    int wins_a = 0;
    const int trials = 4000;
    for (int i = 0; i < trials; i++) {
        TeamID w = cup_simulate_ai_match(0, 1, NULL, 0, &rng);
        if (w == 0) wins_a++;
    }
    ASSERT(wins_a > 1880 && wins_a < 2120, "50/50 AI simulation must stay centered around 50% without modulo bias");

    return TEST_PASSED;
}