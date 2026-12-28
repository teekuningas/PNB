#include <math.h>
#include <string.h>
#include "test_helpers.h"
#include "all_contracts.h"
#include "camera_view.h"
#include "field.h"

// The camera's promises, each against a ball moved by hand: a ball that teleports is eased into, a reset is a
// clean cut, a ball moving at a steady speed is not trailed, the windup moves nothing, and a pitch tilts the view
// rather than craning the camera. "Never jumps" is the largest distance the eye moves in one tick.

#define CAMERA_EASED_STEP 0.25f // more than the spring ever moves for these hand-made changes, far less than a jump

static CameraSubject ball_at(float x, float y, float z)
{
    return (CameraSubject){.location = {x, y, z}};
}

static Vector3D minus(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x - b.x, a.y - b.y, a.z - b.z};
}

static Vector3D add(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x + b.x, a.y + b.y, a.z + b.z};
}

static float length(Vector3D a)
{
    return sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
}

static float eye_step(const CameraView* view)
{
    return length(minus(view->pose.eye, view->last_pose.eye));
}

static int same_pose(CameraPose a, CameraPose b)
{
    return a.eye.x == b.eye.x && a.eye.y == b.eye.y && a.eye.z == b.eye.z && a.target.x == b.target.x &&
           a.target.y == b.target.y && a.target.z == b.target.z;
}

int test_camera_eases_into_a_ball_that_teleports(void)
{
    // A ball in flight lands in a fielder's glove three units away: the World moves it in one tick.
    CameraView view;
    camera_view_snap(&view, ball_at(10.0f, 0.1f, -22.0f));
    const CameraSubject caught = ball_at(12.0f, 1.45f, -25.0f);
    const TickFacts facts = {0};
    float largest = 0.0f;
    for (int tick = 0; tick < 300; tick++) {
        camera_view_after_tick(&view, caught, &facts);
        if (eye_step(&view) > largest) largest = eye_step(&view);
    }
    ASSERT(largest < CAMERA_EASED_STEP, "the eye glides to a teleported ball instead of jumping with it");
    ASSERT_FLOAT_EQ(12.0f, view.pose.target.x, 1e-3f, "and comes to rest on it");
    ASSERT_FLOAT_EQ(-25.0f, view.pose.target.z, 1e-3f, "and comes to rest on it");
    return TEST_PASSED;
}

int test_camera_cuts_cleanly_on_a_reset(void)
{
    CameraSubject deep = ball_at(-70.0f, 3.0f, -110.0f);
    deep.velocity = (Vector3D){-0.3f, 0.0f, -0.4f};
    CameraView view;
    camera_view_snap(&view, deep);
    const TickFacts play = {0};
    for (int tick = 0; tick < 10; tick++) {
        deep.location = add(deep.location, deep.velocity);
        camera_view_after_tick(&view, deep, &play);
    }

    // The reset puts the ball back in the pitcher's hand at the other end of the field.
    const CameraSubject pitcher = ball_at(-5.0f, 3.0f, -2.0f);
    const TickFacts reset = {.world_reset = 1};
    camera_view_after_tick(&view, pitcher, &reset);
    ASSERT(same_pose(view.last_pose, view.pose), "a reset leaves nothing to interpolate: no swoop across the field");
    ASSERT_FLOAT_EQ(-5.0f, view.pose.target.x, 1e-6f, "the cut lands on the ball");
    ASSERT_FLOAT_EQ(-2.0f, view.pose.target.z, 1e-6f, "the cut lands on the ball");

    camera_view_after_tick(&view, pitcher, &play);
    ASSERT(eye_step(&view) < 1e-4f, "and no motion from before the cut carries across it");
    return TEST_PASSED;
}

int test_camera_keeps_up_with_a_ball_at_steady_speed(void)
{
    // A hard grounder at the game's typical ball speed, half a unit a tick.
    CameraSubject grounder = ball_at(0.0f, 0.05f, -1.0f);
    CameraView view;
    camera_view_snap(&view, grounder);
    grounder.velocity = (Vector3D){0.2f, 0.0f, -0.45f};
    const TickFacts facts = {0};
    for (int tick = 0; tick < 200; tick++) {
        grounder.location = add(grounder.location, grounder.velocity);
        camera_view_after_tick(&view, grounder, &facts);
    }
    // The ball runs ahead of the middle of the picture, by a fixed and small part of a second.
    const float behind = grounder.location.z - view.pose.target.z;
    ASSERT(behind < 0.0f, "a fast ball leads the camera");
    ASSERT(-behind < 20.0f * 0.45f, "by less than 0.4 s of its flight, however long it flies");
    return TEST_PASSED;
}

int test_camera_holds_still_through_the_windup_and_a_feint(void)
{
    // The pitcher holds the ball beside the plate; the windup carries it to the plate's centre in one tick,
    // where the pitch will rise, and a feint carries it back.
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    match.ball.holder = 12;
    match.ball.location = (Vector3D){1.5f, 1.45f, 0.0f};
    CameraView view;
    camera_view_snap(&view, camera_subject(&match));
    const CameraPose resting = view.pose;
    const TickFacts facts = {0};
    for (int tick = 0; tick < 300; tick++) {
        match.ball.location.x = (tick >= 50 && tick < 200) ? 0.0f : 1.5f;
        camera_view_after_tick(&view, camera_subject(&match), &facts);
        ASSERT(same_pose(resting, view.pose), "a ball held at home is followed at home's centre, wherever in home");
    }

    // The same step anywhere else on the field is a real move, and the camera follows it.
    match.ball.location = (Vector3D){11.5f, 1.45f, -40.0f};
    camera_view_snap(&view, camera_subject(&match));
    const CameraPose deep = view.pose;
    match.ball.location.x = 10.0f;
    for (int tick = 0; tick < 50; tick++)
        camera_view_after_tick(&view, camera_subject(&match), &facts);
    ASSERT(!same_pose(deep, view.pose), "outside home, the held ball itself is followed");
    return TEST_PASSED;
}

int test_camera_tilts_rather_than_cranes_for_a_rising_pitch(void)
{
    // A pitch rises from the plate's centre to six units and falls back, as the trace of a real one does.
    CameraSubject pitch = ball_at(0.0f, 1.45f, 0.0f);
    CameraView view;
    camera_view_snap(&view, pitch);
    const Vector3D eye = view.pose.eye;
    const TickFacts facts = {0};
    float highest_target = view.pose.target.y;
    for (int tick = 0; tick < 110; tick++) {
        pitch.velocity = (Vector3D){0.0f, 0.165f - 0.003f * (float)tick, 0.0f};
        pitch.location.y += pitch.velocity.y;
        camera_view_after_tick(&view, pitch, &facts);
        ASSERT(
            view.pose.eye.x == eye.x && view.pose.eye.y == eye.y && view.pose.eye.z == eye.z,
            "the eye stays where it stood: the camera does not crane up and down with the pitch"
        );
        if (view.pose.target.y > highest_target) highest_target = view.pose.target.y;
    }
    ASSERT(highest_target > 2.0f, "the view tilts up after the ball instead");
    return TEST_PASSED;
}

int test_camera_glides_seamlessly_across_a_walked_return(void)
{
    // A walked return finishes with the camera calmly resting at home; the fresh pallopoika toss
    // starts at (-5, 3, -2) on the reset tick. Because return_completed_smoothly is true, the camera
    // glides smoothly on its spring instead of hard-cutting to the toss origin.
    CameraView view;
    camera_view_snap(&view, ball_at(0.0f, 1.45f, 0.0f));
    const CameraSubject toss = {.location = {-5.0f, 3.0f, -2.0f}, .velocity = {0.075f, 0.1f, 0.03f}};
    const TickFacts smooth_reset = {.world_reset = true, .return_completed_smoothly = true};
    camera_view_after_tick(&view, toss, &smooth_reset);
    ASSERT(!same_pose(view.last_pose, view.pose), "a walked return continues on the spring rather than snapping");
    ASSERT(eye_step(&view) < CAMERA_EASED_STEP, "and the eye moves smoothly with no cut or jump");

    // During a walked return, camera_subject returns home center so a deep foul eases home cleanly.
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    match.ball.holder = -1;
    match.ball.location = (Vector3D){-35.0f, 0.0f, -75.0f};
    match.return_play.kind = RETURN_FOUL;
    match.return_play.walking = 1;
    match.return_play.dead_ball_settled = 1;
    const CameraSubject during_walk = camera_subject(&match);
    ASSERT_FLOAT_EQ(0.0f, during_walk.location.x, 1e-6f, "walking return centers camera on home x");
    ASSERT_FLOAT_EQ(0.0f, during_walk.location.z, 1e-6f, "walking return centers camera on home z");
    return TEST_PASSED;
}

int test_camera_walks_beside_the_ball_inside_the_field(void)
{
    CameraView view;
    camera_view_snap(&view, ball_at(8.0f, 0.0f, -30.0f));
    ASSERT(view.pose.eye.x > 4.0f && view.pose.eye.x < 8.0f, "the eye goes most of the way sideways with the ball");
    for (float x = -60.0f; x <= 60.0f; x += 5.0f) {
        camera_view_snap(&view, ball_at(x, 0.0f, -30.0f));
        ASSERT(fabsf(view.pose.eye.x) < 21.0f, "and it stays inside the side lines, wherever the ball goes");
        ASSERT(fabsf(view.pose.target.x) <= 21.0f, "and never looks away from the field");
    }
    return TEST_PASSED;
}
