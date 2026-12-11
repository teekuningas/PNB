#include <math.h>
#include "test_helpers.h"
#include "all_contracts.h"
#include "camera_view.h"
#include "display.h"

// The camera's promises, each against a play moved by hand: a ball that teleports is eased into, a reset
// is a clean cut, a ball moving at a steady speed is not trailed, and the shot opens to hold a runner and
// closes after him without a cut either way. "Never jumps" is the largest distance the eye moves in one tick.

#define CAMERA_EASED_STEP 0.25f // more than the spring ever moves for these hand-made changes, far less than a jump

static CameraSubjects ball_at(float x, float y, float z)
{
    return (CameraSubjects){.ball = {.location = {x, y, z}}};
}

static Vector3D minus(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x - b.x, a.y - b.y, a.z - b.z};
}

static Vector3D add(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x + b.x, a.y + b.y, a.z + b.z};
}

static float dot(Vector3D a, Vector3D b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static Vector3D unit(Vector3D a)
{
    const float length = sqrtf(dot(a, a));
    return (Vector3D){a.x / length, a.y / length, a.z / length};
}

static float eye_step(const CameraView* view)
{
    const Vector3D step = minus(view->pose.eye, view->last_pose.eye);
    return sqrtf(dot(step, step));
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
    const CameraSubjects caught = ball_at(12.0f, 1.45f, -25.0f);
    const TickFacts facts = {0};
    float largest = 0.0f;
    for (int tick = 0; tick < 200; tick++) {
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
    CameraSubjects deep = ball_at(-70.0f, 3.0f, -110.0f);
    deep.ball.velocity = (Vector3D){-0.3f, 0.0f, -0.4f};
    CameraView view;
    camera_view_snap(&view, deep);
    const TickFacts play = {0};
    for (int tick = 0; tick < 10; tick++)
        camera_view_after_tick(&view, deep, &play);

    // The reset puts the ball back in the pitcher's hand at the other end of the field.
    const CameraSubjects pitcher = ball_at(-5.0f, 3.0f, -2.0f);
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
    CameraSubjects grounder = ball_at(0.0f, 0.05f, -1.0f);
    CameraView view;
    camera_view_snap(&view, grounder);
    grounder.ball.velocity = (Vector3D){0.2f, 0.0f, -0.45f};
    const TickFacts facts = {0};
    for (int tick = 0; tick < 200; tick++) {
        grounder.ball.location.x += grounder.ball.velocity.x;
        grounder.ball.location.z += grounder.ball.velocity.z;
        camera_view_after_tick(&view, grounder, &facts);
    }
    // Without its lead the spring would trail this ball by about fifteen units; with it, by less than the
    // ball travels in one tick.
    ASSERT_FLOAT_EQ(grounder.ball.location.x, view.pose.target.x, 0.5f, "the camera looks at the ball, not behind it");
    ASSERT_FLOAT_EQ(grounder.ball.location.z, view.pose.target.z, 0.5f, "the camera looks at the ball, not behind it");
    return TEST_PASSED;
}

// Whether the pose shows the point on a 16:9 screen, inside its edges.
static int pose_shows(CameraPose pose, Vector3D point)
{
    const Vector3D forward = unit(minus(pose.target, pose.eye));
    const Vector3D right = unit((Vector3D){-forward.z, 0.0f, forward.x});
    const Vector3D up = {
        right.y * forward.z - right.z * forward.y, right.z * forward.x - right.x * forward.z,
        right.x * forward.y - right.y * forward.x
    };
    const Vector3D to_point = minus(point, pose.eye);
    const float depth = dot(to_point, forward);
    if (depth <= 0.0f) return 0;
    const float half_height = depth * tanf(PERSPECTIVE_FOV_Y_DEGREES * PI / 360.0f);
    return fabsf(dot(to_point, right)) < half_height * PERSPECTIVE_ASPECT_RATIO &&
           fabsf(dot(to_point, up)) < half_height;
}

int test_camera_opens_for_a_runner_and_closes_after(void)
{
    // A fielder holds the ball deep in the field; the batting view has followed it out there.
    CameraSubjects play = ball_at(10.0f, 1.45f, -60.0f);
    CameraView view;
    camera_view_snap(&view, play);
    ASSERT_FLOAT_EQ(0.0f, view.width, 1e-6f, "with nobody running, the shot is the batting view");
    const TickFacts facts = {0};

    // The batter sets off from home for first base, behind the camera's back.
    play.runner_count = 1;
    play.runners[0] = (CameraSubject){{-2.0f, 1.45f, -1.0f}, {-0.09f, 0.0f, -0.11f}};
    ASSERT(!pose_shows(view.pose, play.runners[0].location), "the batting view does not show him");
    const Vector3D closed_eye = view.pose.eye;
    camera_view_after_tick(&view, play, &facts);
    const float first_step = eye_step(&view);
    float widths[60];
    for (int tick = 0; tick < 60; tick++) {
        play.runners[0].location = add(play.runners[0].location, play.runners[0].velocity);
        camera_view_after_tick(&view, play, &facts);
        widths[tick] = view.width;
    }
    int opening_half = 0;
    while (widths[opening_half] < 0.5f * view.width)
        opening_half++;
    ASSERT(view.width > 0.1f, "the shot has opened");
    const Vector3D opening = minus(view.pose.eye, closed_eye);
    ASSERT(first_step < 0.02f * sqrtf(dot(opening, opening)), "gently, from a standstill: no cut to a wide view");
    ASSERT(pose_shows(view.pose, play.runners[0].location), "and holds the runner");
    ASSERT(pose_shows(view.pose, play.ball.location), "and the ball");

    // He reaches first base and stops running.
    play.runner_count = 0;
    const float opened = view.width;
    int closing_half = 0;
    for (int tick = 0; tick < 400; tick++) {
        camera_view_after_tick(&view, play, &facts);
        if (view.width > 0.5f * opened) closing_half = tick + 1;
    }
    ASSERT(view.width < 0.01f, "with the play over, the shot closes to the batting view");
    ASSERT(closing_half > 2 * opening_half, "it opens quickly and closes gently");
    return TEST_PASSED;
}
