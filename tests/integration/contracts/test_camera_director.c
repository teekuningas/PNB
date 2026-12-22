#include <math.h>
#include <string.h>
#include "test_helpers.h"
#include "all_contracts.h"
#include "camera_director.h"

#define TICK_SECONDS 0.02f

static int poses_equal(CameraPose a, CameraPose b)
{
    return a.eye.x == b.eye.x && a.eye.y == b.eye.y && a.eye.z == b.eye.z && a.target.x == b.target.x &&
           a.target.y == b.target.y && a.target.z == b.target.z;
}

static float pose_gap(CameraPose a, CameraPose b)
{
    return fmaxf(
        fmaxf(fabsf(a.eye.x - b.eye.x), fmaxf(fabsf(a.eye.y - b.eye.y), fabsf(a.eye.z - b.eye.z))),
        fmaxf(fabsf(a.target.x - b.target.x), fmaxf(fabsf(a.target.y - b.target.y), fabsf(a.target.z - b.target.z)))
    );
}

// One tick of a dead ball: the World's clock of it runs on.
static void tick_of_return(CameraDirector* dir, MatchSession* match)
{
    const TickFacts quiet = {0};
    match->return_play.phase_ticks++;
    camera_director_after_tick(dir, match, &quiet);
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
    ASSERT(dir.reel == &CAMERA_REEL_WALK_OUT, "entering the field opens on the walk-out's reel");
    match.return_play.entrance = ENTRANCE_TOSS;
    camera_director_enter_match(&dir, &match);
    ASSERT(
        poses_equal(camera_director_pose_at(&dir, &play, 0.0), camera_reel_pose(&CAMERA_REEL_HUTUNKEITTO, 0.0f)),
        "the toss entrance starts on the same shot the menu left"
    );
    match.return_play.entrance = ENTRANCE_DUGOUTS;
    camera_director_enter_match(&dir, &match);

    // The walk-out is its reel, on the World's own clock of the walk.
    for (int i = 0; i < 300; i++) {
        tick_of_return(&dir, &match);
        ASSERT(dir.reel == &CAMERA_REEL_WALK_OUT, "the walk-out keeps its reel");
    }
    const float arrived_at = (float)match.return_play.phase_ticks * TICK_SECONDS;
    ASSERT(
        poses_equal(camera_director_pose_at(&dir, &play, 0.0), camera_reel_pose(&CAMERA_REEL_WALK_OUT, arrived_at)),
        "the reel shows the moment of the walk the World is at"
    );

    // The teams arrive without a skip: the camera glides from where the reel stands, with no jump and no cut.
    const TickFacts quiet = {0};
    match.return_play = (ReturnPlayState){.kind = RETURN_NONE};
    match.ball.moving = 1;
    const TickFacts arrived = {.world_reset = true, .return_completed_smoothly = true};
    camera_director_after_tick(&dir, &match, &arrived);
    ASSERT(dir.glide_ticks == 0, "arriving begins the glide");
    ASSERT(
        poses_equal(camera_director_pose_at(&dir, &play, 0.0), camera_reel_pose(&CAMERA_REEL_WALK_OUT, arrived_at)),
        "the glide begins exactly where the reel stood"
    );

    // Catching the pallopoika's toss does not cut the glide short.
    for (int i = 0; i < 40; i++) {
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT(dir.glide_ticks > 0, "the glide goes on through the toss");
    }
    match.ball.holder = 12;
    const TickFacts caught = {.ball_caught = true};
    camera_director_after_tick(&dir, &match, &caught);
    ASSERT(dir.glide_ticks > 0, "and through the catch");

    // The glide ends in the camera that follows the ball, exactly, and hands over to it.
    int glided = 40 + 1;
    while (dir.reel != NULL) {
        camera_director_after_tick(&dir, &match, &quiet);
        glided++;
    }
    ASSERT_EQ(150, glided, "the glide lasts three seconds");
    ASSERT(poses_equal(camera_director_pose_at(&dir, &play, 0.5), camera_view_pose_at(&play, 0.5)), "then the ball");

    // A skipped walk-out cuts straight to the ball.
    match.return_play.kind = RETURN_ENTRANCE;
    camera_director_enter_match(&dir, &match);
    match.return_play.kind = RETURN_NONE;
    const TickFacts skipped = {.world_reset = true, .return_completed_smoothly = false};
    camera_director_after_tick(&dir, &match, &skipped);
    ASSERT(dir.reel == NULL, "a skipped walk-out cuts to the ball");

    // A windup during the glide cuts to the ball at once, so live play is never missed.
    match.return_play.kind = RETURN_ENTRANCE;
    camera_director_enter_match(&dir, &match);
    match.return_play.kind = RETURN_NONE;
    camera_director_after_tick(&dir, &match, &arrived);
    match.catching_action.kind = CATCHING_ACTION_PITCHING;
    camera_director_after_tick(&dir, &match, &quiet);
    ASSERT(dir.reel == NULL, "a windup cuts the glide to the ball");
    ASSERT(
        poses_equal(camera_director_pose_at(&dir, &play, 0.5), camera_view_pose_at(&play, 0.5)),
        "and the screen is the ball's camera at once"
    );

    // Live play: pitching, hitting, throwing, running — the camera follows the ball.
    for (int i = 0; i < 40; i++) {
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT(dir.reel == NULL, "never a reel during a windup");
    }
    match.catching_action.kind = CATCHING_ACTION_NONE;
    match.ball.holder = -1;
    match.ball.batted_in_flight = 1;
    for (int i = 0; i < 60; i++) {
        camera_director_after_tick(&dir, &match, &quiet);
        ASSERT(dir.reel == NULL, "never a reel during a batted ball");
    }

    // Fouls and contest pairs stay on the ball, so its flight and the walk back run uncut.
    const ReturnKind on_the_ball[] = {RETURN_FOUL, RETURN_CONTEST_PAIR};
    for (int k = 0; k < 2; k++) {
        match.return_play = (ReturnPlayState){.kind = on_the_ball[k]};
        for (int i = 0; i < 600; i++) {
            tick_of_return(&dir, &match);
            ASSERT(dir.reel == NULL, "a foul or a contest pair stays on the ball");
        }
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
    ASSERT(dir.reel == NULL, "no walk-out under way starts on the ball");

    // 1. A side change watches the play end, then opens its reel, timed from the World's clock of the return.
    match.return_play = (ReturnPlayState){.kind = RETURN_SIDE_CHANGE};
    const int opens = (int)(CAMERA_REEL_SIDE_CHANGE.opens_after / TICK_SECONDS + 0.5f);
    for (int t = 1; t < opens; t++) {
        tick_of_return(&dir, &match);
        ASSERT(dir.reel == NULL, "the end of the play is watched first");
    }
    tick_of_return(&dir, &match);
    ASSERT(dir.reel == &CAMERA_REEL_SIDE_CHANGE && dir.ticks == 0, "then the side change's reel opens at its start");
    for (int t = 0; t < 1200; t++) {
        tick_of_return(&dir, &match);
        ASSERT(dir.reel == &CAMERA_REEL_SIDE_CHANGE, "the side change keeps its reel to the end");
    }
    const CameraPose stood = camera_director_pose_at(&dir, &play, 0.0);
    ASSERT(
        poses_equal(stood, camera_reel_pose(&CAMERA_REEL_SIDE_CHANGE, 1200.0f * TICK_SECONDS)), "on the World's clock"
    );

    // Walked to its end, it glides down into the ball's camera from where it stood, like the walk-out.
    match.return_play = (ReturnPlayState){.kind = RETURN_NONE};
    const TickFacts arrived = {.world_reset = true, .return_completed_smoothly = true};
    camera_director_after_tick(&dir, &match, &arrived);
    ASSERT(dir.glide_ticks == 0, "a walked side change glides into play");
    ASSERT(poses_equal(camera_director_pose_at(&dir, &play, 0.0), stood), "from exactly where the reel stood");
    ASSERT(
        pose_gap(camera_director_pose_at(&dir, &play, 1.0), stood) < 0.05f, "and leaves it gently, never with a jump"
    );

    // 2. A break walks the teams into their dugouts under its own reel.
    match.return_play = (ReturnPlayState){.kind = RETURN_BREAK_EXIT};
    for (int t = 0; t < 40; t++)
        tick_of_return(&dir, &match);
    ASSERT(dir.reel == &CAMERA_REEL_INTO_THE_DUGOUTS, "a break watches the teams walk into their dugouts");

    // 3. The match end is the winners' ring.
    const TickFacts skipped = {.world_reset = true, .return_completed_smoothly = false};
    match.return_play = (ReturnPlayState){.kind = RETURN_NONE};
    camera_director_after_tick(&dir, &match, &skipped);
    ASSERT(dir.reel == NULL, "a skipped walk cuts to the ball");
    match.return_play = (ReturnPlayState){.kind = RETURN_MATCH_END};
    for (int t = 0; t < 40; t++)
        tick_of_return(&dir, &match);
    ASSERT(dir.reel == &CAMERA_REEL_VOITTORINKI, "the match end plays the winners' ring");

    // 4. Once the engine no longer ticks, the ring goes on behind the last card on the director's own clock, and a
    //    walk to the ring skipped before its reel opened cuts straight to it.
    const int ticks = dir.ticks;
    for (int t = 0; t < 10; t++)
        camera_director_after_phase(&dir, &match);
    ASSERT(dir.reel == &CAMERA_REEL_VOITTORINKI && dir.ticks == ticks + 10, "after the match the ring runs on");
    CameraDirector skipped_dir;
    camera_director_init(&skipped_dir);
    camera_director_after_phase(&skipped_dir, &match);
    ASSERT(skipped_dir.reel == &CAMERA_REEL_VOITTORINKI && skipped_dir.ticks == 0, "a skipped walk cuts to the ring");

    // 5. A break is told the same way: its reel goes on behind the period card, or is cut to there.
    match.return_play = (ReturnPlayState){.kind = RETURN_BREAK_EXIT};
    camera_director_init(&skipped_dir);
    for (int t = 0; t < 3; t++)
        camera_director_after_phase(&skipped_dir, &match);
    ASSERT(
        skipped_dir.reel == &CAMERA_REEL_INTO_THE_DUGOUTS && skipped_dir.ticks == 2,
        "and behind a break's card the walk into the dugouts"
    );
    return TEST_PASSED;
}
