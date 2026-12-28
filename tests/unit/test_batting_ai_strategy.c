#include "test_helpers.h"
#include "rules_state.h"
#include "batting_ai_strategy.h"

int test_should_change_batter(void)
{
    // Empty field: prefer fast leadoff runner
    ASSERT_EQ(0, should_change_batter(AI_FIELD_EMPTY, 0, 3), "Empty, Fast -> keep");
    ASSERT_EQ(1, should_change_batter(AI_FIELD_EMPTY, 0, 2), "Empty, Slow -> change");

    // Scoring position: prefer power hitter
    ASSERT_EQ(0, should_change_batter(AI_FIELD_SCORING, 3, 0), "Scoring, Power -> keep");
    ASSERT_EQ(1, should_change_batter(AI_FIELD_SCORING, 2, 0), "Scoring, LowPower -> change");

    // Runner on 1st: prefer power hitter
    ASSERT_EQ(0, should_change_batter(AI_FIELD_FIRST_OCCUPIED, 3, 0), "First, Power -> keep");
    ASSERT_EQ(1, should_change_batter(AI_FIELD_FIRST_OCCUPIED, 2, 0), "First, LowPower -> change");

    return TEST_PASSED;
}

int test_should_accept_free_walk_contest_last_pair_trailing_by_two(void)
{
    // Normal play and super inning always accept.
    ASSERT_EQ(1, should_accept_free_walk(0, 7, 0, 5, 0, 2), "normal play accepts free walk");
    ASSERT_EQ(1, should_accept_free_walk(3, 1, 0, 5, 0, 2), "super inning accepts free walk");

    // Contest: top half (even inning 0) accepts even on the last pair.
    ASSERT_EQ(1, should_accept_free_walk(4, 0, 4, 5, 0, 2), "contest top half accepts on last pair");

    // Contest: bottom half (odd inning 1), earlier pair accepts even when trailing by 2.
    ASSERT_EQ(1, should_accept_free_walk(4, 1, 3, 5, 0, 2), "contest bottom half earlier pair accepts");

    // Contest: bottom half, last pair — trailing by 1, tied, or leading accepts (1 run ties or wins).
    ASSERT_EQ(1, should_accept_free_walk(4, 1, 4, 5, 1, 2), "contest last pair trailing by 1 accepts to tie");
    ASSERT_EQ(1, should_accept_free_walk(4, 1, 4, 5, 2, 2), "contest last pair tied accepts to win");

    // Contest: bottom half, last pair, trailing by 2 — accepting 1 run loses the match; must decline.
    ASSERT_EQ(0, should_accept_free_walk(4, 1, 4, 5, 0, 2), "contest last pair trailing by 2 declines");
    ASSERT_EQ(0, should_accept_free_walk(4, 3, 2, 3, 1, 3), "extra-round 3-pair last pair trailing by 2 declines");

    return TEST_PASSED;
}
