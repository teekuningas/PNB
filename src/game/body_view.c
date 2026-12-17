#include "body_view.h"

#include "actions_pure/throwing_physics.h" // the gather's length for a declared power, and the longest
#include "actions_pure/pitching_physics.h" // the pitch windup's physical segments
#include "body_pose.h"

// A clock-driven clip's frame: its ticks over the ticks each frame lasts.
static float clock_frame(const PlayerAnimation* animation)
{
    return (animation->ticks_per_frame > 0) ? (float)animation->frame_tick / (float)animation->ticks_per_frame : 0.0f;
}

static BodyMoment played(BodyClipId clip, const PlayerAnimation* animation)
{
    return (BodyMoment){clip, clock_frame(animation), 0.0f, BODY_DRESS_BARE};
}

// A walk or a run comes round: PlayerView's clock wraps at the clip's frame count.
static BodyMoment looped(BodyClipId clip, const PlayerAnimation* animation)
{
    return (BodyMoment){clip, clock_frame(animation), (float)animation->frame_count, BODY_DRESS_BARE};
}

static BodyMoment held(BodyClipId clip, float frame)
{
    return (BodyMoment){clip, frame, 0.0f, BODY_DRESS_BARE};
}

// Through `frames` frames, 0 to the last, over `ticks` ticks of a segment, `t` ticks in.
static float through_segment(float t, int ticks, int frames)
{
    const float f = t * (float)(frames - 1) / (float)ticks;
    return (f < 0.0f) ? 0.0f : ((f > (float)(frames - 1)) ? (float)(frames - 1) : f);
}

// The pitch windup follows the engine's windup clock in its three segments: down into the crouch, held there for as
// long as the pitch's power asks, then up; timing dictates the motion, never the reverse.
static BodyMoment pitch_windup_moment(const MatchSession* match)
{
    const CatchingAction* action = &match->catching_action;
    if (action->kind != CATCHING_ACTION_PITCHING) return held(BODY_CLIP_STAND_BALL, 0.0f);
    const float t = (float)action->timer;
    const int crouch = pitch_windup_crouch_frames(action->as.pitch.power);
    if (t < (float)PITCH_WINDUP_DOWN_FRAMES) {
        return held(BODY_CLIP_PITCH_DOWN, through_segment(t, PITCH_WINDUP_DOWN_FRAMES, PITCH_DOWN_MAX));
    }
    if (t < (float)crouch) return held(BODY_CLIP_PITCH_DOWN, (float)(PITCH_DOWN_MAX - 1));
    return held(BODY_CLIP_PITCH_UP, through_segment(t - (float)crouch, PITCH_WINDUP_UP_FRAMES, PITCH_UP_MAX));
}

// The throw's gather follows the engine's windup clock, so every producer's throw winds up alike, and it is fully
// wound as the ball leaves: over the windup the declared power asks for, or, while no power is known yet, over the
// longest windup, resting fully wound at its end.
static BodyMoment throw_windup_moment(const MatchSession* match)
{
    const CatchingAction* action = &match->catching_action;
    if (action->kind != CATCHING_ACTION_THROWING) return held(BODY_CLIP_STAND_BALL, 0.0f);
    const int windup =
        action->as.throw.powered ? throw_windup_total_frames(action->as.throw.power) : THROW_WINDUP_MAX_FRAMES;
    return held(BODY_CLIP_THROW_LOAD, through_segment((float)action->timer, windup, THROW_LOAD_FRAMES));
}

BodyMoment body_moment_of(const PlayerAnimation* animation, const MatchSession* match)
{
    switch (animation->model) {
    case PLAYER_ANIM_STAND_NO_BALL:
        return held(BODY_CLIP_STAND_GLOVE, 0.0f);
    case PLAYER_ANIM_STAND_WITH_BALL:
        return held(BODY_CLIP_STAND_BALL, 0.0f);
    case PLAYER_ANIM_WALK_NO_BALL:
        return looped(BODY_CLIP_WALK_GLOVE, animation);
    case PLAYER_ANIM_WALK_WITH_BALL:
        return looped(BODY_CLIP_WALK_BALL, animation);
    case PLAYER_ANIM_RUN_NO_BALL:
        return looped(BODY_CLIP_RUN_GLOVE, animation);
    case PLAYER_ANIM_RUN_WITH_BALL:
        return looped(BODY_CLIP_RUN_BALL, animation);
    case PLAYER_ANIM_PITCH_WINDUP:
        return pitch_windup_moment(match);
    case PLAYER_ANIM_PITCH_THROW:
        return played(BODY_CLIP_PITCH_FINISH, animation);
    case PLAYER_ANIM_THROW_WINDUP:
        return throw_windup_moment(match);
    case PLAYER_ANIM_THROW_RELEASE:
        return played(BODY_CLIP_THROW_RELEASE, animation);
    case PLAYER_ANIM_STAND_BARE:
        return held(BODY_CLIP_STAND_BARE, 0.0f);
    case PLAYER_ANIM_WALK_BARE:
        return looped(BODY_CLIP_WALK_BARE, animation);
    case PLAYER_ANIM_RUN_BARE:
        return looped(BODY_CLIP_RUN_BARE, animation);
    case PLAYER_ANIM_BATTER_READY:
        return held(BODY_CLIP_READY, 0.0f);
    case PLAYER_ANIM_BAT_SWING_1:
        return played(BODY_CLIP_SWING, animation);
    case PLAYER_ANIM_BAT_SWING_2:
        return played(BODY_CLIP_BUNT, animation);
    case PLAYER_ANIM_BAT_SWING_3:
        return played(BODY_CLIP_WITHDRAW, animation);
    }
    return held(BODY_CLIP_STAND_BARE, 0.0f);
}

// What player `id` carries: the bat while he holds it, the glove while he wears it, else nothing.
static BodyDress body_dress_of(const MatchSession* match, int id)
{
    if (player_holds_bat(match, id)) return BODY_DRESS_BAT;
    return player_wears_glove(match, id) ? BODY_DRESS_GLOVE : BODY_DRESS_BARE;
}

// A player's moment: his clip's, in what he carries. The pallopoika carries nothing but the ball he tosses.
static BodyMoment player_moment(const PlayerView* players, const MatchSession* match, int id)
{
    BodyMoment moment = body_moment_of(&players->players[id], match);
    moment.dress = body_dress_of(match, id);
    return moment;
}

static BodyMotion still_at(BodyMoment moment)
{
    return (BodyMotion){.previous = moment, .now = moment, .fade_ticks = BODY_FADE_TICKS};
}

// How far a fade has come a fraction `alpha` of a tick past the last one: eased in and out.
static float fade_weight(int fade_ticks, double alpha)
{
    float w = ((float)fade_ticks + (float)alpha) / (float)BODY_FADE_TICKS;
    w = (w > 1.0f) ? 1.0f : w;
    return w * w * (3.0f - 2.0f * w);
}

// How far a body's clip moved on in a tick, in frames: a loop coming round its end is still moving forward.
static float advance(BodyMoment from, BodyMoment to)
{
    float forward = to.frame - from.frame;
    if (to.cycle > 0.0f && forward < 0.0f) forward += to.cycle;
    return forward;
}

// A clip played on moves forward by at most a frame a tick (a frame lasts at least a tick); anything else is a jump.
static bool jumped(BodyMoment from, BodyMoment to)
{
    const float forward = advance(from, to);
    return to.clip != from.clip || forward < 0.0f || forward > 1.0f;
}

static void step(BodyMotion* motion, const BodyData* bodies, BodyMoment moment, bool world_reset)
{
    if (world_reset) {
        *motion = still_at(moment);
        return;
    }
    if (jumped(motion->now, moment)) {
        // The fade begins where the body was drawn as the tick ended, a fade still under way included.
        BodyPose drawn = {0}; // bones past the rig's stay zero, so two views of the same moments are byte-identical
        body_motion_pose_at(motion, bodies, 1.0, &drawn);
        motion->fading_from = drawn;
        motion->fade_ticks = 0;
    } else if (motion->fade_ticks < BODY_FADE_TICKS) {
        motion->fade_ticks++;
    }
    motion->previous = motion->now;
    motion->now = moment;
}

void body_view_init(BodyView* view, const PlayerView* players, const MatchSession* match)
{
    for (int i = 0; i < TOTAL_PLAYERS; i++)
        view->players[i] = still_at(player_moment(players, match, i));
    view->pallopoika = still_at(body_moment_of(&players->pallopoika, match));
}

void body_view_after_tick(
    BodyView* view, const BodyData* bodies, const PlayerView* players, const MatchSession* match, bool world_reset
)
{
    for (int i = 0; i < TOTAL_PLAYERS; i++)
        step(&view->players[i], bodies, player_moment(players, match, i), world_reset);
    step(&view->pallopoika, bodies, body_moment_of(&players->pallopoika, match), world_reset);
}

static void hold(BodyMotion* motion)
{
    motion->previous = motion->now;
    if (motion->fade_ticks < BODY_FADE_TICKS) motion->fade_ticks++;
}

void body_view_hold(BodyView* view)
{
    for (int i = 0; i < TOTAL_PLAYERS; i++)
        hold(&view->players[i]);
    hold(&view->pallopoika);
}

void body_motion_pose_at(const BodyMotion* motion, const BodyData* data, double alpha, BodyPose* out)
{
    const int bones = data->rig.bone_count;
    // Between the last two ticks, unless the clip jumped between them (then the fade carries the body).
    const float frame = jumped(motion->previous, motion->now)
                            ? motion->now.frame
                            : motion->previous.frame + advance(motion->previous, motion->now) * (float)alpha;
    if (motion->fade_ticks >= BODY_FADE_TICKS) {
        body_clip_sample(&data->clips[motion->now.clip], bones, frame, out);
        return;
    }
    BodyPose target;
    body_clip_sample(&data->clips[motion->now.clip], bones, frame, &target);
    body_pose_blend(&motion->fading_from, &target, bones, fade_weight(motion->fade_ticks, alpha), out);
}
