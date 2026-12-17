#include "test_helpers.h"
#include "throwing_physics.h"

// The windup sizing scales with declared power: throw_windup_total_frames maps [THROW_POWER_MIN,1] →
//    [MIN,MAX] frames, monotonically. This is the ONLY throw↔clock relationship that survives — the
//    human's power is a value declared from the client charge widget, never read back off the clock,
//    so the old power<->windup round-trip (and throw_power_from_windup) is gone.
int test_throw_windup_frames_scale_with_power(void)
{
    // Endpoints exact by construction.
    ASSERT_EQ(THROW_WINDUP_MIN_FRAMES, throw_windup_total_frames(THROW_POWER_MIN), "floor power → MIN windup");
    ASSERT_EQ(THROW_WINDUP_MAX_FRAMES, throw_windup_total_frames(1.0f), "max power → MAX windup");

    // Out-of-band power clamps into the band.
    ASSERT_EQ(THROW_WINDUP_MIN_FRAMES, throw_windup_total_frames(0.0f), "power below floor clamps to MIN windup");
    ASSERT_EQ(THROW_WINDUP_MAX_FRAMES, throw_windup_total_frames(2.0f), "power above 1 clamps to MAX windup");

    // Non-decreasing and bounded across the band.
    int prev = -1;
    for (float p = 0.0f; p <= 1.0f; p += 0.05f) {
        int f = throw_windup_total_frames(p);
        ASSERT(f >= prev, "windup length is non-decreasing in declared power");
        ASSERT(f >= THROW_WINDUP_MIN_FRAMES && f <= THROW_WINDUP_MAX_FRAMES, "windup length stays within [MIN,MAX]");
        prev = f;
    }
    return TEST_PASSED;
}
