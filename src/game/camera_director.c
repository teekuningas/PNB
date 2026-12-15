#include "camera_director.h"

#include <math.h>
#include <stddef.h>

#define DIRECTOR_TICK_DT (0.02f)
#define DIRECTOR_OPENING_DURATION_SECONDS (3.0f)
#define DIRECTOR_OPENING_TICKS 150
#define DIRECTOR_REACTION_HOLD_TICKS 35

static Vector3D lerp_vec3(Vector3D a, Vector3D b, float t)
{
    return (Vector3D){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

static float clamp01(float v)
{
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static float smoothstep01(float u)
{
    const float c = clamp01(u);
    return c * c * (3.0f - 2.0f * c);
}

CameraPose camera_director_rig_pose(CameraRig rig, float time_seconds)
{
    const float t = (time_seconds < 0.0f) ? 0.0f : time_seconds;
    const CameraPose play_home = {
        .eye = {0.0f, 3.725f, 12.0f},
        .target = {0.0f, 0.725f, 0.0f},
    };

    switch (rig) {
    case CAMERA_RIG_ESTABLISHING: {
        // Warm, closer elevated ballpark arrival gliding smoothly down into the exact behind-home PLAY seat
        // over 3.0 seconds: frames players at home, terracotta sand, horseshoe stands, scoreboard, and lake.
        const float s = smoothstep01(t / DIRECTOR_OPENING_DURATION_SECONDS);
        const Vector3D start_eye = {-14.0f, 8.6f, 15.5f};
        const Vector3D start_target = {1.0f, 1.8f, -24.0f};
        return (CameraPose){
            .eye = lerp_vec3(start_eye, play_home.eye, s),
            .target = lerp_vec3(start_target, play_home.target, s),
        };
    }
    case CAMERA_RIG_SIDE_CHANGE: {
        // Calm, continuous first-base sideline dolly keeping home plate & dugouts in lower-left,
        // crossing teams across the sunlit terracotta sand, and the scoreboard & lake cleanly inside
        // the upper-right horizon.
        const float u = 1.0f - expf(-t * 0.14f);
        const Vector3D start_eye = {24.0f, 7.8f, 15.5f};
        const Vector3D end_eye = {14.5f, 6.2f, 5.5f};
        const Vector3D start_target = {2.5f, 1.8f, -18.0f};
        const Vector3D end_target = {0.5f, 1.8f, -26.0f};
        return (CameraPose){
            .eye = lerp_vec3(start_eye, end_eye, u),
            .target = lerp_vec3(start_target, end_target, u),
        };
    }
    case CAMERA_RIG_CELEBRATION: {
        // Warm low hero sweep near home plate looking back across home toward the cheering grandstand.
        const float u = 1.0f - expf(-t * 0.16f);
        const float az = 0.52f + 0.56f * u;
        const float radius = 15.5f;
        const float cx = 0.0f;
        const float cz = 1.5f;
        return (CameraPose){
            .eye = {cx + sinf(az) * radius, 3.5f, cz - cosf(az) * radius},
            .target = {-0.5f, 2.0f, 3.5f},
        };
    }
    case CAMERA_RIG_PLAY:
    default:
        return play_home;
    }
}

static void cut_to_rig(CameraDirector* director, CameraRig rig, bool hard_cut)
{
    director->active_rig = rig;
    director->rig_ticks = 0;
    director->cut_this_tick = hard_cut;
    if (rig != CAMERA_RIG_PLAY) {
        director->pose = camera_director_rig_pose(rig, 0.0f);
        director->last_pose = director->pose;
    }
}

void camera_director_init(CameraDirector* director)
{
    if (director == NULL) return;
    *director = (CameraDirector){
        .active_rig = CAMERA_RIG_PLAY,
    };
}

void camera_director_enter_match(CameraDirector* director, const MatchSession* match)
{
    if (director == NULL) return;
    camera_director_init(director);

    // Arm the calm 3-second opening glide-in only when entering a fresh half-inning before live play starts.
    if (match != NULL && match->return_play.kind == RETURN_NONE && match->ball.holder < 0 && match->ball.moving == 1 &&
        match->catching_action.kind == CATCHING_ACTION_NONE && !match->ball.pitch_in_flight &&
        !match->ball.batted_in_flight) {
        director->opening_intro_active = true;
        cut_to_rig(director, CAMERA_RIG_ESTABLISHING, true);
    }
}

void camera_director_after_tick(
    CameraDirector* director, const MatchSession* match, const TickFacts* facts, bool break_is_match_end
)
{
    if (director == NULL || match == NULL) return;

    director->cut_this_tick = false;

    // Any live-play reset immediately restores PLAY and clears opening/return bookkeeping.
    if (facts != NULL && facts->world_reset) {
        director->opening_intro_active = false;
        director->return_ticks = 0;
        if (director->active_rig != CAMERA_RIG_PLAY) {
            cut_to_rig(director, CAMERA_RIG_PLAY, true);
        }
        return;
    }

    const ReturnKind rkind = match->return_play.kind;

    // 1. Live play: NEVER cut away from PLAY. Only the calm opening glide-in may finish settling into
    //    the behind-home PLAY seat before the first pitch; any real pitch/play action restores PLAY immediately.
    if (rkind == RETURN_NONE) {
        director->return_ticks = 0;

        if (director->opening_intro_active) {
            const bool play_started = (match->catching_action.kind != CATCHING_ACTION_NONE) ||
                                      (match->ball.pitch_in_flight != 0) || (match->ball.batted_in_flight != 0) ||
                                      (match->at_bat.cycle == BATTING_CYCLE_FACING_PITCH) ||
                                      (facts != NULL && (facts->pitch_released || facts->bat_met_ball));
            if (play_started) {
                director->opening_intro_active = false;
                cut_to_rig(director, CAMERA_RIG_PLAY, true);
                return;
            }
            if (director->rig_ticks >= DIRECTOR_OPENING_TICKS) {
                // Seamless handoff: rig pose has already converged cleanly to PLAY at t = 3.0 s.
                director->opening_intro_active = false;
                cut_to_rig(director, CAMERA_RIG_PLAY, false);
                return;
            }
            director->last_pose = director->pose;
            director->rig_ticks++;
            director->pose =
                camera_director_rig_pose(CAMERA_RIG_ESTABLISHING, (float)director->rig_ticks * DIRECTOR_TICK_DT);
            return;
        }

        if (director->active_rig != CAMERA_RIG_PLAY) {
            cut_to_rig(director, CAMERA_RIG_PLAY, true);
        }
        return;
    }

    // 2. Dead-ball return active: any opening glide ends immediately.
    director->opening_intro_active = false;
    director->return_ticks++;

    // Ordinary fouls and Kotiutuskilpailu pair changes always remain on PLAY so over-the-fence flight,
    // stand bounces, lake splashes, and the smooth glide home play uninterrupted.
    CameraRig desired = CAMERA_RIG_PLAY;
    if (rkind == RETURN_SIDE_CHANGE && director->return_ticks >= DIRECTOR_REACTION_HOLD_TICKS) {
        desired = CAMERA_RIG_SIDE_CHANGE;
    } else if (rkind == RETURN_BREAK_EXIT && director->return_ticks >= DIRECTOR_REACTION_HOLD_TICKS) {
        desired = break_is_match_end ? CAMERA_RIG_CELEBRATION : CAMERA_RIG_SIDE_CHANGE;
    }

    if (desired != director->active_rig) {
        cut_to_rig(director, desired, true);
        return;
    }

    if (director->active_rig != CAMERA_RIG_PLAY) {
        director->last_pose = director->pose;
        director->rig_ticks++;
        director->pose = camera_director_rig_pose(director->active_rig, (float)director->rig_ticks * DIRECTOR_TICK_DT);
    }
}

CameraPose camera_director_pose_at(const CameraDirector* director, const CameraView* play_view, double alpha)
{
    if (director == NULL || director->active_rig == CAMERA_RIG_PLAY) {
        if (play_view == NULL) {
            return camera_director_rig_pose(CAMERA_RIG_PLAY, 0.0f);
        }
        if (director != NULL && director->cut_this_tick) {
            return play_view->pose;
        }
        return camera_view_pose_at(play_view, alpha);
    }

    if (director->cut_this_tick) {
        return director->pose;
    }
    return (CameraPose){
        .eye = lerp_vec3(director->last_pose.eye, director->pose.eye, (float)alpha),
        .target = lerp_vec3(director->last_pose.target, director->pose.target, (float)alpha),
    };
}
