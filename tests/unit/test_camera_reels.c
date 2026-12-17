#include "test_helpers.h"
#include <math.h>
#include <stdio.h>
#include "camera_reels.h"
#include "stadium_layout.h"

// Every camera outside play is a reel of slow drifts, cut hard between them: each shot sees what it frames with
// nothing of the ground in the way, moves only as a drift within a shot, and a reel comes round or holds its end.

static const CameraReel* const REELS[] = {
    &CAMERA_REEL_WALK_OUT,    &CAMERA_REEL_SIDE_CHANGE, &CAMERA_REEL_INTO_THE_DUGOUTS, &CAMERA_REEL_VOITTORINKI,
    &CAMERA_REEL_PERIOD_CARD, &CAMERA_REEL_HUTUNKEITTO, &CAMERA_REEL_CEREMONY,
};
#define REEL_COUNT ((int)(sizeof(REELS) / sizeof(REELS[0])))
#define STEP_SECONDS 0.02f

static float reel_length(const CameraReel* reel)
{
    float length = 0.0f;
    for (int i = 0; i < reel->count; i++)
        length += reel->shots[i].seconds;
    return length;
}

static float gap(CameraPose a, CameraPose b)
{
    const float de = sqrtf(
        (a.eye.x - b.eye.x) * (a.eye.x - b.eye.x) + (a.eye.y - b.eye.y) * (a.eye.y - b.eye.y) +
        (a.eye.z - b.eye.z) * (a.eye.z - b.eye.z)
    );
    const float dt = sqrtf(
        (a.target.x - b.target.x) * (a.target.x - b.target.x) + (a.target.y - b.target.y) * (a.target.y - b.target.y) +
        (a.target.z - b.target.z) * (a.target.z - b.target.z)
    );
    return fmaxf(de, dt);
}

int test_camera_reels_see_what_they_frame(void)
{
    for (int r = 0; r < REEL_COUNT; r++) {
        for (float t = 0.0f; t <= reel_length(REELS[r]); t += 0.1f) {
            const CameraPose p = camera_reel_pose(REELS[r], t);
            if (!stadium_layout_clear_view(p.eye, p.target)) {
                printf(
                    "  reel %d at %.1f s: eye (%.1f, %.1f, %.1f) cannot see (%.1f, %.1f, %.1f)\n", r, t, p.eye.x,
                    p.eye.y, p.eye.z, p.target.x, p.target.y, p.target.z
                );
                ASSERT(0, "nothing of the ground stands between a shot's eye and what it frames");
            }
        }
    }
    return TEST_PASSED;
}

int test_camera_reels_drift_within_a_shot_and_cut_between(void)
{
    for (int r = 0; r < REEL_COUNT; r++) {
        const CameraReel* reel = REELS[r];
        int cuts = 0;
        // twice through, in whole steps that stop short of the second time round
        const int steps = (int)(2.0f * reel_length(reel) / STEP_SECONDS) - 1;
        for (int i = 0; i < steps; i++) {
            const float t = (float)i * STEP_SECONDS;
            const float step = gap(camera_reel_pose(reel, t), camera_reel_pose(reel, t + STEP_SECONDS));
            if (camera_reel_shot_at(reel, t) != camera_reel_shot_at(reel, t + STEP_SECONDS)) {
                cuts++;
            } else {
                ASSERT(step < 0.05f, "within a shot the camera only drifts, slowly");
            }
        }
        const int expected = reel->loops ? 2 * reel->count - 1 : reel->count - 1;
        ASSERT_EQ(expected, cuts, "a reel cuts once between each of its shots, and comes round if it loops");
    }
    // A reel that does not loop holds where its last shot's drift ended.
    const CameraReel* held = &CAMERA_REEL_WALK_OUT;
    ASSERT(
        gap(camera_reel_pose(held, reel_length(held)), camera_reel_pose(held, 10.0f * reel_length(held))) == 0.0f,
        "the walk-out holds its last shot until the teams arrive"
    );
    return TEST_PASSED;
}
