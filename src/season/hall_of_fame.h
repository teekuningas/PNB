#ifndef HALL_OF_FAME_H
#define HALL_OF_FAME_H

/*
 * The Hall of Fame: every finished Season's champions, kept on this machine across seasons.
 *
 * Each row is written from the season that crowned them, the moment its champions' ceremony opens. It is keyed by the
 * season's identity, so opening the ceremony again, or finishing the same season again from a save, rewrites that
 * season's row instead of adding one. A club's titles (its stars) are counted by the club's catalog id, so a club
 * renamed in the editor keeps them. Pure apart from its file: load, record, save.
 */

#include "season.h"

#define HALL_OF_FAME_MAX 99
#define HALL_OF_FAME_TEXT 48

typedef struct {
    unsigned int season_id;
    char club_id[HALL_OF_FAME_TEXT]; // the champions' catalog id, which their stars are counted by
    char club_name[HALL_OF_FAME_TEXT];
    char runner_up_name[HALL_OF_FAME_TEXT];
    int final_wins; // the final series, the champions' games first
    int final_losses;
    int user_club; // 1 when the champions were the user's own club
    char best_player[HALL_OF_FAME_TEXT]; // the champions' best by the tehotilasto, K+L+T
    int best_kunnarit;
    int best_tavalliset;
    int best_tuodut;
} HallOfFameEntry;

// Oldest first; past HALL_OF_FAME_MAX the oldest row makes way.
typedef struct {
    int count;
    HallOfFameEntry entries[HALL_OF_FAME_MAX];
} HallOfFame;

// Record a finished season's champions: a new row, or the season's own row rewritten. Returns 1 when the Hall changed,
// 0 when the season has no champions yet or its row already says the same.
int hall_of_fame_record(HallOfFame* hall, const Season* season);

// How many titles the club with catalog id `club_id` has won: its stars.
int hall_of_fame_titles(const HallOfFame* hall, const char* club_id);

// Read the Hall from `path`. A missing file is an empty Hall; returns -1 only for a file that is not a Hall of Fame.
int hall_of_fame_load(HallOfFame* hall, const char* path);
int hall_of_fame_save(const HallOfFame* hall, const char* path);

#endif /* HALL_OF_FAME_H */
