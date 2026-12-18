#include "test_helpers.h"
#include "all_unit.h"
#include "rules_situation.h"

int test_rules_situation_pitch_hush(void)
{
    // Pitch hush: active during lukkari windup or rising/falling pitch, never during dead-ball returns.
    MatchSession match = {0};
    ASSERT_TRUE(!is_pitch_hush_active(&match), "idle live play has no pitch hush");

    match.catching_action.kind = CATCHING_ACTION_PITCHING;
    ASSERT_TRUE(is_pitch_hush_active(&match), "pitch windup activates pitch hush");

    match.catching_action.kind = CATCHING_ACTION_NONE;
    match.ball.pitch_in_flight = 1;
    ASSERT_TRUE(is_pitch_hush_active(&match), "pitched ball in flight sustains pitch hush");

    match.return_play.kind = RETURN_FOUL;
    ASSERT_TRUE(!is_pitch_hush_active(&match), "dead-ball return suppresses pitch hush");

    return TEST_PASSED;
}
