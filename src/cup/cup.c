#include "cup.h"
#include <math.h> // For log2
#include <stdio.h>
#include <stdlib.h>
#include <string.h> // For memset
#include "rng.h"
#include "tiny_xml.h"

// Helper to check if a value is a power of two
static int is_power_of_two(int n)
{
    return (n > 0) && ((n & (n - 1)) == 0);
}

Cup* cup_create(
    int num_teams, int wins_to_advance, TeamID user_team_id, int innings_per_period, const TeamID* initial_team_ids
)
{
    if (!is_power_of_two(num_teams) || num_teams < 2 || num_teams > CUP_MAX_TEAMS) {
        fprintf(stderr, "Error: num_teams must be a power of two in [2, %d].\n", CUP_MAX_TEAMS);
        return NULL;
    }
    if (wins_to_advance < 1 || wins_to_advance > CUP_MAX_WINS_TO_ADVANCE) {
        fprintf(stderr, "Error: wins_to_advance must be in [1, %d].\n", CUP_MAX_WINS_TO_ADVANCE);
        return NULL;
    }
    if (innings_per_period < 1 || innings_per_period > CUP_MAX_INNINGS_PER_PERIOD) {
        fprintf(stderr, "Error: innings_per_period must be in [1, %d].\n", CUP_MAX_INNINGS_PER_PERIOD);
        return NULL;
    }
    if (user_team_id < -1 || user_team_id >= MAX_LOADED_TEAMS) {
        fprintf(stderr, "Error: user_team_id %d out of range [0, %d).\n", user_team_id, MAX_LOADED_TEAMS);
        return NULL;
    }
    if (initial_team_ids != NULL) {
        for (int i = 0; i < num_teams; i++) {
            if (initial_team_ids[i] < 0 || initial_team_ids[i] >= MAX_LOADED_TEAMS) {
                fprintf(stderr, "Error: initial_team_ids[%d]=%d out of range.\n", i, initial_team_ids[i]);
                return NULL;
            }
            for (int j = 0; j < i; j++) {
                if (initial_team_ids[j] == initial_team_ids[i]) {
                    fprintf(stderr, "Error: duplicate team ID %d in cup bracket.\n", initial_team_ids[i]);
                    return NULL;
                }
            }
        }
    }

    Cup* cup = (Cup*)malloc(sizeof(Cup));
    if (cup == NULL) {
        perror("Failed to allocate Cup");
        return NULL;
    }

    int rounds = 0;
    for (int n = num_teams; n > 1; n >>= 1) {
        rounds++;
    }

    cup->num_teams = num_teams;
    cup->wins_to_advance = wins_to_advance;
    cup->user_team_id = user_team_id;
    cup->innings_per_period = innings_per_period;
    cup->num_rounds = rounds;
    cup->num_matches = num_teams - 1;
    cup->current_day = 0;

    cup->matches = (CupMatch*)malloc(sizeof(CupMatch) * (size_t)cup->num_matches);
    if (cup->matches == NULL) {
        perror("Failed to allocate CupMatches");
        free(cup);
        return NULL;
    }

    // Initialize all matches
    for (int i = 0; i < cup->num_matches; ++i) {
        cup->matches[i].team_a_id = -1;
        cup->matches[i].team_b_id = -1;
        cup->matches[i].wins_a = 0;
        cup->matches[i].wins_b = 0;
        cup->matches[i].winner_id = CUP_MATCH_NO_WINNER;
        cup->matches[i].is_user_match = 0;
    }

    // Populate the initial round matches (last num_teams / 2 matches in the array)
    // For 8 teams, matches are indexed 0..6. Initial matches are 3,4,5,6.
    // Start index for initial round: num_matches - (num_teams / 2)
    // Skip this if initial_team_ids is NULL (used when loading from file)
    if (initial_team_ids != NULL) {
        int initial_round_start_idx = cup->num_matches - (cup->num_teams / 2);
        for (int i = 0; i < cup->num_teams / 2; ++i) {
            cup->matches[initial_round_start_idx + i].team_a_id = initial_team_ids[i * 2];
            cup->matches[initial_round_start_idx + i].team_b_id = initial_team_ids[i * 2 + 1];
        }
    }

    return cup;
}

void cup_shuffle_teams(TeamID* team_ids, int num_teams, unsigned int seed)
{
    if (team_ids == NULL || num_teams <= 1) return;

    // Use seeded RNG for deterministic shuffling
    unsigned int rng_state = seed;

    // Fisher-Yates shuffle algorithm with seeded RNG
    for (int i = num_teams - 1; i > 0; i--) {
        int j = seeded_rand(&rng_state, i + 1);
        TeamID temp = team_ids[i];
        team_ids[i] = team_ids[j];
        team_ids[j] = temp;
    }
}

void cup_destroy(Cup* cup)
{
    if (cup == NULL) {
        return;
    }
    free(cup->matches);
    free(cup);
}

int cup_save(const Cup* cup, const char* filename)
{
    if (cup == NULL || filename == NULL) {
        return -1;
    }

    FILE* fp = fopen(filename, "w");
    if (fp == NULL) {
        perror("Failed to open save file for writing");
        return -1;
    }

    fprintf(fp, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n");
    fprintf(
        fp,
        "<tournament num_teams=\"%d\" wins_to_advance=\"%d\" user_team_id=\"%d\" "
        "innings_per_period=\"%d\" current_day=\"%d\">\n",
        cup->num_teams, cup->wins_to_advance, cup->user_team_id, cup->innings_per_period, cup->current_day
    );
    fprintf(fp, "  <matches>\n");

    for (int i = 0; i < cup->num_matches; ++i) {
        const CupMatch* match = &cup->matches[i];
        fprintf(
            fp,
            "    <match index=\"%d\" team_a_id=\"%d\" team_b_id=\"%d\" wins_a=\"%d\" "
            "wins_b=\"%d\" winner_id=\"%d\" />\n",
            i, match->team_a_id, match->team_b_id, match->wins_a, match->wins_b, match->winner_id
        );
    }

    fprintf(fp, "  </matches>\n");
    fprintf(fp, "</tournament>\n");

    int had_error = ferror(fp);
    if (fclose(fp) != 0 || had_error) {
        return -1;
    }

    return 0;
}

Cup* cup_load(const char* filename)
{
    if (filename == NULL) {
        return NULL;
    }

    FILE* probe = fopen(filename, "rb");
    if (probe == NULL) {
        // Missing save slot is normal (empty slot).
        return NULL;
    }
    fclose(probe);

    XmlNode* root = xml_parse_file(filename);
    if (root == NULL) {
        fprintf(stderr, "Error: Failed to load XML from %s\n", filename);
        return NULL;
    }

    if (strcmp(root->tag, "tournament") != 0) {
        fprintf(stderr, "Error: Could not find <tournament> node in %s\n", filename);
        xml_free(root);
        return NULL;
    }

    int num_teams = xml_attr_int(root, "num_teams", 0);
    int wins_to_advance = xml_attr_int(root, "wins_to_advance", 0);
    int user_team_id = xml_attr_int(root, "user_team_id", -1);
    int innings_per_period = xml_attr_int(root, "innings_per_period", 4);
    int current_day = xml_attr_int(root, "current_day", 0);

    if (!is_power_of_two(num_teams) || num_teams < 2 || num_teams > CUP_MAX_TEAMS || wins_to_advance < 1 ||
        wins_to_advance > CUP_MAX_WINS_TO_ADVANCE || user_team_id < 0 || user_team_id >= MAX_LOADED_TEAMS ||
        innings_per_period < 1 || innings_per_period > CUP_MAX_INNINGS_PER_PERIOD || current_day < 0) {
        fprintf(stderr, "Error: Invalid tournament attributes in %s\n", filename);
        xml_free(root);
        return NULL;
    }

    Cup* cup = cup_create(num_teams, wins_to_advance, user_team_id, innings_per_period, NULL);
    if (cup == NULL) {
        xml_free(root);
        return NULL;
    }

    int max_days = cup->num_rounds * ((cup->wins_to_advance * 2) - 1);
    if (current_day >= max_days) {
        fprintf(stderr, "Error: Invalid current_day %d in %s\n", current_day, filename);
        cup_destroy(cup);
        xml_free(root);
        return NULL;
    }
    cup->current_day = current_day;

    const XmlNode* matches_node = xml_find_child(root, "matches");
    if (matches_node == NULL) {
        fprintf(stderr, "Error: Could not find <matches> node in %s\n", filename);
        cup_destroy(cup);
        xml_free(root);
        return NULL;
    }

    int seen[CUP_MAX_TEAMS - 1] = {0};
    for (const XmlNode* match_node = xml_find_child(matches_node, "match"); match_node != NULL;
         match_node = xml_next_sibling(match_node, "match")) {
        int index = xml_attr_int(match_node, "index", -1);
        if (index < 0 || index >= cup->num_matches || seen[index]) {
            fprintf(stderr, "Error: Invalid or duplicate match index %d in %s\n", index, filename);
            cup_destroy(cup);
            xml_free(root);
            return NULL;
        }
        seen[index] = 1;

        int team_a_id = xml_attr_int(match_node, "team_a_id", -1);
        int team_b_id = xml_attr_int(match_node, "team_b_id", -1);
        int wins_a = xml_attr_int(match_node, "wins_a", -1);
        int wins_b = xml_attr_int(match_node, "wins_b", -1);
        int winner_id = xml_attr_int(match_node, "winner_id", CUP_MATCH_NO_WINNER);

        int team_a_valid = (team_a_id == -1) || (team_a_id >= 0 && team_a_id < MAX_LOADED_TEAMS);
        int team_b_valid = (team_b_id == -1) || (team_b_id >= 0 && team_b_id < MAX_LOADED_TEAMS);
        int distinct_teams = (team_a_id == -1 || team_a_id != team_b_id);
        int wins_valid = (wins_a >= 0 && wins_a <= wins_to_advance) && (wins_b >= 0 && wins_b <= wins_to_advance) &&
                         !(wins_a == wins_to_advance && wins_b == wins_to_advance) &&
                         (team_a_id != -1 || wins_a == 0) && (team_b_id != -1 || wins_b == 0);
        int has_winning_score = (wins_a == wins_to_advance) || (wins_b == wins_to_advance);
        int winner_valid = (winner_id == CUP_MATCH_NO_WINNER && !has_winning_score) ||
                           (winner_id == team_a_id && team_a_id >= 0 && wins_a == wins_to_advance) ||
                           (winner_id == team_b_id && team_b_id >= 0 && wins_b == wins_to_advance);

        if (!team_a_valid || !team_b_valid || !distinct_teams || !wins_valid || !winner_valid) {
            fprintf(stderr, "Error: Invalid match %d attributes in %s\n", index, filename);
            cup_destroy(cup);
            xml_free(root);
            return NULL;
        }

        CupMatch* match = &cup->matches[index];
        match->team_a_id = team_a_id;
        match->team_b_id = team_b_id;
        match->wins_a = wins_a;
        match->wins_b = wins_b;
        match->winner_id = winner_id;
    }

    for (int i = 0; i < cup->num_matches; i++) {
        if (!seen[i]) {
            fprintf(stderr, "Error: Missing match %d in %s\n", i, filename);
            cup_destroy(cup);
            xml_free(root);
            return NULL;
        }
    }

    xml_free(root);
    return cup;
}

int cup_get_user_match_index(const Cup* cup)
{
    if (cup == NULL) return -1;

    for (int i = 0; i < cup->num_matches; ++i) {
        const CupMatch* match = &cup->matches[i];
        if (match->winner_id == CUP_MATCH_NO_WINNER) {
            if (match->team_a_id == cup->user_team_id || match->team_b_id == cup->user_team_id) {
                return i;
            }
        }
    }
    return -1;
}

// Helper to get the parent match index
// In a binary tree stored as an array, the parent of node i is at floor((i-1)/2)
static int get_parent_match_index(int child_match_index)
{
    if (child_match_index == 0) { // Final match has no parent
        return -1;
    }
    return (child_match_index - 1) / 2;
}

void cup_update_match_result(Cup* cup, int match_index, TeamID winner_team_id)
{
    if (cup == NULL || match_index < 0 || match_index >= cup->num_matches) {
        fprintf(stderr, "Error: Invalid cup or match_index in cup_update_match_result.\n");
        return;
    }

    CupMatch* match = &cup->matches[match_index];

    if (match->winner_id != CUP_MATCH_NO_WINNER) {
        fprintf(
            stderr, "Warning: Match %d already has a winner (%d). Ignoring result.\n", match_index, match->winner_id
        );
        return;
    }

    if (match->team_a_id == winner_team_id) {
        match->wins_a++;
    } else if (match->team_b_id == winner_team_id) {
        match->wins_b++;
    } else {
        fprintf(
            stderr, "Error: Winner team ID %d does not match teams in match %d (%d vs %d).\n", winner_team_id,
            match_index, match->team_a_id, match->team_b_id
        );
        return;
    }

    TeamID match_winner_id = CUP_MATCH_NO_WINNER;
    if (match->wins_a >= cup->wins_to_advance) {
        match_winner_id = match->team_a_id;
    } else if (match->wins_b >= cup->wins_to_advance) {
        match_winner_id = match->team_b_id;
    }

    if (match_winner_id != CUP_MATCH_NO_WINNER) {
        match->winner_id = match_winner_id;

        // Promote the winner to the parent match
        int parent_match_index = get_parent_match_index(match_index);
        if (parent_match_index != -1) {
            CupMatch* parent_match = &cup->matches[parent_match_index];

            // Determine if this match was the left or right child of the parent
            if (match_index == (2 * parent_match_index + 1)) { // Left child
                parent_match->team_a_id = match_winner_id;
            } else if (match_index == (2 * parent_match_index + 2)) { // Right child
                parent_match->team_b_id = match_winner_id;
            } else {
                fprintf(
                    stderr, "Error: Match %d is not a child of parent %d. Logic error.\n", match_index,
                    parent_match_index
                );
            }
        }
    }
}

// =============================================================================
// Day/Schedule System Helpers
// =============================================================================

// Get which round a match belongs to
static int get_match_round(const Cup* cup, int match_index)
{
    // Round 0: match 0
    // Round 1: matches 1-2
    // Round 2: matches 3-6
    // Round R: matches from (2^R - 1) to (2^(R+1) - 2)
    for (int round = 0; round < cup->num_rounds; round++) {
        int round_start = (1 << round) - 1;
        int round_end = (1 << (round + 1)) - 2;
        if (match_index >= round_start && match_index <= round_end) {
            return round;
        }
    }
    return -1;
}

// Calculate the day range for a match based on its round.
// All matches in a round run in parallel, so each round occupies one
// consecutive block of days_per_match = (2 * wins_to_advance - 1) days.
static int get_match_start_day(const Cup* cup, int match_index)
{
    int round = get_match_round(cup, match_index);
    if (round < 0) return -1;

    int days_per_match = (cup->wins_to_advance * 2) - 1;
    int rounds_before = (cup->num_rounds - 1) - round;
    return rounds_before * days_per_match;
}

void cup_get_matches_for_day(const Cup* cup, int day, int* out_match_indices, int max_out, int* out_count)
{
    if (out_count == NULL) return;
    *out_count = 0;
    if (cup == NULL || out_match_indices == NULL || max_out <= 0) {
        return;
    }

    int days_per_match = (cup->wins_to_advance * 2) - 1;

    // Check each match to see if it's scheduled for this day
    for (int i = 0; i < cup->num_matches; i++) {
        if (*out_count >= max_out) break;

        CupMatch* match = &cup->matches[i];

        // Skip if match doesn't have both teams yet
        if (match->team_a_id == -1 || match->team_b_id == -1) {
            continue;
        }

        // Skip if match is already decided
        if (match->winner_id != -1) {
            continue;
        }

        int match_start_day = get_match_start_day(cup, i);
        int match_end_day = match_start_day + days_per_match - 1;

        // Check if current day is in this match's scheduled range
        if (day >= match_start_day && day <= match_end_day) {
            // Also check if we haven't exceeded wins needed
            int games_played = match->wins_a + match->wins_b;
            int day_offset = day - match_start_day;

            // Only schedule a game if we haven't played too many already
            if (day_offset == games_played) {
                out_match_indices[*out_count] = i;
                (*out_count)++;
            }
        }
    }
}

int cup_is_finished(const Cup* cup)
{
    return cup != NULL && cup->num_matches > 0 && cup->matches[0].winner_id != CUP_MATCH_NO_WINNER;
}

void cup_finish_day(Cup* cup, const TeamData* team_data, int num_teams, unsigned int* rng_seed)
{
    if (cup == NULL) return;

    int match_indices[CUP_MAX_DAY_MATCHES];
    int match_count = 0;
    cup_get_matches_for_day(cup, cup->current_day, match_indices, CUP_MAX_DAY_MATCHES, &match_count);
    for (int i = 0; i < match_count; i++) {
        const CupMatch* match = &cup->matches[match_indices[i]];
        if (match->team_a_id == cup->user_team_id || match->team_b_id == cup->user_team_id) continue;
        TeamID winner = cup_simulate_ai_match(match->team_a_id, match->team_b_id, team_data, num_teams, rng_seed);
        cup_update_match_result(cup, match_indices[i], winner);
    }
    cup_advance_to_next_match_day(cup);
}

void cup_advance_to_next_match_day(Cup* cup)
{
    if (cup == NULL || cup_is_finished(cup)) return;

    int days_per_match = (cup->wins_to_advance * 2) - 1;
    int max_day = cup->num_rounds * days_per_match;

    // Skip empty days until we find a day with scheduled matches, bounded by max_day
    int match_indices[CUP_MAX_DAY_MATCHES];
    int match_count = 0;

    for (int next_day = cup->current_day + 1; next_day < max_day; next_day++) {
        cup_get_matches_for_day(cup, next_day, match_indices, CUP_MAX_DAY_MATCHES, &match_count);
        if (match_count > 0) {
            cup->current_day = next_day;
            return;
        }
    }
}

void cup_team_stat_averages(const TeamData* team, float* out_avg_speed, float* out_avg_power)
{
    float avg_speed = 0.0f;
    float avg_power = 0.0f;
    if (team != NULL && team->players != NULL && team->num_players > 0) {
        int speed_sum = 0;
        int power_sum = 0;
        for (int i = 0; i < team->num_players; i++) {
            speed_sum += team->players[i].speed;
            power_sum += team->players[i].power;
        }
        avg_speed = (float)speed_sum / (float)team->num_players;
        avg_power = (float)power_sum / (float)team->num_players;
    }
    if (out_avg_speed != NULL) *out_avg_speed = avg_speed;
    if (out_avg_power != NULL) *out_avg_power = avg_power;
}

float cup_team_win_probability(const TeamData* team_a, const TeamData* team_b)
{
    if (team_a == NULL || team_b == NULL || team_a->players == NULL || team_b->players == NULL ||
        team_a->num_players <= 0 || team_b->num_players <= 0) {
        return 0.5f;
    }

    float speed_a = 0.0f, power_a = 0.0f;
    float speed_b = 0.0f, power_b = 0.0f;
    cup_team_stat_averages(team_a, &speed_a, &power_a);
    cup_team_stat_averages(team_b, &speed_b, &power_b);

    // Scale average per-player combined rating to a 12-player roster so a 4-point tier gap
    // yields ~65% win probability and an 8-point gap yields ~77%, keeping upsets alive.
    double diff = (double)((speed_a + power_a) - (speed_b + power_b)) * 12.0;
    double prob = 1.0 / (1.0 + exp(-0.15 * diff));
    if (prob < 0.05) prob = 0.05;
    if (prob > 0.95) prob = 0.95;
    return (float)prob;
}

TeamID cup_simulate_ai_match(
    TeamID team_a_id, TeamID team_b_id, const TeamData* team_data, int num_teams, unsigned int* rng_seed
)
{
    const TeamData* team_a =
        (team_data != NULL && team_a_id >= 0 && team_a_id < num_teams) ? &team_data[team_a_id] : NULL;
    const TeamData* team_b =
        (team_data != NULL && team_b_id >= 0 && team_b_id < num_teams) ? &team_data[team_b_id] : NULL;
    float prob_a = cup_team_win_probability(team_a, team_b);
    // seeded_rand produces a uniform 15-bit value in [0, 32767] (2^15). Using a power-of-two
    // range avoids modulo bias so equal-rating matchups are exact 50/50.
    const int roll_scale = 32768;
    int threshold = (int)(prob_a * (float)roll_scale + 0.5f);
    int roll = seeded_rand(rng_seed, roll_scale);
    return (roll < threshold) ? team_a_id : team_b_id;
}
