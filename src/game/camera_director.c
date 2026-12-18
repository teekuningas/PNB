#include "camera_director.h"

#include <stddef.h>

#define TICK_SECONDS ((float)UPDATE_INTERVAL / 1000.0f)
// The glide from a reel down into the camera that follows the ball.
#define GLIDE_TICKS 150

static const CameraReel* reel_of_return(const ReturnPlayState* rp)
{
    switch (rp->kind) {
    case RETURN_ENTRANCE:
        return (rp->entrance == ENTRANCE_TOSS) ? &CAMERA_REEL_WALK_OUT_FROM_TOSS : &CAMERA_REEL_WALK_OUT;
    case RETURN_SIDE_CHANGE:
        return &CAMERA_REEL_SIDE_CHANGE;
    case RETURN_BREAK_EXIT:
        return &CAMERA_REEL_INTO_THE_DUGOUTS;
    case RETURN_MATCH_END:
        return &CAMERA_REEL_VOITTORINKI;
    case RETURN_NONE:
    case RETURN_FOUL:
    case RETURN_CONTEST_PAIR:
        break;
    }
    return NULL;
}

static void follow_the_ball(CameraDirector* director)
{
    *director = (CameraDirector){.reel = NULL, .glide_ticks = -1};
}

// The reel of the dead ball under way, on the World's clock of it, once the reel has opened.
static void frame_the_world(CameraDirector* director, const MatchSession* match)
{
    const CameraReel* reel = reel_of_return(&match->return_play);
    const int ticks =
        (reel != NULL) ? match->return_play.phase_ticks - (int)(reel->opens_after / TICK_SECONDS + 0.5f) : -1;
    if (ticks < 0) {
        follow_the_ball(director);
        return;
    }
    *director = (CameraDirector){.reel = reel, .ticks = ticks, .glide_ticks = -1};
}

// Play has begun when anyone may act on the ball: a windup, a ball in flight, a batter facing a pitch.
static bool play_has_begun(const MatchSession* match, const TickFacts* facts)
{
    return match->catching_action.kind != CATCHING_ACTION_NONE || match->ball.pitch_in_flight ||
           match->ball.batted_in_flight || match->at_bat.cycle == BATTING_CYCLE_FACING_PITCH || facts->pitch_released ||
           facts->bat_met_ball;
}

void camera_director_init(CameraDirector* director)
{
    follow_the_ball(director);
}

void camera_director_enter_match(CameraDirector* director, const MatchSession* match)
{
    frame_the_world(director, match);
}

void camera_director_after_tick(CameraDirector* director, const MatchSession* match, const TickFacts* facts)
{
    // A reset ends every dead ball. Walked to its end, the reel's clock stops where the teams arrived and the camera
    // glides down from there; skipped, it cuts to the ball.
    if (facts->world_reset) {
        if (facts->return_completed_smoothly && director->reel != NULL && director->glide_ticks < 0) {
            director->glide_ticks = 0;
        } else {
            follow_the_ball(director);
        }
        return;
    }
    if (director->glide_ticks >= 0 && match->return_play.kind == RETURN_NONE) {
        director->glide_ticks++;
        if (director->glide_ticks >= GLIDE_TICKS || play_has_begun(match, facts)) follow_the_ball(director);
        return;
    }
    frame_the_world(director, match);
}

void camera_director_after_match(CameraDirector* director)
{
    if (director->reel != &CAMERA_REEL_VOITTORINKI) {
        *director = (CameraDirector){.reel = &CAMERA_REEL_VOITTORINKI, .ticks = 0, .glide_ticks = -1};
        return;
    }
    director->ticks++;
}

void camera_director_hold_dugouts(CameraDirector* director)
{
    if (director->reel != &CAMERA_REEL_INTO_THE_DUGOUTS) {
        *director = (CameraDirector){.reel = &CAMERA_REEL_INTO_THE_DUGOUTS, .ticks = 0, .glide_ticks = -1};
    }
}

static Vector3D between(Vector3D a, Vector3D b, float w)
{
    return (Vector3D){a.x + (b.x - a.x) * w, a.y + (b.y - a.y) * w, a.z + (b.z - a.z) * w};
}

CameraPose camera_director_pose_at(const CameraDirector* director, const CameraView* play_view, double alpha)
{
    if (director->reel == NULL) return camera_view_pose_at(play_view, alpha);
    const bool gliding = director->glide_ticks >= 0;
    const float reel_ticks = (float)director->ticks + (gliding ? 0.0f : (float)alpha);
    const CameraPose on_reel = camera_reel_pose(director->reel, reel_ticks * TICK_SECONDS);
    if (!gliding) return on_reel;
    float u = ((float)director->glide_ticks + (float)alpha) / (float)GLIDE_TICKS;
    u = (u > 1.0f) ? 1.0f : u;
    const float w = u * u * (3.0f - 2.0f * u);
    const CameraPose ball = camera_view_pose_at(play_view, alpha);
    return (CameraPose){.eye = between(on_reel.eye, ball.eye, w), .target = between(on_reel.target, ball.target, w)};
}
