#include "test_helpers.h"
#include <math.h>
#include <string.h>
#include "actions/batting_system.h"
#include "actions_pure/throwing_physics.h"
#include "actions_pure/pitching_physics.h"
#include "body_load.h"
#include "body_pose.h"
#include "body_view.h"

// Every body is drawn between its last two ticks, as every place is: on a tick it is exactly that tick's moment, a
// change of clip or a jump within one fades from where the body was, a fade under way included, a loop coming round
// its end moves on, a reset cuts, a windup follows the engine's clock, and a match that has ended lets a fade finish.

static BodyData* bodies(void)
{
    static BodyData data;
    static int state = 0;
    if (state == 0) state = (body_data_load(&data, "data/bodies") == 0) ? 1 : -1;
    return (state == 1) ? &data : NULL;
}

static int same_pose(const BodyPose* a, const BodyPose* b, int bones)
{
    return memcmp(a->bones, b->bones, (size_t)bones * sizeof(BoneMove)) == 0;
}

static float pose_gap(const BodyPose* a, const BodyPose* b, int bones)
{
    float d = 0.0f;
    for (int i = 0; i < bones; i++) {
        for (int k = 0; k < 3; k++)
            d = fmaxf(d, fabsf(a->bones[i].location[k] - b->bones[i].location[k]));
        const float dot =
            a->bones[i].rotation[0] * b->bones[i].rotation[0] + a->bones[i].rotation[1] * b->bones[i].rotation[1] +
            a->bones[i].rotation[2] * b->bones[i].rotation[2] + a->bones[i].rotation[3] * b->bones[i].rotation[3];
        d = fmaxf(d, 1.0f - fabsf(dot));
    }
    return d;
}

static PlayerAnimation walking(int frame_tick)
{
    return (PlayerAnimation){
        .model = PLAYER_ANIM_WALK_NO_BALL, .frame_tick = frame_tick, .frame_count = 16, .ticks_per_frame = 3
    };
}

// A view of one walking body, the others standing.
static void start(BodyView* view, PlayerView* players, const MatchSession* match, PlayerAnimation first)
{
    memset(players, 0, sizeof(*players));
    for (int i = 0; i < TOTAL_PLAYERS; i++)
        players->players[i] = (PlayerAnimation){.model = PLAYER_ANIM_STAND_NO_BALL, .ticks_per_frame = 1};
    players->players[0] = first;
    body_view_init(view, players, match);
}

static void tick_to(BodyView* view, PlayerView* players, const MatchSession* match, PlayerAnimation next)
{
    players->players[0] = next;
    body_view_after_tick(view, bodies(), players, match, false, (Celebration){0});
}

int test_body_view_between_two_ticks_a_body_is_between_its_two_moments(void)
{
    BodyData* data = bodies();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    static MatchSession match;
    BodyView view;
    PlayerView players;
    start(&view, &players, &match, walking(6));
    tick_to(&view, &players, &match, walking(7));
    BodyPose drawn, expected;
    body_motion_pose_at(&view.players[0], data, 0.0, &drawn);
    body_clip_sample(&data->clips[BODY_CLIP_WALK_GLOVE], data->rig.bone_count, 2.0f, &expected);
    ASSERT(
        same_pose(&drawn, &expected, data->rig.bone_count), "on the tick before, the body is that tick's moment exactly"
    );
    body_motion_pose_at(&view.players[0], data, 0.5, &drawn);
    body_clip_sample(&data->clips[BODY_CLIP_WALK_GLOVE], data->rig.bone_count, 2.0f + 0.5f / 3.0f, &expected);
    ASSERT(
        pose_gap(&drawn, &expected, data->rig.bone_count) < 1e-6f, "half a tick on, it is half a tick into its clip"
    );
    return TEST_PASSED;
}

int test_body_view_a_change_of_clip_fades_from_where_the_body_was(void)
{
    BodyData* data = bodies();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    static MatchSession match;
    BodyView view;
    PlayerView players;
    start(&view, &players, &match, walking(20));
    BodyPose before, drawn, standing;
    body_motion_pose_at(&view.players[0], data, 1.0, &before);
    tick_to(&view, &players, &match, (PlayerAnimation){.model = PLAYER_ANIM_STAND_NO_BALL, .ticks_per_frame = 1});
    ASSERT(view.players[0].fade_ticks == 0, "standing still after a walk begins a fade");
    body_motion_pose_at(&view.players[0], data, 0.0, &drawn);
    ASSERT(same_pose(&drawn, &before, data->rig.bone_count), "the fade starts exactly where the walk left the body");
    body_clip_sample(&data->clips[BODY_CLIP_STAND_GLOVE], data->rig.bone_count, 0.0f, &standing);
    const PlayerAnimation stand = {.model = PLAYER_ANIM_STAND_NO_BALL, .ticks_per_frame = 1};
    for (int t = 0; t < BODY_FADE_TICKS / 2; t++)
        tick_to(&view, &players, &match, stand);
    body_motion_pose_at(&view.players[0], data, 0.0, &drawn);
    ASSERT(
        pose_gap(&drawn, &standing, data->rig.bone_count) > 1e-3f &&
            pose_gap(&drawn, &before, data->rig.bone_count) > 1e-3f,
        "half-way through the fade it is between the two"
    );
    for (int t = BODY_FADE_TICKS / 2; t < BODY_FADE_TICKS; t++)
        tick_to(&view, &players, &match, stand);
    body_motion_pose_at(&view.players[0], data, 0.0, &drawn);
    ASSERT(same_pose(&drawn, &standing, data->rig.bone_count), "a fade's ticks later the body simply stands");
    return TEST_PASSED;
}

// A fielder runs, stops and sets off again before the fade into standing has finished: mid-fade the body drawn is a
// blend no moment of any clip is, and the second fade must begin from that body, at every tick of the first fade.
int test_body_view_a_fade_begun_inside_a_fade_starts_where_the_body_was(void)
{
    BodyData* data = bodies();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    static MatchSession match;
    const PlayerAnimation stand = {.model = PLAYER_ANIM_STAND_NO_BALL, .ticks_per_frame = 1};
    for (int into = 0; into < BODY_FADE_TICKS; into++) {
        BodyView view;
        PlayerView players;
        start(&view, &players, &match, walking(20));
        tick_to(&view, &players, &match, stand);
        for (int t = 0; t < into; t++)
            tick_to(&view, &players, &match, stand);
        ASSERT(view.players[0].fade_ticks < BODY_FADE_TICKS, "the fade into standing is still under way");
        BodyPose before, drawn;
        body_motion_pose_at(&view.players[0], data, 1.0, &before);
        tick_to(&view, &players, &match, walking(0));
        ASSERT(view.players[0].fade_ticks == 0, "setting off again begins a new fade");
        body_motion_pose_at(&view.players[0], data, 0.0, &drawn);
        ASSERT(
            same_pose(&drawn, &before, data->rig.bone_count),
            "the new fade starts exactly where the body was drawn, never from a pose it was fading from or to"
        );
    }
    return TEST_PASSED;
}

int test_body_view_a_restart_fades_instead_of_sweeping_through_the_clip(void)
{
    BodyData* data = bodies();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    static MatchSession match;
    BodyView view;
    PlayerView players;
    start(&view, &players, &match, walking(24));
    BodyPose before, drawn;
    body_motion_pose_at(&view.players[0], data, 1.0, &before);
    tick_to(&view, &players, &match, walking(0)); // a walk begun again, from its first frame
    ASSERT(view.players[0].fade_ticks == 0, "a walk begun again from mid-stride fades");
    body_motion_pose_at(&view.players[0], data, 0.0, &drawn);
    ASSERT(
        same_pose(&drawn, &before, data->rig.bone_count),
        "from exactly where it was, not by sweeping through half a stride"
    );
    return TEST_PASSED;
}

int test_body_view_a_loop_coming_round_its_end_moves_on(void)
{
    BodyData* data = bodies();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    static MatchSession match;
    BodyView view;
    PlayerView players;
    start(&view, &players, &match, walking(47)); // the last tick of the cycle: frame 15 and two thirds
    tick_to(&view, &players, &match, walking(0));
    ASSERT(view.players[0].fade_ticks >= BODY_FADE_TICKS, "coming round is no jump");
    BodyPose drawn, expected;
    body_motion_pose_at(&view.players[0], data, 0.5, &drawn);
    body_clip_sample(&data->clips[BODY_CLIP_WALK_GLOVE], data->rig.bone_count, 47.5f / 3.0f, &expected);
    ASSERT(
        pose_gap(&drawn, &expected, data->rig.bone_count) < 1e-5f,
        "half a tick on it is between the last frame and the first"
    );
    return TEST_PASSED;
}

int test_body_view_a_reset_cuts(void)
{
    BodyData* data = bodies();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    static MatchSession match;
    BodyView view;
    PlayerView players;
    start(&view, &players, &match, walking(20));
    players.players[0] = (PlayerAnimation){.model = PLAYER_ANIM_STAND_NO_BALL, .ticks_per_frame = 1};
    body_view_after_tick(&view, data, &players, &match, true, (Celebration){0});
    ASSERT(view.players[0].fade_ticks >= BODY_FADE_TICKS, "a reset begins no fade");
    BodyPose drawn, standing;
    body_motion_pose_at(&view.players[0], data, 0.0, &drawn);
    body_clip_sample(&data->clips[BODY_CLIP_STAND_GLOVE], data->rig.bone_count, 0.0f, &standing);
    ASSERT(same_pose(&drawn, &standing, data->rig.bone_count), "the body is at once where the reset put it");
    return TEST_PASSED;
}

int test_body_view_a_windup_follows_the_engines_clock(void)
{
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    const PlayerAnimation windup = {
        .model = PLAYER_ANIM_PITCH_WINDUP, .frame_count = PITCH_DOWN_MAX, .ticks_per_frame = 3
    };
    match.catching_action.kind = CATCHING_ACTION_PITCHING;
    match.catching_action.as.pitch.power = 0.5f;
    match.catching_action.timer = PITCH_WINDUP_DOWN_FRAMES / 2;
    BodyMoment m = body_moment_of(&windup, &match);
    ASSERT(m.clip == BODY_CLIP_PITCH_DOWN, "half-way down into the crouch, the pitcher crouches");
    ASSERT(fabsf(m.frame - (float)(PITCH_DOWN_MAX - 1) * 0.5f) < 1e-5f, "half-way through the crouch's frames");
    const int crouch = pitch_windup_crouch_frames(0.5f);
    match.catching_action.timer = crouch + PITCH_WINDUP_UP_FRAMES;
    m = body_moment_of(&windup, &match);
    ASSERT(m.clip == BODY_CLIP_PITCH_UP && m.frame == (float)(PITCH_UP_MAX - 1), "risen at the windup's end");
    match.catching_action.kind = CATCHING_ACTION_NONE;
    m = body_moment_of(&windup, &match);
    ASSERT(m.clip == BODY_CLIP_STAND_BALL, "a windup the engine no longer runs is the ball held");

    // The throw's gather is fully wound as the ball leaves, whatever the power, so the release begins where it ended.
    const PlayerAnimation gather = {.model = PLAYER_ANIM_THROW_WINDUP, .ticks_per_frame = 3};
    match.catching_action = (CatchingAction){.kind = CATCHING_ACTION_THROWING};
    match.catching_action.as.throw = (ThrowWindup){.powered = 1, .power = 0.5f};
    match.catching_action.timer = throw_windup_total_frames(0.5f);
    m = body_moment_of(&gather, &match);
    ASSERT(
        m.clip == BODY_CLIP_THROW_LOAD && m.frame == (float)(THROW_LOAD_FRAMES - 1),
        "a throw of middling power is fully wound on the tick it is released"
    );
    match.catching_action.as.throw = (ThrowWindup){.powered = 0};
    match.catching_action.timer = THROW_WINDUP_MAX_FRAMES / 2;
    m = body_moment_of(&gather, &match);
    ASSERT(m.frame < (float)(THROW_LOAD_FRAMES - 1) * 0.5f + 0.5f, "while the power is unknown, it winds up slowly");
    match.catching_action.timer = THROW_WINDUP_MAX_FRAMES;
    m = body_moment_of(&gather, &match);
    ASSERT(m.frame == (float)(THROW_LOAD_FRAMES - 1), "and rests fully wound at the longest windup's end");
    return TEST_PASSED;
}

// A winner celebrates whenever he stands while the win is celebrated: where the win finds him, then he walks to his
// ring with his hands down, and there he cheers again.
int test_body_view_a_winner_cheers_whenever_he_stands(void)
{
    BodyData* data = bodies();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    BodyView view;
    PlayerView players;
    const PlayerAnimation standing = {.model = PLAYER_ANIM_STAND_BARE, .ticks_per_frame = 1};
    start(&view, &players, &match, standing);
    players.players[1] = standing;
    const int loser = team_player_begin(1);
    players.players[loser] = standing;
    players.players[3] = walking(4);

    body_view_after_tick(&view, data, &players, &match, false, (Celebration){0});
    ASSERT(view.players[0].now.clip != BODY_CLIP_CHEER, "nobody cheers while no win is celebrated");

    body_view_after_tick(&view, data, &players, &match, false, (Celebration){.team = 0, .ticks = 40});
    const BodyMoment cheer = body_celebration_moment(data, 40, 0);
    ASSERT(
        view.players[0].now.clip == BODY_CLIP_CHEER && view.players[0].now.frame == cheer.frame,
        "a winner standing where the win finds him cheers, on the celebration's clock"
    );
    ASSERT(view.players[0].fade_ticks == 0, "fading into it from where he stood");
    ASSERT(view.players[1].now.frame != view.players[0].now.frame, "two winners hop at moments of their own");
    ASSERT(view.players[loser].now.clip != BODY_CLIP_CHEER, "a loser does not cheer");
    ASSERT(view.players[3].now.clip == BODY_CLIP_WALK_GLOVE, "a winner walking to his ring walks");

    // The beat over, he walks to his ring, and standing there he cheers again.
    players.players[0] = walking(0);
    body_view_after_tick(&view, data, &players, &match, false, (Celebration){.team = 0, .ticks = 41});
    ASSERT(view.players[0].now.clip == BODY_CLIP_WALK_GLOVE, "he walks to his ring with his hands down");
    players.players[0] = standing;
    body_view_after_tick(&view, data, &players, &match, false, (Celebration){.team = 0, .ticks = 42});
    ASSERT(view.players[0].now.clip == BODY_CLIP_CHEER, "and in his ring he cheers again");

    // The match's last tick may skip him to his ring in the middle of a stride: standing there, he cheers.
    ASSERT(view.players[3].now.clip == BODY_CLIP_WALK_GLOVE, "setup: one winner is still on his way");
    players.players[3] = standing;
    body_view_after_tick(&view, data, &players, &match, false, (Celebration){.team = 0, .ticks = 43});
    ASSERT(
        view.players[0].now.clip == BODY_CLIP_CHEER &&
            view.players[0].now.frame == body_celebration_moment(data, 43, 0).frame,
        "a winner who has begun to celebrate goes on while the win is celebrated"
    );
    ASSERT(view.players[3].now.clip == BODY_CLIP_CHEER, "and the one just put in his ring joins him");
    // The match ends and the engine stops: the winners celebrate on, with the crowd.
    for (int t = 44; t < 44 + 30; t++) {
        body_view_hold(&view, data, t);
        ASSERT(
            view.players[0].now.frame == body_celebration_moment(data, t, 0).frame,
            "after the match a winner cheers on, on the same clock"
        );
    }
    return TEST_PASSED;
}

// Where the batter stands on his arc, in frames of the sidestep: one step a SIDESTEP_FRAMES ticks at his fastest.
static void walk_the_arc_to(BodyView* view, PlayerView* players, MatchSession* match, float arc_angle)
{
    match->at_bat.arc_angle = arc_angle;
    match->players[0].body.previous_location = match->players[0].body.location;
    match->players[0].body.location.x += 0.07f;
    body_view_after_tick(view, bodies(), players, match, false, (Celebration){0});
}

int test_body_view_a_batter_steps_as_he_walks_his_arc(void)
{
    BodyData* data = bodies();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    BodyView view;
    PlayerView players;
    start(&view, &players, &match, (PlayerAnimation){.model = PLAYER_ANIM_BATTER_READY, .ticks_per_frame = 1});
    const float frames_per_arc = (float)SIDESTEP_FRAMES / (BATTER_ANGLE_SPEED_CONSTANT * (float)SIDESTEP_FRAMES);

    walk_the_arc_to(&view, &players, &match, 0.05f);
    ASSERT(view.players[0].now.clip == BODY_CLIP_SIDESTEP, "a batter walking his arc steps");
    ASSERT(fabsf(view.players[0].now.frame - 0.05f * frames_per_arc) < 1e-4f, "in step with where he stands on it");
    // Walked at his fastest, as the engine walks it, a step a tick added on: a frame a tick, never a jump.
    for (int t = 0; t < 4 * SIDESTEP_FRAMES; t++) {
        walk_the_arc_to(&view, &players, &match, match.at_bat.arc_angle + BATTER_ANGLE_SPEED_CONSTANT);
        ASSERT(view.players[0].fade_ticks > 0, "stepping on at his fastest is a frame a tick, never a jump");
    }
    walk_the_arc_to(&view, &players, &match, 0.07f);

    // Back the other way the same step plays backwards, round its seam too, without a fade.
    for (float arc = 0.05f; arc > -0.02f; arc -= BATTER_ANGLE_SPEED_CONSTANT) {
        walk_the_arc_to(&view, &players, &match, arc);
        ASSERT(view.players[0].fade_ticks > 0, "walking back is stepping backwards, round the seam too, never a jump");
    }
    walk_the_arc_to(&view, &players, &match, 0.01f);
    walk_the_arc_to(&view, &players, &match, -0.01f);
    BodyPose drawn, expected;
    body_motion_pose_at(&view.players[0], data, 0.5, &drawn);
    body_clip_sample(&data->clips[BODY_CLIP_SIDESTEP], data->rig.bone_count, 0.0f, &expected);
    ASSERT(
        pose_gap(&drawn, &expected, data->rig.bone_count) < 1e-5f, "half a tick across the seam is drawn at the seam"
    );

    // Standing still on his aim, he stands ready.
    match.players[0].body.previous_location = match.players[0].body.location;
    body_view_after_tick(&view, data, &players, &match, false, (Celebration){0});
    ASSERT(view.players[0].now.clip == BODY_CLIP_READY, "a batter standing on his aim stands ready");
    return TEST_PASSED;
}

int test_body_view_an_ended_match_lets_a_fade_finish(void)
{
    static MatchSession match;
    BodyView view;
    PlayerView players;
    start(&view, &players, &match, walking(20));
    tick_to(&view, &players, &match, (PlayerAnimation){.model = PLAYER_ANIM_STAND_NO_BALL, .ticks_per_frame = 1});
    for (int t = 0; t < BODY_FADE_TICKS; t++)
        body_view_hold(&view, bodies(), 0);
    ASSERT(view.players[0].fade_ticks >= BODY_FADE_TICKS, "the fade has come to its end");
    ASSERT(
        memcmp(&view.players[0].previous, &view.players[0].now, sizeof(BodyMoment)) == 0,
        "and the body stays where it is between ticks that never come"
    );
    return TEST_PASSED;
}

int test_body_view_a_body_carries_what_the_player_holds(void)
{
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    BodyView view;
    PlayerView players;
    const PlayerAnimation walking_back = {
        .model = PLAYER_ANIM_WALK_BARE, .frame_tick = 4, .frame_count = 16, .ticks_per_frame = 3
    };
    match.players[0].batting.presence.state = PLAYER_STATE_AT_BAT;
    start(&view, &players, &match, walking_back);
    ASSERT(view.players[0].now.dress == BODY_DRESS_BAT, "a batter walking back after a strike keeps his bat");
    match.players[0].batting.presence.state = PLAYER_STATE_RUNNING;
    tick_to(&view, &players, &match, walking_back);
    ASSERT(view.players[0].now.dress != BODY_DRESS_BAT, "the bat stays behind when he sets off");
    ASSERT(view.pallopoika.now.dress == BODY_DRESS_BARE, "the pallopoika tosses bare-handed");
    return TEST_PASSED;
}

int test_body_view_stride_matches_distance_moved(void)
{
    BodyData* data = bodies();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    BodyView view;
    PlayerView players;
    const PlayerAnimation running = {
        .model = PLAYER_ANIM_RUN_BARE, .frame_tick = 0, .frame_count = 20, .ticks_per_frame = 3
    };
    start(&view, &players, &match, running);

    // Slow acceleration step (0.04 m/tick = 2 m/s): stride advances slowly (0.20 frames), no skating.
    match.players[0].body.previous_location = match.players[0].body.location;
    match.players[0].body.location.z -= 0.04f;
    tick_to(&view, &players, &match, running);
    const float slow_advance = view.players[0].now.frame;
    ASSERT(fabsf(slow_advance - 0.20f) < 1e-4f, "slow acceleration advances the stride proportionally");
    ASSERT(view.players[0].fade_ticks >= BODY_FADE_TICKS, "distance-locked stride never triggers a spurious fade");

    // Full sprint step (0.18 m/tick = 9 m/s): stride advances crisply (0.90 frames) without jumping.
    match.players[0].body.previous_location = match.players[0].body.location;
    match.players[0].body.location.z -= 0.18f;
    tick_to(&view, &players, &match, running);
    const float fast_advance = view.players[0].now.frame - slow_advance;
    ASSERT(fabsf(fast_advance - 0.90f) < 1e-4f, "top sprint speed advances ~4.5x faster than slow startup");
    ASSERT(view.players[0].fade_ticks >= BODY_FADE_TICKS, "full sprint wraps cleanly without triggering a fade");
    return TEST_PASSED;
}
