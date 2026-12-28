#include "camera_view.h"

#include <math.h>
#include "field.h"

// How quickly the camera settles on the ball: the time constant of its spring, in ticks (0.3 s at 50 Hz).
// Critically damped, so it arrives without overshooting.
#define CAMERA_SETTLE_TICKS 15.0f
// The camera aims this far ahead of the ball. A critically damped spring chasing a goal that moves at a steady
// rate trails it by twice its time constant; aiming that far ahead cancels the trail, so the camera keeps the ball
// in the picture, and leans into where a hit is going.
#define CAMERA_LEAD_TICKS (2.0f * CAMERA_SETTLE_TICKS)
// The focus rides a little over half way up to the ball: enough that the highest pitch stays under the top edge, and no
// more, so the field stays in the view below it.
#define CAMERA_FOCUS_HEIGHT_SHARE 0.55f

// The batting view: the eye stands this high above the ground and this far behind the focus, close enough that the
// batter is large and far enough that the ring of home fits a wide screen. Its height ignores the ball's: a rising
// pitch tilts the view rather than craning the camera up after it.
#define CAMERA_HEIGHT 3.9f
#define CAMERA_DISTANCE 11.5f
// It keeps this share of the focus's depth, so it follows a hit out into the field and a deep play is seen close.
#define CAMERA_DEPTH_FOLLOW 0.82f
// It climbs this much for every metre the focus is out, to look over the infield.
#define CAMERA_CLIMB 0.1f
// It walks sideways with the focus, so the view stays parallel to the field instead of turning after the ball, and
// eases off towards the side walls: it never passes them, and a ball at the foot of a stand is seen from inside.
#define CAMERA_SIDE_LIMIT ARENA_RIGHT_WALL_X
// A ball behind home, past HOME_RADIUS, pulls the eye smoothly back and slightly up, looking cleanly
// underneath the Saarikenttä-style open-back main stand canopy roof.
#define CAMERA_BEHIND_RAMP HOME_RADIUS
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
    return (Vector3D){location.x, CAMERA_FOCUS_HEIGHT_SHARE * location.y, location.z};
}

// The batting view of a focus.
static CameraPose batting_view(Vector3D focus)
{
    const float behind = clamp01((focus.z - HOME_RADIUS) / CAMERA_BEHIND_RAMP);
    const float width = fabsf(focus.x);
    CameraPose pose = {.target = focus};
    pose.eye.x = CAMERA_SIDE_LIMIT * tanhf(focus.x / CAMERA_SIDE_LIMIT);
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
        subject.location.y + CAMERA_LEAD_TICKS * subject.velocity.y,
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
