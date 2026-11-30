#include "test_helpers.h"
#include "foundation.h"
#include "rules_runs.h"

// Parameters for is_regular_run:
// int is_regular_run(BaseID player_base, int player_is_wounded);

// Parameters for is_run_of_honor:
// int is_run_of_honor(BaseID player_base, BaseID player_original_base, int player_is_wounded, int
// has_made_run_on_third_base, int ball_was_hit);

int test_is_regular_run(void)
{
    // Basic run: Player arrives at home base (BASE_HOME_SCORED), not wounded.
    // §41 is independent of where the runner started — that is why there is no original-base argument.
    ASSERT_EQ(1, is_regular_run(BASE_HOME_SCORED, 0), "Should score run when arriving at home base");

    // Wounded player
    ASSERT_EQ(0, is_regular_run(BASE_HOME_SCORED, 1), "Wounded player should not score regular run");

    // Not at scoring base
    ASSERT_EQ(0, is_regular_run(BASE_THIRD, 0), "Arriving at 3rd base is not a regular run");

    return TEST_PASSED;
}

int test_is_run_of_honor(void)
{
    // Run of Honor: Batter (base_at_pitch_start BASE_HOME) arrives at 3rd base on own batted hit
    ASSERT_EQ(1, is_run_of_honor(BASE_THIRD, BASE_HOME, 0, 0, 1), "Should score run of honor");

    // §42: Requires own batted hit ("omalla osutulla lyönnillään")
    ASSERT_EQ(
        0, is_run_of_honor(BASE_THIRD, BASE_HOME, 0, 0, 0),
        "Advancing to 3rd without hitting the ball is not a run of honor"
    );

    // Wounded
    ASSERT_EQ(0, is_run_of_honor(BASE_THIRD, BASE_HOME, 1, 0, 1), "Wounded player should not score run of honor");

    // Not original batter (started at 1st or 2nd)
    ASSERT_EQ(
        0, is_run_of_honor(BASE_THIRD, BASE_FIRST, 0, 0, 1), "Player starting from 1st base cannot score run of honor"
    );
    ASSERT_EQ(
        0, is_run_of_honor(BASE_THIRD, BASE_SECOND, 0, 0, 1), "Player starting from 2nd base cannot score run of honor"
    );

    // Already made run of honor
    ASSERT_EQ(
        0, is_run_of_honor(BASE_THIRD, BASE_HOME, 0, 1, 1),
        "Cannot score run of honor if already made on this base visit"
    );

    // Not at 3rd base
    ASSERT_EQ(0, is_run_of_honor(BASE_SECOND, BASE_HOME, 0, 0, 1), "Cannot score run of honor at 2nd base");

    return TEST_PASSED;
}

int test_is_displaced_run_of_honor_batter(void)
{
    // §42: this pitch's run-of-honor batter (started at HOME, confirmed or pending) displaced at 3rd -> 1
    ASSERT_EQ(
        1, is_displaced_run_of_honor_batter(BASE_THIRD, BASE_HOME, 1, 0),
        "Confirmed run-of-honor batter displaced at 3rd retires cleanly"
    );
    ASSERT_EQ(
        1, is_displaced_run_of_honor_batter(BASE_THIRD, BASE_HOME, 0, 1),
        "Pending run-of-honor batter displaced at 3rd is recognized"
    );

    // Runner who remained on 3rd from an EARLIER pitch has base_at_pitch_start == BASE_THIRD -> 0
    ASSERT_EQ(
        0, is_displaced_run_of_honor_batter(BASE_THIRD, BASE_THIRD, 1, 0),
        "Earlier-pitch run-of-honor runner on 3rd must be displaced normally"
    );
    ASSERT_EQ(
        0, is_displaced_run_of_honor_batter(BASE_THIRD, BASE_SECOND, 1, 0),
        "Runner who started on 2nd is not this pitch's run-of-honor batter"
    );

    // Displacement on any other base -> 0
    ASSERT_EQ(
        0, is_displaced_run_of_honor_batter(BASE_SECOND, BASE_HOME, 1, 0),
        "Displacement on 2nd base is never a §42 3rd-base retirement"
    );

    // Neither confirmed nor pending run of honor -> 0
    ASSERT_EQ(
        0, is_displaced_run_of_honor_batter(BASE_THIRD, BASE_HOME, 0, 0),
        "Batter on 3rd with neither confirmed nor pending run of honor does not retire"
    );

    return TEST_PASSED;
}
