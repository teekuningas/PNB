#include "test_helpers.h"
#include "field.h"
#include "all_unit.h"
#include "actions_pure/swing_geometry.h"
#include "actions_pure/batting_physics.h"
#include "actions_pure/pitching_physics.h"
#include "ball_physics.h"
#include <math.h>

/*
 * The swing minigame's acceptance bands. The knobs in swing_geometry.h are not free numbers: their joint effect on how
 * hard the game is has a closed form, so which COMBINATIONS are playable can be asserted rather than playtested. Turn a
 * knob past what the game can take and this goes red, instead of being found out at a screen, once, months later.
 */

// A pitch of this power as it leaves the hand.
static BallInfo pitched_ball(float pitch_power)
{
    return (BallInfo){
        .location = {0.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f},
        .velocity = pitch_velocity_from_aim(pitch_power, 0.0f),
        .moving = 1,
    };
}

// The hit window for one pitch, in frames: how long the marker spends close enough to the sweet spot
// that the swing still connects, clipped to the sweep's own ends.
//
// It takes no swing power, and that is the whole of the 2026-09-03 change: the marker crosses the
// whole bar whatever was declared, so the batter's own decision no longer changes how hard his swing
// is to time. One lever each — the pitcher's toss sets the difficulty, the batter's power sets the
// reward — instead of the pitcher's lever plus a second one the batter pointed at himself.
static float hit_window_frames(float pitch_power)
{
    BallInfo ball = pitched_ball(pitch_power);
    int flight = ball_ticks_to_fall_to(ball, BAT_CONTACT_HEIGHT);
    int sweep = swing_vertical_sweep_frames(flight);
    for (int i = 0; i < flight; i++) {
        ball_step(&ball, NULL, false);
    }

    float tolerance = swing_contact_half_width(ball.velocity.y); // in declared units
    float per_frame = 1.0f / (float)sweep; // the whole bar, every time
    float half = tolerance / per_frame;
    float crossing = (float)sweep * (1.0f - SWING_VERTICAL_FOCAL); // the same fraction of every sweep

    float low = crossing - half;
    float high = crossing + half;
    if (low < 0.0f) low = 0.0f;
    if (high > (float)sweep) high = (float)sweep;
    return (high > low) ? (high - low) : 0.0f;
}

// The law itself: level at the sweet spot, lofted above it, driven down below it, and more so the faster the ball.
int test_swing_loft_follows_the_declared_vertical(void)
{
    ASSERT_FLOAT_EQ(0.0f, swing_loft_off_level(SWING_VERTICAL_FOCAL, -0.2f), 1e-6f, "the sweet spot is level");
    ASSERT(swing_loft_off_level(0.4f, -0.2f) > 0.0f, "above the sweet spot lofts the ball");
    ASSERT(swing_loft_off_level(0.2f, -0.2f) < 0.0f, "below it drives the ball down");
    ASSERT(
        swing_loft_off_level(0.4f, -0.2f) > swing_loft_off_level(0.4f, -0.1f), "a faster ball punishes an error more"
    );
    return TEST_PASSED;
}

// The acceptance bands — the reason the knobs can be trusted without a playtest.
int test_swing_geometry_stays_inside_its_acceptance_bands(void)
{
    const float pitch_powers[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};

    float hardest = 1e9f, easiest = 0.0f;

    for (int i = 0; i < 5; i++) {
        int flight = ball_ticks_to_fall_to(pitched_ball(pitch_powers[i]), BAT_CONTACT_HEIGHT);
        int sweep = swing_vertical_sweep_frames(flight);

        // The lead is the whole point of the clamp: the value must be in the world before the frame
        // that consumes it, on every pitch and not just the comfortable ones.
        ASSERT(
            sweep <= flight - SWING_LEAD_FRAMES || flight <= SWING_LEAD_FRAMES + 1,
            "the vertical sweep must finish a lead's worth of frames before contact"
        );

        // The power sweep runs ONCE and must finish inside the windup, on every pitch including the
        // shortest — otherwise the batter is still choosing a power when the ball is already gone,
        // and the beat the four-beat dance puts before the release does not exist.
        //
        // This replaced a band asking for at least one and a half CYCLES, written when the meter
        // looped. Playing it showed why looping was wrong: a meter that never runs out gives the
        // batter unlimited time, which is not a decision, and shows nothing at stake, so the natural
        // moment to press ends up after the release instead of during the windup.
        ASSERT(
            2 * SWING_POWER_SWEEP_FRAMES <= pitch_windup_total_frames(pitch_powers[i]),
            "one full power sweep must fit inside the windup, at every toss height"
        );

        float window = hit_window_frames(pitch_powers[i]);
        ASSERT(window > 0.0f, "every pitch must have a reachable hit window");
        if (window < hardest) hardest = window;
        if (window > easiest) easiest = window;
    }

    // The hard end was re-set on 2026-09-02 from the first play session, which is the only evidence
    // that can set it: the original 5 frames (100 ms) was a guess, and at 154 ms the hardest swing
    // was reported unhittable. 12 frames is 240 ms.
    ASSERT(hardest >= 12.0f, "the hardest swing must still be humanly timeable");

    // The easy end was tightened 55 -> 40 on 2026-09-03, and WHY is the interesting part. 55 frames
    // was not a generous window, it was the whole sweep: with the marker's top scaled by the declared
    // power, a bunt's marker STARTED on the sweet spot and never left tolerance, so any press during
    // the entire descent connected. The "second difficulty axis" was an off switch at its easy end.
    // With the marker crossing the whole bar there is no such case left, and the band now says so.
    ASSERT(easiest <= 40.0f, "the easiest swing must still be a decision rather than a formality");

    // The gradient has to EXIST (or the pitcher's toss means nothing to the batter) and stay bounded
    // (or the easy end is free and the hard end is hopeless). It runs 1.3-3.0 rather than the old
    // 1.5-4.0 because it now comes from ONE axis instead of two, the toss alone.
    float ratio = easiest / hardest;
    ASSERT(ratio >= 1.3f, "a higher toss must be measurably harder to time than a low one");
    ASSERT(ratio <= 3.0f, "the difficulty spread must not run away between the easiest and hardest swing");
    return TEST_PASSED;
}

// The one difficulty axis is real and strictly monotonic: because the descent marker always travels at
// one steady speed across every legal pitch, the lowest legal pitch has the widest contact zone (about
// twice a full tolppa's) and every step higher tightens the timing window smoothly.
int test_swing_difficulty_rises_with_the_toss(void)
{
    ASSERT_EQ(
        SWING_VERTICAL_SWEEP_FRAMES,
        swing_vertical_sweep_frames(ball_ticks_to_fall_to(pitched_ball(0.0f), BAT_CONTACT_HEIGHT)),
        "even the lowest legal pitch must run at the steady full sweep speed"
    );
    ASSERT(hit_window_frames(1.0f) < hit_window_frames(0.75f), "a full tolppa is harder to time than a 3/4 toss");
    ASSERT(hit_window_frames(0.75f) < hit_window_frames(0.5f), "a 3/4 toss is harder to time than half power");
    ASSERT(hit_window_frames(0.5f) < hit_window_frames(0.25f), "half power is harder to time than a quarter");
    ASSERT(hit_window_frames(0.25f) < hit_window_frames(0.0f), "a quarter toss is harder to time than the lowest");
    const float ratio = hit_window_frames(0.0f) / hit_window_frames(1.0f);
    ASSERT(ratio >= 1.85f && ratio <= 2.25f, "lowest pitch hit window must be about twice as wide as a tolppa's");
    return TEST_PASSED;
}

// The batter who knows what hit he wants asks the same law the other way round.
int test_swing_vertical_for_loft_undoes_the_loft(void)
{
    const float falls[] = {-0.10f, -0.16f, -0.22f};
    for (int i = 0; i < 3; i++) {
        for (float vertical = 0.1f; vertical < 1.0f; vertical += 0.2f) {
            const float loft = swing_loft_off_level(vertical, falls[i]);
            ASSERT_FLOAT_EQ(
                vertical, swing_vertical_for_loft(loft, falls[i]), 1e-4f, "the vertical must come back from its loft"
            );
        }
    }
    ASSERT_FLOAT_EQ(
        SWING_VERTICAL_FOCAL, swing_vertical_for_loft(0.3f, 0.0f), 1e-6f, "a ball not falling is met level"
    );
    ASSERT(swing_vertical_for_loft(9.0f, -0.1f) <= 1.0f && swing_vertical_for_loft(-9.0f, -0.1f) >= 0.0f, "on the bar");
    return TEST_PASSED;
}
