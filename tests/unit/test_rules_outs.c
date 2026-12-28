#include "test_helpers.h"
#include "foundation.h"
#include "rules_outs.h"

int test_forced_out_at_first_base(void)
{
    // Runner running to 1st base, ball at 1st base -> OUT.
    // (Also the regression guard for the caller bug where the loop index i was passed instead of
    // baseIndex: when the ball is at base 1, the check must run with baseIndex=BASE_HOME (0).)
    int result = is_runner_burnt_in_base_race(BASE_HOME, 0, BASE_HOME, 0, 0);
    ASSERT_EQ(1, result, "Runner running to 1st base should be out if ball is there");
    return TEST_PASSED;
}

int test_safe_on_first_base(void)
{
    // Runner safe on 1st base, ball at 1st base -> SAFE
    int result = is_runner_burnt_in_base_race(BASE_HOME, 1, BASE_HOME, 0, 0);
    ASSERT_EQ(0, result, "Runner safe on 1st base should not be out");
    return TEST_PASSED;
}

int test_runner_at_different_base(void)
{
    // Runner running to 2nd base, ball at 1st base -> SAFE
    int result = is_runner_burnt_in_base_race(BASE_FIRST, 0, BASE_HOME, 0, 0);
    ASSERT_EQ(0, result, "Runner running to 2nd base should not be out if ball is at 1st");
    return TEST_PASSED;
}

int test_forced_out_at_second_base(void)
{
    // Runner running to 2nd base, ball at 2nd base -> OUT
    int result = is_runner_burnt_in_base_race(BASE_FIRST, 0, BASE_FIRST, 0, 0);
    ASSERT_EQ(1, result, "Runner running to 2nd base should be out if ball is there");
    return TEST_PASSED;
}

int test_free_walk_protection(void)
{
    // Runner running to 1st base, ball at 1st base, taking free walk -> SAFE
    int result = is_runner_burnt_in_base_race(BASE_HOME, 0, BASE_HOME, 1, 0);
    ASSERT_EQ(0, result, "Runner taking free walk should be safe");
    return TEST_PASSED;
}

int test_out_of_bounds_protection(void)
{
    // Runner running to 1st base, ball at 1st base, ball out of bounds -> SAFE
    int result = is_runner_burnt_in_base_race(BASE_HOME, 0, BASE_HOME, 0, 1);
    ASSERT_EQ(0, result, "Runner should be safe if ball is out of bounds");
    return TEST_PASSED;
}
