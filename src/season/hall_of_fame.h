#ifndef HALL_OF_FAME_H
#define HALL_OF_FAME_H

/*
 * The Hall of Fame: every finished Season's champions, stored as one file per title
 * (`profile/champions/<season-id>.xml`, schema version 1).
 *
 * Each record is keyed by its season's identity, so opening the ceremony again or re-finishing
 * the same season overwrites that title cleanly without creating duplicates. A club's titles
 * (its stars) are counted by the club's catalog id, so renaming a club keeps its stars.
 */

#include "platform.h"
#include "season.h"

#define HALL_OF_FAME_MAX 99
#define HALL_OF_FAME_TEXT 48

typedef struct {
    char season_id[SEASON_ID_MAX];
    long long crowned_at; // Unix epoch seconds for chronological ordering across separate title files
    char club_id[HALL_OF_FAME_TEXT]; // the champions' catalog id, which their stars are counted by
    char club_name[HALL_OF_FAME_TEXT];
    char runner_up_name[HALL_OF_FAME_TEXT];
    int final_wins; // the final series, the champions' games first
    int final_losses;
    int user_club; // 1 when the champions were the user's own club
    char best_player[HALL_OF_FAME_TEXT]; // the champions' best by the tehotilasto, K+L+T
    int best_kunnarit;
    int best_lyodyt;
    int best_tuodut;
} HallOfFameEntry;

// Oldest first; past HALL_OF_FAME_MAX the oldest row makes way.
typedef struct {
    int count;
    HallOfFameEntry entries[HALL_OF_FAME_MAX];
} HallOfFame;

// Build a title entry from a finished Season. Returns 1 on success, 0 if unfinished.
int hall_of_fame_entry_from_season(const Season* season, HallOfFameEntry* out);

// Record a finished season's champions into an in-memory Hall. Returns 1 when changed, 0 otherwise.
int hall_of_fame_record(HallOfFame* hall, const Season* season);

// How many titles the club with catalog id `club_id` has won: its stars.
int hall_of_fame_titles(const HallOfFame* hall, const char* club_id);

// Per-title directory store (`profile/champions/<season-id>.xml`).
// `hall_of_fame_load_dir` loads every valid `<champion version="1">` file, oldest first.
// Missing directory yields an empty Hall and returns 0; corrupt/unsupported files return -1.
int hall_of_fame_load_dir(HallOfFame* hall, const char* dir_path);
FileWriteStatus hall_of_fame_save_entry_to_dir(const HallOfFameEntry* entry, const char* dir_path);
// Writes one HallOfFameEntry: the record writer platform.h asks for.
int hall_of_fame_write_entry(const void* entry, const char* filename);

// Legacy single-file Hall reader/writer (used for migrating legacy hall_of_fame.xml and unit tests).
int hall_of_fame_load(HallOfFame* hall, const char* path);
int hall_of_fame_save(const HallOfFame* hall, const char* path);

#endif /* HALL_OF_FAME_H */
