#include "camera_view.h"

#include <math.h>
#include "display.h"
#include "field.h"

// How quickly the camera settles: the time constant of its springs, in ticks (0.3 s at 50 Hz). Critically
// damped, so they arrive without overshooting.
#define CAMERA_SETTLE_TICKS 15.0f
// The shot opens quickly, to catch a runner setting off, and closes gently once the play is over.
#define CAMERA_OPEN_TICKS 8.0f
#define CAMERA_CLOSE_TICKS 30.0f
// The camera aims this far ahead of the play. A critically damped spring chasing a goal that moves at a
// steady rate trails it by twice its time constant; aiming that far ahead cancels the trail, so the camera
// keeps the ball and the runners framed, and leans into where a hit is going.
#define CAMERA_LEAD_TICKS (2.0f * CAMERA_SETTLE_TICKS)
// The focus rides at half the ball's height, so a high ball tilts the view without dragging the field out of it.
#define CAMERA_FOCUS_HEIGHT_SHARE 0.5f

// The batting view: the eye stands this far above and behind the focus, and keeps this share of the
// focus's depth, so it follows a hit out into the field without catching up with it.
#define CAMERA_HEIGHT 3.0f
#define CAMERA_DISTANCE 12.0f
#define CAMERA_DEPTH_FOLLOW 0.7f
#define CAMERA_SIDE_FOLLOW 0.1f
// A ball behind home, past HOME_RADIUS, pulls the eye up and well back over this much more depth, and
// further still the wider it is.
#define CAMERA_BEHIND_RAMP HOME_RADIUS
#define CAMERA_BEHIND_HEIGHT 5.0f
#define CAMERA_BEHIND_DISTANCE 15.0f

// The widest shot: from high behind home, looking at the middle of the play, where the whole field fits.
// The camera widens from the batting view toward it only as far as it must to keep the ball and every
// running batter inside this share of the screen's half-width and half-height — clear of the edges, and
// higher above the bottom, where the HUD sits.
static const Vector3D CAMERA_WIDE_EYE = {0.0f, 32.0f, 36.0f};
#define CAMERA_FIT_SIDE 0.85f
#define CAMERA_FIT_TOP 0.8f
#define CAMERA_FIT_BOTTOM 0.6f
// Halvings of the width when finding the narrowest shot that fits: a 4096th of the way is finer than a frame shows.
#define CAMERA_FIT_STEPS 12

static const Vector3D CAMERA_UP = {0.0f, 1.0f, 0.0f};

static float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

static Vector3D add(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x + b.x, a.y + b.y, a.z + b.z};
}

static Vector3D minus(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x - b.x, a.y - b.y, a.z - b.z};
}

static Vector3D scaled(Vector3D a, float s)
{
    return (Vector3D){a.x * s, a.y * s, a.z * s};
}

static float dot(Vector3D a, Vector3D b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static Vector3D cross(Vector3D a, Vector3D b)
{
    return (Vector3D){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static Vector3D unit(Vector3D a)
{
    return scaled(a, 1.0f / sqrtf(dot(a, a)));
}

static Vector3D lerp(Vector3D a, Vector3D b, float t)
{
    return add(a, scaled(minus(b, a), t));
}

// One tick of a critically damped spring pulling x toward goal, solved exactly rather than stepped, so it
// cannot ring or blow up whatever the rate.
static void spring_step(float* x, float* velocity, float goal, float settle_ticks)
{
    const float rate = 1.0f / settle_ticks;
    const float decay = expf(-rate);
    const float offset = *x - goal;
    const float drift = *velocity + rate * offset;
    *x = goal + (offset + drift) * decay;
    *velocity = (*velocity - rate * drift) * decay;
}

static void spring_step_point(Vector3D* x, Vector3D* velocity, Vector3D goal)
{
    spring_step(&x->x, &velocity->x, goal.x, CAMERA_SETTLE_TICKS);
    spring_step(&x->y, &velocity->y, goal.y, CAMERA_SETTLE_TICKS);
    spring_step(&x->z, &velocity->z, goal.z, CAMERA_SETTLE_TICKS);
}

static Vector3D ahead(CameraSubject subject)
{
    return add(subject.location, scaled(subject.velocity, CAMERA_LEAD_TICKS));
}

static Vector3D focus_of(Vector3D location)
{
    return (Vector3D){location.x, CAMERA_FOCUS_HEIGHT_SHARE * location.y, location.z};
}

// The points the shot must hold: the focus, and each running batter where he is and where he is going.
#define CAMERA_MAX_PLAY_POINTS (1 + 2 * CAMERA_MAX_RUNNERS)
typedef struct {
    int count;
    Vector3D points[CAMERA_MAX_PLAY_POINTS];
} PlayPoints;

static PlayPoints play_points(Vector3D focus, const CameraSubjects* subjects)
{
    PlayPoints play = {.count = 1, .points = {focus}};
    for (int i = 0; i < subjects->runner_count; i++) {
        play.points[play.count++] = subjects->runners[i].location;
        play.points[play.count++] = ahead(subjects->runners[i]);
    }
    return play;
}

// The middle of the play: the middle of the box around its points.
static Vector3D play_centre(const PlayPoints* play)
{
    Vector3D low = play->points[0], high = play->points[0];
    for (int i = 1; i < play->count; i++) {
        const Vector3D p = play->points[i];
        low = (Vector3D){fminf(low.x, p.x), fminf(low.y, p.y), fminf(low.z, p.z)};
        high = (Vector3D){fmaxf(high.x, p.x), fmaxf(high.y, p.y), fmaxf(high.z, p.z)};
    }
    return scaled(add(low, high), 0.5f);
}

// The batting view of a focus.
static CameraPose batting_view(Vector3D focus)
{
    const float behind = clamp01((focus.z - HOME_RADIUS) / CAMERA_BEHIND_RAMP);
    const float width = fabsf(focus.x);
    CameraPose pose = {.target = focus};
    pose.eye.x = CAMERA_SIDE_FOLLOW * focus.x;
    pose.eye.y = focus.y - 0.1f * focus.z + CAMERA_HEIGHT + behind * (CAMERA_BEHIND_HEIGHT + width / 3.0f);
    pose.eye.z = CAMERA_DEPTH_FOLLOW * focus.z + CAMERA_DISTANCE + behind * (CAMERA_BEHIND_DISTANCE + width / 2.0f);
    return pose;
}

// The shot a width of the way from the batting view to the widest one, which looks at the play's centre.
static CameraPose camera_shot(Vector3D focus, float width, Vector3D centre)
{
    const CameraPose near = batting_view(focus);
    return (CameraPose){
        .eye = lerp(near.eye, CAMERA_WIDE_EYE, width),
        .target = lerp(near.target, centre, width),
    };
}

// Whether a point is inside the screen's fitting box from this pose.
static bool pose_fits(CameraPose pose, Vector3D point)
{
    const Vector3D forward = unit(minus(pose.target, pose.eye));
    const Vector3D right = unit(cross(forward, CAMERA_UP));
    const Vector3D up = cross(right, forward);
    const Vector3D to_point = minus(point, pose.eye);
    const float depth = dot(to_point, forward);
    if (depth <= 0.0f) return false;
    const float half_height = depth * tanf(PERSPECTIVE_FOV_Y_DEGREES * PI / 360.0f);
    const float across = dot(to_point, right) / (half_height * PERSPECTIVE_ASPECT_RATIO);
    const float upward = dot(to_point, up) / half_height;
    return fabsf(across) <= CAMERA_FIT_SIDE && upward <= CAMERA_FIT_TOP && upward >= -CAMERA_FIT_BOTTOM;
}

static bool shot_fits(Vector3D focus, float width, const PlayPoints* play)
{
    const CameraPose pose = camera_shot(focus, width, play_centre(play));
    for (int i = 0; i < play->count; i++) {
        if (!pose_fits(pose, play->points[i])) return false;
    }
    return true;
}

// The narrowest shot that holds the whole play. With nobody running it is the batting view itself; a
// spread the widest shot cannot hold gets the widest shot.
static float width_to_fit(Vector3D focus, const PlayPoints* play)
{
    if (shot_fits(focus, 0.0f, play)) return 0.0f;
    float narrow = 0.0f, wide = 1.0f;
    for (int step = 0; step < CAMERA_FIT_STEPS; step++) {
        const float middle = 0.5f * (narrow + wide);
        if (shot_fits(focus, middle, play)) {
            wide = middle;
        } else {
            narrow = middle;
        }
    }
    return wide;
}

CameraSubjects camera_subjects(const MatchSession* match)
{
    const BallInfo* ball = &match->ball;
    CameraSubjects subjects = {
        .ball = {ball->location, ball->moving ? ball->velocity : (Vector3D){0.0f, 0.0f, 0.0f}},
    };
    for (int i = 0; i < 2 * PLAYERS_IN_TEAM + JOKER_COUNT && subjects.runner_count < CAMERA_MAX_RUNNERS; i++) {
        const PlayerInfo* player = &match->players[i];
        if (player->side == TEAM_BATTING && player->motion.running && player->motion.moving) {
            subjects.runners[subjects.runner_count++] = (CameraSubject){player->body.location, player->body.velocity};
        }
    }
    return subjects;
}

void camera_view_snap(CameraView* view, CameraSubjects subjects)
{
    view->focus = focus_of(subjects.ball.location);
    view->focus_velocity = focus_of(subjects.ball.velocity);
    const PlayPoints play = play_points(view->focus, &subjects);
    view->width = width_to_fit(view->focus, &play);
    view->width_velocity = 0.0f;
    view->centre = play_centre(&play);
    view->centre_velocity = (Vector3D){0.0f, 0.0f, 0.0f};
    view->pose = camera_shot(view->focus, view->width, view->centre);
    view->last_pose = view->pose;
}

void camera_view_after_tick(CameraView* view, CameraSubjects subjects, const TickFacts* facts)
{
    if (facts->world_reset) {
        camera_view_snap(view, subjects);
        return;
    }
    spring_step_point(&view->focus, &view->focus_velocity, focus_of(ahead(subjects.ball)));
    const PlayPoints play = play_points(view->focus, &subjects);
    const float width = width_to_fit(view->focus, &play);
    spring_step(
        &view->width, &view->width_velocity, width, width > view->width ? CAMERA_OPEN_TICKS : CAMERA_CLOSE_TICKS
    );
    spring_step_point(&view->centre, &view->centre_velocity, play_centre(&play));

    view->last_pose = view->pose;
    view->pose = camera_shot(view->focus, view->width, view->centre);
}

CameraPose camera_view_pose_at(const CameraView* view, double alpha)
{
    return (CameraPose){
        .eye = lerp(view->last_pose.eye, view->pose.eye, (float)alpha),
        .target = lerp(view->last_pose.target, view->pose.target, (float)alpha),
    };
}
