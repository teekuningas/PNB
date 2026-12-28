#include "camera_view.h"

#include <math.h>
#include "field.h"

// How quickly the camera settles on the ball: the time constant of its spring, in ticks (0.4 s at 50 Hz).
// Critically damped, so it arrives without overshooting.
#define CAMERA_SETTLE_TICKS 20.0f
// The camera aims this far ahead of the ball, because a critically damped spring trails a goal that moves at a steady
// rate by twice its time constant. Up and down it aims the whole of that ahead: it only tilts the view, and a pitch
// stays in the picture. Across the field it aims a good half of it: the whole would throw the eye after every hit, and
// this lets the ball run a little ahead in the picture instead.
#define CAMERA_LEAD_UP_TICKS (2.0f * CAMERA_SETTLE_TICKS)
#define CAMERA_LEAD_TICKS (1.3f * CAMERA_SETTLE_TICKS)
// The focus rides a little over half way up to the ball: enough that the highest pitch stays under the top edge, and no
// more, so the field stays in the view below it.
#define CAMERA_FOCUS_HEIGHT_SHARE 0.55f

// It looks no further out than the side lines, 21 m from the middle: a ball that flies over the boards is watched from
// the field, with the field and its players still in the picture.
#define CAMERA_LOOK_LIMIT 21.0f

// The batting view: the eye stands this high above the ground and this far behind the focus, close enough that the
// batter is large and far enough that the ring of home fits a wide screen. Its height ignores the ball's: a rising
// pitch tilts the view rather than craning the camera up after it.
#define CAMERA_HEIGHT 3.9f
#define CAMERA_DISTANCE 11.5f
// It goes this share of the focus's way out into the field: the deeper the play, the wider the view, so the fielders
// and the lines round the ball stay in it.
#define CAMERA_DEPTH_FOLLOW 0.5f
// It climbs this much for every metre the focus is out, to look over the infield.
#define CAMERA_CLIMB 0.12f
// It goes this share of the focus's way sideways, so it turns only a little after the ball and a ball over the side
// line is seen from inside with the field round it.
#define CAMERA_SIDE_FOLLOW 0.7f
// A ball behind home, past HOME_RADIUS, pulls the eye back and slightly up, looking cleanly underneath the
// Saarikenttä-style open-back main stand canopy roof. It does so over this long a way, so a pitch that drops just
// behind home and is thrown back does not send the eye away and home again.
#define CAMERA_BEHIND_RAMP (3.0f * HOME_RADIUS)
#define CAMERA_BEHIND_HEIGHT 5.5f
#define CAMERA_BEHIND_DISTANCE 10.0f

static float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// One tick of a critically damped spring pulling x toward goal, solved exactly rather than stepped, so it
// cannot ring or blow up whatever the rate.
static void spring_step(float* x, float* velocity, float goal)
{
    const float rate = 1.0f / CAMERA_SETTLE_TICKS;
    const float decay = expf(-rate);
    const float offset = *x - goal;
    const float drift = *velocity + rate * offset;
    *x = goal + (offset + drift) * decay;
    *velocity = (*velocity - rate * drift) * decay;
}

static Vector3D focus_of(Vector3D location)
{
    const float across = fmaxf(-CAMERA_LOOK_LIMIT, fminf(CAMERA_LOOK_LIMIT, location.x));
    return (Vector3D){across, CAMERA_FOCUS_HEIGHT_SHARE * location.y, location.z};
}

// The batting view of a focus.
static CameraPose batting_view(Vector3D focus)
{
    const float behind = clamp01((focus.z - HOME_RADIUS) / CAMERA_BEHIND_RAMP);
    const float width = fabsf(focus.x);
    CameraPose pose = {.target = focus};
    pose.eye.x = CAMERA_SIDE_FOLLOW * focus.x;
    pose.eye.y = CAMERA_HEIGHT - CAMERA_CLIMB * focus.z + behind * (CAMERA_BEHIND_HEIGHT + width / 3.0f);
    pose.eye.z = CAMERA_DEPTH_FOLLOW * focus.z + CAMERA_DISTANCE + behind * (CAMERA_BEHIND_DISTANCE + width / 2.0f);
    return pose;
}

// Home is one place to the camera: a ball held anywhere inside it is followed at home's centre, where every pitch
// rises. So the windup, which carries the ball from beside the plate to its centre in one tick, and a feint, which
// carries it back, move nothing. Once a dead-ball return's ball play has settled, the camera glides smoothly back to
// home so the crossing and the incoming pallopoika toss flow straight into the next play with no cut.
CameraSubject camera_subject(const MatchSession* match)
{
    const BallInfo* ball = &match->ball;
    const Vector3D still = {0.0f, 0.0f, 0.0f};
    if (match->return_play.kind != RETURN_NONE && match->return_play.dead_ball_settled) {
        return (CameraSubject){{0.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f}, still};
    }
    const float from_home = sqrtf(ball->location.x * ball->location.x + ball->location.z * ball->location.z);
    if (ball->holder >= 0 && from_home < HOME_RADIUS) {
        return (CameraSubject){{0.0f, ball->location.y, 0.0f}, still};
    }
    return (CameraSubject){ball->location, ball->moving ? ball->velocity : still};
}

void camera_view_snap(CameraView* view, CameraSubject subject)
{
    view->focus = focus_of(subject.location);
    view->focus_velocity = focus_of(subject.velocity);
    view->pose = batting_view(view->focus);
    view->last_pose = view->pose;
}

void camera_view_after_tick(CameraView* view, CameraSubject subject, const TickFacts* facts)
{
    if (facts->world_reset && !facts->return_completed_smoothly) {
        camera_view_snap(view, subject);
        return;
    }
    const Vector3D ahead = {
        subject.location.x + CAMERA_LEAD_TICKS * subject.velocity.x,
        subject.location.y + CAMERA_LEAD_UP_TICKS * subject.velocity.y,
        subject.location.z + CAMERA_LEAD_TICKS * subject.velocity.z,
    };
    const Vector3D goal = focus_of(ahead);
    spring_step(&view->focus.x, &view->focus_velocity.x, goal.x);
    spring_step(&view->focus.y, &view->focus_velocity.y, goal.y);
    spring_step(&view->focus.z, &view->focus_velocity.z, goal.z);
    view->last_pose = view->pose;
    view->pose = batting_view(view->focus);
}

static Vector3D lerp(Vector3D a, Vector3D b, float t)
{
    return (Vector3D){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

CameraPose camera_view_pose_at(const CameraView* view, double alpha)
{
    return (CameraPose){
        .eye = lerp(view->last_pose.eye, view->pose.eye, (float)alpha),
        .target = lerp(view->last_pose.target, view->pose.target, (float)alpha),
    };
}
