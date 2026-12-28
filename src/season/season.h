#ifndef SEASON_H
#define SEASON_H

// Pure, GL-free unified competition engine supporting both Superpesis Season (regular season
// with 3-2-1-0 points, official tie-breakers, authentic semifinal re-seeding, bronze match, and
// lyödyt/tuodut stats) and fast Playoffs-only knockout brackets (2, 4, or 8 clubs).
// Snapshots participating clubs inside the Season and its XML save file so editing clubs in the
// catalog never corrupts an ongoing competition.

#include "platform.h"
#include "team_data.h"
#include "tick_outputs.h"

#define SEASON_ID_MAX RECORD_ID_MAX
#define SEASON_MAX_CLUBS 32
#define SEASON_NEW_CLUB_LIMIT 12
#define SEASON_MAX_PLAYERS (PLAYERS_IN_TEAM + JOKER_COUNT)
#define SEASON_MAX_PLAYOFF_SERIES 8
#define SEASON_MAX_SERIES_GAMES 5
#define SEASON_MAX_DAY_MATCHES (SEASON_MAX_CLUBS / 2)

// How the game itself plays, measured on whole AI-vs-AI matches: the runs a team scores in an inning (a super inning is
// one), and in a home-run contest. The matches the user does not play score at these rates, so the table reads as the
// user's own matches do. The sim tier plays the game again and fails when it parts from them: a change to the AI names
// these two numbers to measure anew.
#define SEASON_RUNS_PER_TEAM_INNING 0.60f
#define SEASON_RUNS_PER_TEAM_CONTEST 2.0f

// Fixed named slots in Season.series[SEASON_MAX_PLAYOFF_SERIES]
enum {
    SEASON_SERIES_QF0 = 0,
    SEASON_SERIES_QF1 = 1,
    SEASON_SERIES_QF2 = 2,
    SEASON_SERIES_QF3 = 3,
    SEASON_SERIES_SF0 = 4,
    SEASON_SERIES_SF1 = 5,
    SEASON_SERIES_BRONZE = 6,
    SEASON_SERIES_FINAL = 7,
};

typedef enum {
    SEASON_PRESET_SHORT,
    SEASON_PRESET_LONG,
    SEASON_PRESET_PLAYOFFS,
    SEASON_PRESET_CUSTOM,
    SEASON_PRESET_COUNT,
} SeasonPreset;

// Values are persisted in the Season save.
typedef enum {
    SEASON_REGULAR_NONE = 0,
    SEASON_REGULAR_ONCE = 1,
    SEASON_REGULAR_TWICE = 2,
    SEASON_REGULAR_SHORTENED = 3,
} SeasonRegularFormat;

typedef enum {
    SEASON_PHASE_REGULAR = 0,
    SEASON_PHASE_PLAYOFFS = 1,
    SEASON_PHASE_FINISHED = 2,
} SeasonPhase;

typedef enum {
    SEASON_DECIDED_REGULATION = 0, // 2-0 or 1-0 in periods (3 pts / 0 pts)
    SEASON_DECIDED_SUPER = 1, // 2-1s super inning (2 pts / 1 pt)
    SEASON_DECIDED_CONTEST = 2, // 2-1k home-run contest (2 pts / 1 pt)
} SeasonDecidedIn;

typedef struct {
    SeasonRegularFormat regular_format;
    int playoff_teams; // 2, 4, or 8
    int wins_to_advance; // 1 (Bo1), 2 (Bo3), or 3 (Bo5)
    int innings_per_period; // 1, 2, or 4
} SeasonConfig;

typedef struct {
    int club_a; // Index into Season.clubs (home), or -1 if bye/TBD
    int club_b; // Index into Season.clubs (away), or -1 if bye/TBD
    int played; // 0 = upcoming, 1 = finished
    int winner; // 0 (club_a) or 1 (club_b), -1 if unplayed
    GameRecord record; // in home/away order, as this fixture was played
} SeasonMatch;

typedef struct {
    int p0_runs[2];
    int p1_runs[2];
    int super_runs[2];
    int contest_runs[2];
    int winner; // 0 or 1
    SeasonDecidedIn decided_in;
} SeasonMatchResult;

typedef struct {
    int active; // 1 if this series exists in the current bracket
    int club_a; // Higher-seeded club index (or -1 while TBD)
    int club_b; // Lower-seeded club index (or -1 while TBD)
    int seed_a; // 1-based seed (0 if unseeded)
    int seed_b; // 1-based seed (0 if unseeded)
    int wins_needed; // wins_to_advance for QF/SF/Final; 1 for Bronze match
    int wins_a;
    int wins_b;
    int winner_club; // club index or -1
    int loser_club; // club index or -1
    int num_games; // games played so far in this series (0..SEASON_MAX_SERIES_GAMES)
    SeasonMatch games[SEASON_MAX_SERIES_GAMES];
} PlayoffSeries;

typedef struct {
    int kunnarit; // K: his kunnarit, each a run of his own hit
    int lyodyt; // L: the other runs he batted in
    int tuodut; // T: the runs he brought home
    int matches;
} SeasonPlayerStat;

typedef struct {
    int club_index;
    int played; // O
    int wins; // V
    int losses; // H
    int wins_3p; // 3p
    int wins_2p; // 2p
    int losses_1p; // 1p
    int losses_0p; // 0p
    int periods_for;
    int periods_against;
    int runs_for; // Regulation periods 0+1 runs scored
    int runs_against; // Regulation periods 0+1 runs conceded
    int points; // P
} SeasonStandingRow;

typedef struct {
    int is_playoff; // 0 = regular season match, 1 = playoff series game
    int index; // regular match flat index OR series slot (0..7)
    int club_a;
    int club_b;
    int seed_a;
    int seed_b;
    int wins_a;
    int wins_b;
    int wins_needed;
} SeasonScheduledSlot;

typedef struct {
    int club_a; // home
    int club_b; // away
    const SeasonMatch* result; // the match as it was played, or NULL while it is to come
} SeasonDayMatch;

// A day of the season: a regular round, or one game of every playoff series still going in its stage.
typedef struct {
    int playoff_step; // as Season.playoff_round_step, or -1 for a regular round
    int number; // which regular round, or which game of the stage's series, from 0
    int count;
    SeasonDayMatch matches[SEASON_MAX_DAY_MATCHES];
} SeasonDay;

typedef struct {
    int club_index;
    int player_index;
    int kunnarit;
    int lyodyt;
    int tuodut;
    int matches;
} SeasonLeaderboardEntry;

typedef struct _Season {
    char id[SEASON_ID_MAX]; // 128-bit random id ("s<32 hex>") or migrated legacy numeric string; never empty
    unsigned int draw_seed; // never 0: tie-break draw seed, independent of file/sync order
    long long updated_at; // Unix epoch seconds when last created or updated
    FileWriteStatus save_status; // how its last save went; never saved itself
    SeasonConfig config;
    int num_clubs;
    int user_club; // Index into Season.clubs
    TeamData* clubs; // Deep-copied club snapshots [0..num_clubs-1]
    int draw_rank[SEASON_MAX_CLUBS]; // Last tie-break by club, derived from the saved Season id

    SeasonPhase phase;
    int current_round; // 0..num_regular_rounds-1 while in regular season
    int num_regular_rounds;
    int games_per_round;
    SeasonMatch* regular_matches; // [num_regular_rounds * games_per_round]

    int playoff_seeds[8]; // 1..playoff_teams club indices (-1 before playoffs start)
    PlayoffSeries series[SEASON_MAX_PLAYOFF_SERIES];
    int playoff_round_step; // Current playoff stage index: 0=QF, 1=SF, 2=Finals+Bronze

    int gold_club;
    int silver_club;
    int bronze_club;

    SeasonPlayerStat stats[SEASON_MAX_CLUBS][SEASON_MAX_PLAYERS];
} Season;

// Build a validated preset configuration adapted to `available_clubs`.
SeasonConfig season_config_for_preset(SeasonPreset preset, int available_clubs);
int season_field_size(const SeasonConfig* config, int available_clubs);
// Shortened is unavailable below six clubs (returns zero).
int season_regular_games_per_club(SeasonRegularFormat format, int num_clubs);

// Create a new Season or Playoffs-only competition, snapshotting the selected clubs.
// `selected_indices`: array of `num_selected` indices into `catalog`. If NULL, uses all clubs (up to SEASON_MAX_CLUBS).
// `user_selected_pos`: index into `selected_indices` (0..num_selected-1) identifying the user's club.
Season* season_create(
    const SeasonConfig* config, const TeamData* catalog, int catalog_count, const int* selected_indices,
    int num_selected, int user_selected_pos, unsigned int* rng_seed
);

void season_destroy(Season* season);

// Deep-copy `src` with a fresh 128-bit season identity ("Keep a copy"). Returns NULL on failure.
Season* season_clone_copy(const Season* src);

// Constructs `<profile/seasons>/<season_id>.xml`. Returns 0 on success, 1 on failure.
int season_record_path(char* out, size_t max_len, const char* season_id);

// Updates `season->updated_at` and writes `profile/seasons/<id>.xml` atomically. The season remembers how it went, so
// the Hub can say so whoever saved it.
FileWriteStatus season_autosave(Season* season);
FileWriteStatus season_save_status(const Season* season);
// season_save as the record writer platform.h asks for.
int season_write_record(const void* season, const char* filename);

int season_is_finished(const Season* season);

// Compute regular-season standings sorted by official Superpesis tie-breakers:
// P -> 3p -> period diff -> regulation run diff -> runs scored -> points among tied clubs -> Season draw.
void season_compute_standings(const Season* season, SeasonStandingRow* out_rows);

// List all unplayed matches scheduled for the current matchday (regular round or active playoff stage).
int season_get_todays_matches(const Season* season, SeasonScheduledSlot* out_slots, int max_out);

// The season's days in order: the regular rounds, then each playoff day once its clubs are known. `day` runs from 0 to
// one under the count.
int season_day_count(const Season* season);
SeasonDay season_day(const Season* season, int day);
// The first day with a match still to play, or the last day once every match is played.
int season_today(const Season* season);

// Locate the user's unplayed match for today, if any. Returns 1 if found, 0 otherwise.
int season_find_user_match_today(const Season* season, SeasonScheduledSlot* out_slot);

// Record a completed match result (real played or simulated) and add its record's player lines to the season's.
void season_record_match(Season* season, const SeasonScheduledSlot* slot, int winner, const GameRecord* record);

// Simulate all remaining unplayed matches of today (realistic period scores + player stats) and advance.
// `played_today` is the user's own match when they played it and its result is already recorded, else NULL: a
// playoff series has one game a day, and that was its game.
void season_finish_day(Season* season, const SeasonScheduledSlot* played_today, unsigned int* rng_seed);

// 1 when the match in `slot`, won by its side `winner_side` (0 = club_a, 1 = club_b), wins the final series and so
// crowns the season's champions; 0 for any other match or result. Reads the season before the result is recorded.
int season_match_crowns_champions(const Season* season, const SeasonScheduledSlot* slot, int winner_side);

SeasonMatchResult season_match_result(const SeasonMatch* match);
void season_result_periods_won(const SeasonMatchResult* result, int periods_won[2]);

// Top batters (sorted by K+T desc, then K desc) and top runners (sorted by Tuodut desc).
int season_get_top_batters(const Season* season, SeasonLeaderboardEntry* out, int max_out);
int season_get_top_runners(const Season* season, SeasonLeaderboardEntry* out, int max_out);

// The best player of club `club` this season by the Superpesis tehotilasto: kunnarit + lyödyt + tuodut (K+L+T).
// Ties go to more kunnarit, then to the earlier roster slot. Returns his roster index, or -1 for no such club.
int season_best_player(const Season* season, int club);

// Self-contained XML save/load (includes snapshotted club rosters & kits, schedule, playoffs, and stats).
int season_save(const Season* season, const char* filename);
typedef enum {
    SEASON_LOAD_MISSING,
    SEASON_LOAD_OK,
    SEASON_LOAD_INVALID,
    SEASON_LOAD_UNSUPPORTED,
} SeasonLoadStatus;
Season* season_load(const char* filename, SeasonLoadStatus* status);

// Pure team rating helper (shared with UI scout cards & AI match simulation).
void season_team_stat_averages(const TeamData* team, float* out_avg_speed, float* out_avg_power);

#endif /* SEASON_H */
