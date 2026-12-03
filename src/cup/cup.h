#ifndef CUP_H
#define CUP_H

#include "team_data.h"

typedef int TeamID;

#define CUP_MATCH_NO_WINNER ((TeamID) - 1)
#define CUP_MAX_TEAMS 16
#define CUP_MAX_DAY_MATCHES (CUP_MAX_TEAMS / 2)
#define CUP_MAX_WINS_TO_ADVANCE 16
#define CUP_MAX_INNINGS_PER_PERIOD 100

typedef struct _CupMatch {
    TeamID team_a_id;
    TeamID team_b_id;
    int wins_a;
    int wins_b;
    TeamID winner_id; // ID of the winning team, or CUP_MATCH_NO_WINNER if undecided.
    int is_user_match;
} CupMatch;

typedef struct _Cup {
    int num_teams;
    int wins_to_advance;
    TeamID user_team_id;
    int num_rounds;
    int num_matches;
    int innings_per_period;
    int current_day;
    CupMatch* matches;
} Cup;

// New API function prototypes
Cup* cup_create(
    int num_teams, int wins_to_advance, TeamID user_team_id, int innings_per_period, const TeamID* initial_team_ids
);
void cup_shuffle_teams(TeamID* team_ids, int num_teams, unsigned int seed);
void cup_destroy(Cup* cup);
int cup_save(const Cup* cup, const char* filename);
Cup* cup_load(const char* filename);
void cup_update_match_result(Cup* cup, int match_index, TeamID winner_team_id);
int cup_get_user_match_index(const Cup* cup);

// Day/schedule helpers
int cup_is_finished(const Cup* cup);
void cup_get_matches_for_day(const Cup* cup, int day, int* out_match_indices, int max_out, int* out_count);
void cup_advance_to_next_match_day(Cup* cup);
// Plays out the current day: every match today without the user's team is simulated by rating, then
// the cup moves to its next match day. The user's own result, if they played, is recorded first.
void cup_finish_day(Cup* cup, const TeamData* team_data, int num_teams, unsigned int* rng_seed);

// Team rating and rating-weighted AI Cup match simulation helpers (pure).
void cup_team_stat_averages(const TeamData* team, float* out_avg_speed, float* out_avg_power);
float cup_team_win_probability(const TeamData* team_a, const TeamData* team_b);
TeamID cup_simulate_ai_match(
    TeamID team_a_id, TeamID team_b_id, const TeamData* team_data, int num_teams, unsigned int* rng_seed
);

#endif /* CUP_H */
