#include <math.h>
#include <stdio.h>
#include <string.h>
#include "test_helpers.h"
#include "all_contracts.h"
#include "camera_director.h"
#include "stadium_layout.h"

static int poses_equal(CameraPose a, CameraPose b)
{
    return a.eye.x == b.eye.x && a.eye.y == b.eye.y && a.eye.z == b.eye.z && a.target.x == b.target.x &&
           a.target.y == b.target.y && a.target.z == b.target.z;
}

int test_camera_director_story_rigs_have_clear_sightlines(void)
{
    const CameraRig rigs[] = {
        CAMERA_RIG_ESTABLISHING,
        CAMERA_RIG_SIDE_CHANGE,
        CAMERA_RIG_CELEBRATION,
    };
    const int n_rigs = (int)(sizeof(rigs) / sizeof(rigs[0]));

    for (int r = 0; r < n_rigs; r++) {
        for (int step = 0; step <= 60; step++) {
            const float t = (float)step * 0.5f;
            const CameraPose p = camera_director_rig_pose(rigs[r], t);
            if (!stadium_layout_clear_view(p.eye, p.target)) {
                printf(
                    "  FAIL: rig %d obstructed at t=%.1f eye=(%.2f, %.2f, %.2f) target=(%.2f, %.2f, %.2f)\n",
                    (int)rigs[r], t, p.eye.x, p.eye.y, p.eye.z, p.target.x, p.target.y, p.target.z
                );
                return TEST_FAILED;
            }
        }
    }

    // Verify ESTABLISHING finishes seamlessly on the exact behind-home PLAY pose at t = 3.0 s.
    const CameraPose intro_end = camera_director_rig_pose(CAMERA_RIG_ESTABLISHING, 3.0f);
    const CameraPose play_home = camera_director_rig_pose(CAMERA_RIG_PLAY, 0.0f);
    ASSERT_TRUE(poses_equal(intro_end, play_home), "opening glide converges smoothly onto exact PLAY pose at 3.0 s");

    return TEST_PASSED;
}

int test_camera_director_never_cuts_during_live_play_or_fouls(void)
{
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    match.ball.holder = -1;
    match.return_play.kind = RETURN_ENTRANCE;

    CameraView play;
    camera_view_snap(&play, (CameraSubject){.location = {0.0f, 1.45f, 0.0f}});
    CameraDirector dir;
    camera_director_enter_match(&dir, &match);
    ASSERT_EQ(CAMERA_RIG_ESTABLISHING, dir.active_rig, "entering the field opens on the postcard over the walk-out");

    // The postcard holds still while the teams walk into it.
    const TickFacts quiet = {0};
    const CameraPose postcard = dir.pose;
    for (int i = 0; i < 300; i++) {
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT_EQ(CAMERA_RIG_ESTABLISHING, dir.active_rig, "the walk-out keeps the postcard");
    }
    ASSERT_TRUE(
        poses_equal(postcard, camera_director_pose_at(&dir, &play, 0.5)), "the postcard does not move during the walk"
    );

    // The teams arrive without a skip: the same shot glides down into the batting seat, no cut.
    match.return_play.kind = RETURN_NONE;
    match.ball.moving = 1;
    const TickFacts arrived = {.world_reset = true, .return_completed_smoothly = true};
    camera_director_after_tick(&dir, &match, &arrived);
    ASSERT_EQ(CAMERA_RIG_ESTABLISHING, dir.active_rig, "arriving turns the postcard into the glide");
    ASSERT_TRUE(!dir.cut_this_tick, "arriving does not cut");

    // Catching the pallopoika toss does NOT cut the calm glide short.
    for (int i = 0; i < 40; i++) {
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT_EQ(CAMERA_RIG_ESTABLISHING, dir.active_rig, "holds calm glide during toss");
    }
    match.ball.holder = 12;
    const TickFacts caught = {.ball_caught = true};
    camera_director_after_tick(&dir, &match, &caught);
    ASSERT_EQ(CAMERA_RIG_ESTABLISHING, dir.active_rig, "glide continues calmly after pallopoika catch");

    // Completing the 3-second glide hands off seamlessly to PLAY without a hard cut.
    for (int i = 0; i < 120; i++) {
        camera_director_after_tick(&dir, &match, &quiet);
    }
    ASSERT_EQ(CAMERA_RIG_PLAY, dir.active_rig, "glide settles onto PLAY by 3.0 s");

    // A skipped walk-out cuts straight to PLAY.
    match.return_play.kind = RETURN_ENTRANCE;
    camera_director_enter_match(&dir, &match);
    match.return_play.kind = RETURN_NONE;
    const TickFacts skipped = {.world_reset = true, .return_completed_smoothly = false};
    camera_director_after_tick(&dir, &match, &skipped);
    ASSERT_EQ(CAMERA_RIG_PLAY, dir.active_rig, "a skipped walk-out cuts to PLAY");
    ASSERT_TRUE(dir.cut_this_tick, "and it is a hard cut");

    // Starting a pitch windup during the glide cuts immediately to PLAY so live play is never missed.
    match.return_play.kind = RETURN_ENTRANCE;
    camera_director_enter_match(&dir, &match);
    match.return_play.kind = RETURN_NONE;
    camera_director_after_tick(&dir, &match, &arrived);
    match.catching_action.kind = CATCHING_ACTION_PITCHING;
    camera_director_after_tick(&dir, &match, &quiet);
    ASSERT_EQ(CAMERA_RIG_PLAY, dir.active_rig, "pitch windup cuts immediately to PLAY");
    ASSERT_TRUE(dir.cut_this_tick, "early interrupt to PLAY is a hard cut");
    ASSERT_TRUE(
        poses_equal(camera_director_pose_at(&dir, &play, 0.0), play.pose) &&
            poses_equal(camera_director_pose_at(&dir, &play, 0.5), play.pose),
        "hard cut back to PLAY does not swoop across alpha"
    );

    // Live play: pitching, hitting, throwing, running — director NEVER leaves PLAY.
    for (int i = 0; i < 40; i++) {
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT_EQ(CAMERA_RIG_PLAY, dir.active_rig, "never cuts during pitch windup");
    }
    match.catching_action.kind = CATCHING_ACTION_NONE;
    match.ball.holder = -1;
    match.ball.batted_in_flight = 1;
    for (int i = 0; i < 60; i++) {
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT_EQ(CAMERA_RIG_PLAY, dir.active_rig, "never cuts during live batted ball");
    }

    // Ordinary fouls and Kotiutuskilpailu pair changes stay on PLAY so lake splashes and smooth glides run uncut.
    match.return_play.kind = RETURN_FOUL;
    for (int i = 0; i < 120; i++) {
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT_EQ(CAMERA_RIG_PLAY, dir.active_rig, "foul return keeps PLAY rig uninterrupted");
    }

    match.return_play.kind = RETURN_CONTEST_PAIR;
    for (int i = 0; i < 120; i++) {
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT_EQ(CAMERA_RIG_PLAY, dir.active_rig, "contest pair change keeps PLAY rig uninterrupted");
    }
    return TEST_PASSED;
}

int test_camera_director_side_change_and_match_end_choreography(void)
{
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    match.ball.holder = 12;

    CameraView play;
    camera_view_snap(&play, (CameraSubject){.location = {0.0f, 1.45f, 0.0f}});
    CameraDirector dir;
    camera_director_enter_match(&dir, &match);
    ASSERT_EQ(CAMERA_RIG_PLAY, dir.active_rig, "no walk-out underway starts directly on PLAY");

    const TickFacts quiet = {0};

    // 1. Half-inning side change: holds PLAY for reaction beat, cuts once to calm SIDE_CHANGE dolly,
    //    stays unbroken across the entire crossing, and returns cleanly to PLAY on world_reset.
    match.return_play.kind = RETURN_SIDE_CHANGE;
    for (int t = 0; t < 34; t++) {
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT_EQ(CAMERA_RIG_PLAY, dir.active_rig, "holds PLAY during initial reaction beat");
    }
    camera_director_after_tick(&dir, &match, &quiet);
    ASSERT_EQ(CAMERA_RIG_SIDE_CHANGE, dir.active_rig, "cuts to sideline crossing dolly after reaction beat");
    ASSERT_TRUE(dir.cut_this_tick, "rig entry is a hard cut");
    ASSERT_TRUE(
        poses_equal(camera_director_pose_at(&dir, &play, 0.0), camera_director_pose_at(&dir, &play, 1.0)),
        "hard cut produces identical pose across alpha [0, 1]"
    );

    const Vector3D start_eye = dir.pose.eye;
    for (int t = 35; t < 320; t++) {
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT_EQ(CAMERA_RIG_SIDE_CHANGE, dir.active_rig, "side change stays calmly on one unbroken crossing dolly");
    }
    const float dx = dir.pose.eye.x - start_eye.x;
    const float dz = dir.pose.eye.z - start_eye.z;
    ASSERT_TRUE(sqrtf(dx * dx + dz * dz) > 5.0f, "side-change dolly glides visibly with calm parallax");

    const TickFacts reset = {.world_reset = true, .return_completed_smoothly = true};
    match.return_play.kind = RETURN_NONE;
    camera_director_after_tick(&dir, &match, &reset);
    ASSERT_EQ(CAMERA_RIG_PLAY, dir.active_rig, "world_reset immediately restores PLAY");
    ASSERT_TRUE(dir.cut_this_tick, "return from side-change rig to PLAY is a hard cut");

    // 2. A period break walks to the dugouts under the sideline dolly.
    match.return_play.kind = RETURN_BREAK_EXIT;
    for (int t = 0; t < 40; t++) {
        camera_director_after_tick(&dir, &match, &quiet);
    }
    ASSERT_EQ(CAMERA_RIG_SIDE_CHANGE, dir.active_rig, "inter-period dugout exit uses calm sideline dolly");

    // 3. The match end is its own return, and the celebration its own rig: calm shots joined by hard cuts.
    const TickFacts skipped = {.world_reset = true, .return_completed_smoothly = false};
    match.return_play.kind = RETURN_NONE;
    camera_director_after_tick(&dir, &match, &skipped);
    match.return_play.kind = RETURN_MATCH_END;
    for (int t = 0; t < 40; t++) {
        camera_director_after_tick(&dir, &match, &quiet);
    }
    ASSERT_EQ(CAMERA_RIG_CELEBRATION, dir.active_rig, "match end cuts to the CELEBRATION rig");
    int cuts = 0;
    for (int t = 0; t < 1200; t++) {
        const CameraPose before = dir.pose;
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT_EQ(CAMERA_RIG_CELEBRATION, dir.active_rig, "the celebration stays on its rig");
        if (dir.cut_this_tick) {
            cuts++;
            ASSERT_TRUE(
                poses_equal(camera_director_pose_at(&dir, &play, 0.0), camera_director_pose_at(&dir, &play, 1.0)),
                "a cut between celebration shots never blends across alpha"
            );
        } else {
            const float step = sqrtf(
                (dir.pose.eye.x - before.eye.x) * (dir.pose.eye.x - before.eye.x) +
                (dir.pose.eye.z - before.eye.z) * (dir.pose.eye.z - before.eye.z)
            );
            ASSERT_TRUE(step < 0.1f, "within a shot the camera only drifts");
        }
    }
    ASSERT_TRUE(cuts >= 3, "the celebration is told in several shots");

    // 4. Once the match has ended and the engine stops, the celebration goes on telling itself behind the last card,
    //    and a match whose walk to the ring was skipped before the celebration began cuts straight to it.
    const int rig_ticks = dir.rig_ticks;
    for (int t = 0; t < 10; t++) {
        camera_director_after_match(&dir);
    }
    ASSERT_EQ(CAMERA_RIG_CELEBRATION, dir.active_rig, "after the match the celebration stays on");
    ASSERT_EQ(rig_ticks + 10, dir.rig_ticks, "and its clock runs on");
    CameraDirector skipped_dir;
    camera_director_init(&skipped_dir);
    camera_director_after_match(&skipped_dir);
    ASSERT_EQ(CAMERA_RIG_CELEBRATION, skipped_dir.active_rig, "a skipped walk to the ring cuts to the celebration");
    ASSERT_TRUE(skipped_dir.cut_this_tick, "by a hard cut");

    return TEST_PASSED;
}
