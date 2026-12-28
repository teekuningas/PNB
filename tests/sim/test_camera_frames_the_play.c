#include <math.h>
#include "test_bodies.h"
#include <stdio.h>
#include "test_helpers.h"
#include "all_sims.h"
#include "sim_harness.h"
#include "game_screen.h"
#include "display.h"

// The camera over a real AI-vs-AI game, every tick of it: a reset is a clean cut; between resets the eye never
// jumps and the view never whips round; through every windup it holds still, while the batter watches his meter;
// the eye walks rather than flies; the ball stays in the picture, and so do fielders round it while it is loose. "In
// the picture" is the screen inside the HUD on the renderer's 16:9 perspective. "A jump" is a change in the eye's
// velocity from one tick to the next that no spring of the camera's makes.

#define CAMERA_SIM_FRAMES 15000 // two side changes and plenty of running, on this seed
#define CAMERA_LARGEST_SWERVE 1.5f // the springs change the eye's velocity by about one unit a tick at most
#define CAMERA_LARGEST_TURN_DEGREES 5.0f // the view turns two degrees a tick at most; the old camera whipped 69
#define CAMERA_BALL_FRAMED_SHARE 0.99 // a spring that only chases the ball's place lets it out one tick in twelve
#define CAMERA_UPRIGHT_BALL_FRAMED_SHARE                                                                               \
    0.90 // bare upright phone (9:20, 1080x2424) at PERSPECTIVE_WIDEST_FOV_Y_DEGREES (real touch viewport is wider)
#define CAMERA_UPRIGHT_ASPECT (1080.0f / 2424.0f)
#define CAMERA_LARGEST_EYE_STEP                                                                                        \
    0.5f // 25 m/s; a camera that aimed the spring's whole trail ahead flew at 40 after a hit
#define CAMERA_FIELDERS_SEEN_MEAN 4.0f // of nine, while the ball is loose; an eye close behind the ball saw fewer
#define CAMERA_WINDUP_STEP 0.001f // the camera that panned after the ball as the windup began moved 0.06 a tick

static Vector3D minus(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x - b.x, a.y - b.y, a.z - b.z};
}

static float dot(Vector3D a, Vector3D b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static float length(Vector3D a)
{
    return sqrtf(dot(a, a));
}

static Vector3D unit(Vector3D a)
{
    const float l = length(a);
    return (Vector3D){a.x / l, a.y / l, a.z / l};
}

// Whether the pose shows the point inside the HUD's frame at the given aspect and vertical FOV.
static int pose_frames_view(CameraPose pose, Vector3D point, float aspect, float fov_y_degrees)
{
    const Vector3D forward = unit(minus(pose.target, pose.eye));
    const Vector3D right = unit((Vector3D){-forward.z, 0.0f, forward.x});
    const Vector3D up = {
        right.y * forward.z - right.z * forward.y, right.z * forward.x - right.x * forward.z,
        right.x * forward.y - right.y * forward.x
    };
    const Vector3D to_point = minus(point, pose.eye);
    const float depth = dot(to_point, forward);
    if (depth <= 0.1f) return 0;
    const float half_height = depth * tanf(fov_y_degrees * PI / 360.0f);
    const float across = dot(to_point, right) / (half_height * aspect);
    const float upward = dot(to_point, up) / half_height;
    return fabsf(across) < 0.95f && upward > -0.75f && upward < 0.9f;
}

static int pose_frames(CameraPose pose, Vector3D point)
{
    return pose_frames_view(pose, point, PERSPECTIVE_ASPECT_RATIO, PERSPECTIVE_FOV_Y_DEGREES);
}

int test_the_camera_frames_every_play_without_a_jump(void)
{
    GameSetup setup;
    sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
    SimGame* g = sim_create(&setup, 43690u);
    ASSERT_NOT_NULL(g, "sim_create returned NULL");

    HudState hud = {.info_event = EVENT_NONE, .info_event_timer = -1};
    MatchSceneState view = {0};
    camera_view_snap(&view.camera, camera_subject(g->state->match));
    player_view_init(&view.players, g->state->match);

    int resets = 0, smooth_returns = 0, ball_framed = 0, ball_framed_upright = 0, ball_shown = 0, windup_ticks = 0,
        was_winding_up = 0;
    int side_change_reel_ticks = 0, glides = 0, loose_ticks = 0, fielders_seen = 0;
    float largest_step = 0.0f, largest_swerve = 0.0f, largest_turn = 0.0f, largest_windup_step = 0.0f;
    Vector3D last_velocity = {0.0f, 0.0f, 0.0f};
    int velocity_known = 0;
    for (int frame = 0; frame < CAMERA_SIM_FRAMES && g->state->screen == SCREEN_GAME; frame++) {
        update_game_screen(g->state, &hud, &view, test_bodies(), &g->menu, NULL, NULL);
        if (g->state->match->return_play.kind == RETURN_NONE && view.director.glide_ticks < 0) {
            ASSERT(view.director.reel == NULL, "the camera follows the ball on every frame of live play");
        }
        if (view.director.reel == &CAMERA_REEL_SIDE_CHANGE) {
            side_change_reel_ticks++;
        }
        // A walked return glides into play from its reel's last shot: the reels are timed so the teams arrive there.
        if (view.director.glide_ticks == 0 && !view.director.reel->loops) {
            glides++;
            ASSERT_EQ(
                view.director.reel->count - 1,
                camera_reel_shot_at(view.director.reel, (float)view.director.ticks * (float)UPDATE_INTERVAL / 1000.0f),
                "a walked return arrives on its reel's last shot"
            );
        }
        const CameraView* camera = &view.camera;
        const Vector3D velocity = minus(camera->pose.eye, camera->last_pose.eye);
        if (g->state->tick_facts.world_reset && !g->state->tick_facts.return_completed_smoothly) {
            resets++;
            ASSERT(length(velocity) == 0.0f, "a reset is a cut: nothing is interpolated across it");
            velocity_known = 0;
        } else {
            if (g->state->tick_facts.world_reset && g->state->tick_facts.return_completed_smoothly) {
                smooth_returns++;
            }
            if (g->state->match->return_play.kind == RETURN_NONE) {
                largest_step = fmaxf(largest_step, length(velocity));
            }
            const float swerve = length(minus(velocity, last_velocity));
            if (velocity_known && swerve > largest_swerve) largest_swerve = swerve;
            const Vector3D was = unit(minus(camera->last_pose.target, camera->last_pose.eye));
            const Vector3D is = unit(minus(camera->pose.target, camera->pose.eye));
            const float turn = acosf(fminf(1.0f, dot(was, is))) * 180.0f / (float)PI;
            if (turn > largest_turn) largest_turn = turn;
            last_velocity = velocity;
            velocity_known = 1;
        }
        const int winding_up = g->state->match->catching_action.kind == CATCHING_ACTION_PITCHING;
        if (winding_up && was_winding_up) {
            windup_ticks++;
            const float step = length(velocity) + length(minus(camera->pose.target, camera->last_pose.target));
            if (step > largest_windup_step) largest_windup_step = step;
        }
        was_winding_up = winding_up;
        if (g->state->match->ball.visible && !g->state->match->return_play.dead_ball_settled) {
            ball_shown++;
            ball_framed += pose_frames(camera->pose, g->state->match->ball.location);
            ball_framed_upright += pose_frames_view(
                camera->pose, g->state->match->ball.location, CAMERA_UPRIGHT_ASPECT, PERSPECTIVE_WIDEST_FOV_Y_DEGREES
            );
        }
        const MatchSession* match = g->state->match;
        if (match->return_play.kind == RETURN_NONE && match->ball.holder == -1 && !match->ball.pitch_in_flight) {
            loose_ticks++;
            for (int i = 0; i < TOTAL_PLAYERS; i++) {
                if (!player_is_fielding(match, i)) continue;
                fielders_seen += pose_frames(camera->pose, match->players[i].body.location);
            }
        }
    }
    printf(
        "    cuts=%d smooth_returns=%d largest swerve=%.2f turn=%.1f deg, windup step %.4f over %d ticks, ball framed "
        "%d/%d wide %d/%d upright, eye step %.2f, %.1f fielders seen round a loose ball\n",
        resets, smooth_returns, largest_swerve, largest_turn, largest_windup_step, windup_ticks, ball_framed,
        ball_shown, ball_framed_upright, ball_shown, largest_step, (float)fielders_seen / (float)loose_ticks
    );
    ASSERT(smooth_returns > 0, "the game crossed a walked return seamlessly without a cut");
    ASSERT(side_change_reel_ticks > 0, "the side changes were framed by their reel");
    ASSERT(glides > 0, "and walked returns glided into play");
    ASSERT(largest_swerve < CAMERA_LARGEST_SWERVE, "even across walked returns the eye never jumps");
    ASSERT(largest_turn < CAMERA_LARGEST_TURN_DEGREES, "and the view never whips round");
    ASSERT(windup_ticks > 1000, "pitchers wound up, so the windup was seen");
    ASSERT(largest_windup_step < CAMERA_WINDUP_STEP, "through every windup the camera holds still");
    ASSERT((double)ball_framed >= CAMERA_BALL_FRAMED_SHARE * ball_shown, "the ball stays in the picture");
    ASSERT(
        (double)ball_framed_upright >= CAMERA_UPRIGHT_BALL_FRAMED_SHARE * ball_shown,
        "the ball stays in the upright phone picture"
    );

    ASSERT(largest_step < CAMERA_LARGEST_EYE_STEP, "the eye never flies after the ball");
    ASSERT(
        (float)fielders_seen >= CAMERA_FIELDERS_SEEN_MEAN * (float)loose_ticks,
        "the fielders round a loose ball are seen"
    );

    sim_destroy(g);
    return TEST_PASSED;
}
