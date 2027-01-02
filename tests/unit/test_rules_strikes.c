#include "test_helpers.h"
#include "rules_strikes.h"

int test_determine_pitch_result_strike_and_ball_boundaries(void)
{
    const float plate = 0.6f;

    ASSERT_EQ(PITCH_RESULT_STRIKE, determine_pitch_result(0.0f, plate), "center of plate is a strike");
    ASSERT_EQ(PITCH_RESULT_STRIKE, determine_pitch_result(0.299f, plate), "just inside right edge is a strike");
    ASSERT_EQ(PITCH_RESULT_STRIKE, determine_pitch_result(-0.299f, plate), "just inside left edge is a strike");

    ASSERT_EQ(PITCH_RESULT_BALL, determine_pitch_result(0.3f, plate), "exact right edge is outside strict strike zone");
    ASSERT_EQ(PITCH_RESULT_BALL, determine_pitch_result(-0.3f, plate), "exact left edge is outside strict strike zone");
    ASSERT_EQ(PITCH_RESULT_BALL, determine_pitch_result(1.0f, plate), "wide right is a ball");
    ASSERT_EQ(PITCH_RESULT_BALL, determine_pitch_result(-1.0f, plate), "wide left is a ball");

    return TEST_PASSED;
}

int test_batter_has_become_runner_permanently_threshold(void)
{
    ASSERT_EQ(0, batter_has_become_runner_permanently(0), "0 correct pitches: still in batting turn");
    ASSERT_EQ(0, batter_has_become_runner_permanently(1), "1 correct pitch: still in batting turn");
    ASSERT_EQ(0, batter_has_become_runner_permanently(2), "2 correct pitches: still in batting turn");
    ASSERT_EQ(
        1, batter_has_become_runner_permanently(CORRECT_PITCHES_PER_BATTING_TURN),
        "3 correct pitches (§18(1)): batter has permanently become a runner"
    );
    ASSERT_EQ(1, batter_has_become_runner_permanently(4), "above threshold stays permanently a runner");

    return TEST_PASSED;
}

int test_contest_wrong_pitch_outcome_thresholds(void)
{
    ASSERT_EQ(CONTEST_WRONG_PITCH_NONE, contest_wrong_pitch_outcome(0), "0 wrong pitches: no consequence");
    ASSERT_EQ(CONTEST_WRONG_PITCH_NONE, contest_wrong_pitch_outcome(1), "1 wrong pitch: no consequence");
    ASSERT_EQ(
        CONTEST_WRONG_PITCH_FREE_WALK, contest_wrong_pitch_outcome(CONTEST_FREE_WALK_WRONG_PITCHES),
        "2 wrong pitches (§8): 3rd-base runner gets free-walk right"
    );
    ASSERT_EQ(
        CONTEST_WRONG_PITCH_TWO_RUNS, contest_wrong_pitch_outcome(CONTEST_TWO_RUNS_WRONG_PITCHES),
        "3 wrong pitches (§8): batting team immediately scores 2 runs"
    );
    ASSERT_EQ(CONTEST_WRONG_PITCH_TWO_RUNS, contest_wrong_pitch_outcome(4), "above 3 stays 2 runs");

    return TEST_PASSED;
}

int test_empty_field_wrong_pitch_target_follows_rule_26_and_39(void)
{
    ASSERT_EQ(BASE_NONE, empty_field_wrong_pitch_target(0, 0), "0 wrong pitches: no free walk");
    ASSERT_EQ(BASE_FIRST, empty_field_wrong_pitch_target(1, 0), "1st wrong pitch on empty field -> 1st base");
    ASSERT_EQ(BASE_FIRST, empty_field_wrong_pitch_target(2, 0), "2nd wrong pitch on empty field -> 1st base");
    ASSERT_EQ(
        BASE_SECOND, empty_field_wrong_pitch_target(3, 0), "§26: 3rd wrong pitch on empty field -> 2nd base (via 1st)"
    );
    ASSERT_EQ(
        BASE_HOME_SCORED, empty_field_wrong_pitch_target(3, 1),
        "§26: 3rd wrong pitch to last batter on empty field -> immediate run"
    );
    ASSERT_EQ(BASE_FIRST, empty_field_wrong_pitch_target(4, 0), "§39 Tulkinnat: 4th wrong pitch returns to 1st base");
    ASSERT_EQ(
        BASE_FIRST, empty_field_wrong_pitch_target(4, 1),
        "§39 Tulkinnat: 4th wrong pitch to last batter also returns to 1st base"
    );
    return TEST_PASSED;
}
