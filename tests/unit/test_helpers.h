#ifndef TEST_HELPERS_H
#define TEST_HELPERS_H

#include <stdio.h>
#include <string.h>
#include <math.h>
#include "game_record.h"

static inline void
test_record_score(GameRecord* record, const Scoreboard* scoreboard, int first_inning, int runs0, int runs1)
{
    Scoreboard start = *scoreboard;
    start.inning = first_inning;
    game_record_open_phase(record, &start);
    RecordPhase* phase = &record->phases[record->phase_count - 1];
    phase->runs[0] = phase->first_batting_side == 0 ? runs0 : runs1;
    phase->runs[1] = phase->first_batting_side == 0 ? runs1 : runs0;
}

static inline void test_record_completed_score(GameRecord* record, int period, int runs0, int runs1)
{
    Scoreboard start = {.period = period};
    for (int side = 0; side < 2; side++)
        for (int place = 0; place < ROSTER_SIZE; place++)
            start.teams[side].batter_order[place] = place;
    test_record_score(record, &start, 0, runs0, runs1);
    game_record_close_half_inning(record, &(Scoreboard){.period = period, .inning = 1});
    game_record_finish_phase(record, &start);
}

// Simple test framework macros
#define TEST_PASSED 0
#define TEST_FAILED 1

extern int tests_run;
extern int tests_failed;

#define RUN_TEST(test_func)                                                                                            \
    do {                                                                                                               \
        printf("Running: %s ... ", #test_func);                                                                        \
        tests_run++;                                                                                                   \
        if (test_func() == TEST_PASSED) {                                                                              \
            printf("PASSED\n");                                                                                        \
        } else {                                                                                                       \
            printf("FAILED\n");                                                                                        \
            tests_failed++;                                                                                            \
        }                                                                                                              \
    } while (0)

#define ASSERT(condition, message)                                                                                     \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("\n  Assertion failed: %s\n  %s:%d\n", message, __FILE__, __LINE__);                                \
            return TEST_FAILED;                                                                                        \
        }                                                                                                              \
    } while (0)

#define ASSERT_EQ(expected, actual, message)                                                                           \
    do {                                                                                                               \
        if ((expected) != (actual)) {                                                                                  \
            printf(                                                                                                    \
                "\n  Assertion failed: %s\n  Expected: %d, Got: %d\n  %s:%d\n", message, (int)(expected),              \
                (int)(actual), __FILE__, __LINE__                                                                      \
            );                                                                                                         \
            return TEST_FAILED;                                                                                        \
        }                                                                                                              \
    } while (0)

#define ASSERT_NE(expected, actual, message)                                                                           \
    do {                                                                                                               \
        if ((expected) == (actual)) {                                                                                  \
            printf(                                                                                                    \
                "\n  Assertion failed: %s\n  Expected not: %d, Got: %d\n  %s:%d\n", message, (int)(expected),          \
                (int)(actual), __FILE__, __LINE__                                                                      \
            );                                                                                                         \
            return TEST_FAILED;                                                                                        \
        }                                                                                                              \
    } while (0)

#define ASSERT_STR_EQ(expected, actual, message)                                                                       \
    do {                                                                                                               \
        if (strcmp((expected), (actual)) != 0) {                                                                       \
            printf(                                                                                                    \
                "\n  Assertion failed: %s\n  Expected: \"%s\", Got: \"%s\"\n  %s:%d\n", message, (expected), (actual), \
                __FILE__, __LINE__                                                                                     \
            );                                                                                                         \
            return TEST_FAILED;                                                                                        \
        }                                                                                                              \
    } while (0)

#define ASSERT_NOT_NULL(ptr, message) ASSERT((ptr) != NULL, message)
#define ASSERT_TRUE(condition, message) ASSERT((condition), message)

#define ASSERT_FLOAT_EQ(expected, actual, epsilon, message)                                                            \
    do {                                                                                                               \
        if (!(fabs((double)(expected) - (double)(actual)) < (double)(epsilon))) {                                      \
            printf(                                                                                                    \
                "\n  Assertion failed: %s\n  Expected: %f (±%f), Got: %f\n  %s:%d\n", message, (double)(expected),     \
                (double)(epsilon), (double)(actual), __FILE__, __LINE__                                                \
            );                                                                                                         \
            return TEST_FAILED;                                                                                        \
        }                                                                                                              \
    } while (0)

#endif /* TEST_HELPERS_H */
