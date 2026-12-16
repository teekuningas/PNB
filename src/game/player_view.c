#include "player_view.h"
#include <math.h>

static void apply_activity(PlayerAnimation* animation, const PlayerTickFacts* facts)
{
    const bool bare = !facts->wears_glove;
    switch (facts->activity.started) {
    case PLAYER_ACTIVITY_RESET:
        animation->frame_tick = 0;
        animation->frame_count = 0;
        animation->ticks_per_frame = 1;
        break;
    case PLAYER_ACTIVITY_WALKING_TO_TARGET:
        *animation = (PlayerAnimation){.frame_count = 16, .ticks_per_frame = 3};
        break;
    case PLAYER_ACTIVITY_RUNNING_ROUTE:
    case PLAYER_ACTIVITY_CONTROLLED_RUNNING:
        *animation = (PlayerAnimation){.frame_count = 20, .ticks_per_frame = 3};
        break;
    case PLAYER_ACTIVITY_PITCH_BEGUN:
        *animation = (PlayerAnimation){.frame_count = PITCH_DOWN_MAX, .ticks_per_frame = 3};
        break;
    case PLAYER_ACTIVITY_PITCH_RELEASED:
        *animation =
            (PlayerAnimation){.frame_tick = PITCH_UP_MAX * 3 - 1, .frame_count = PITCH_UP_MAX, .ticks_per_frame = 3};
        break;
    case PLAYER_ACTIVITY_THROW_BEGUN:
        *animation = (PlayerAnimation){.frame_count = THROW_LOAD_FRAMES, .ticks_per_frame = 3};
        break;
    case PLAYER_ACTIVITY_THROW_RELEASED:
        *animation = (PlayerAnimation){.frame_count = 21, .ticks_per_frame = 2};
        break;
    case PLAYER_ACTIVITY_SWINGING:
    case PLAYER_ACTIVITY_BUNTING:
    case PLAYER_ACTIVITY_WITHDRAWING:
        *animation = (PlayerAnimation){.frame_count = 34, .ticks_per_frame = 3};
        break;
    default:
        break;
    }

    switch (facts->activity.latest) {
    case PLAYER_ACTIVITY_RESET:
    case PLAYER_ACTIVITY_TARGET_REACHED:
    case PLAYER_ACTIVITY_MOVEMENT_CANCELLED:
        animation->model = bare ? PLAYER_ANIM_STAND_BARE
                                : (facts->holds_ball ? PLAYER_ANIM_STAND_WITH_BALL : PLAYER_ANIM_STAND_NO_BALL);
        break;
    case PLAYER_ACTIVITY_BALL_DROPPED:
        animation->model = PLAYER_ANIM_STAND_NO_BALL;
        break;
    case PLAYER_ACTIVITY_WALKING_TO_TARGET:
        animation->model =
            bare ? PLAYER_ANIM_WALK_BARE : (facts->holds_ball ? PLAYER_ANIM_WALK_WITH_BALL : PLAYER_ANIM_WALK_NO_BALL);
        break;
    case PLAYER_ACTIVITY_RUNNING_ROUTE:
        animation->model = PLAYER_ANIM_RUN_BARE;
        break;
    case PLAYER_ACTIVITY_CONTROLLED_RUNNING:
        animation->model = facts->holds_ball ? PLAYER_ANIM_RUN_WITH_BALL : PLAYER_ANIM_RUN_NO_BALL;
        break;
    case PLAYER_ACTIVITY_CONTROLLED_ARRIVAL:
        animation->model = facts->holds_ball ? PLAYER_ANIM_STAND_WITH_BALL : PLAYER_ANIM_STAND_NO_BALL;
        break;
    case PLAYER_ACTIVITY_PITCH_BEGUN:
        animation->model = PLAYER_ANIM_PITCH_WINDUP;
        break;
    case PLAYER_ACTIVITY_PITCH_RELEASED:
        animation->model = PLAYER_ANIM_PITCH_THROW;
        break;
    case PLAYER_ACTIVITY_PITCH_FAKED:
    case PLAYER_ACTIVITY_BALL_CAUGHT:
        animation->model = PLAYER_ANIM_STAND_WITH_BALL;
        break;
    case PLAYER_ACTIVITY_THROW_BEGUN:
        animation->model = PLAYER_ANIM_THROW_WINDUP;
        break;
    case PLAYER_ACTIVITY_THROW_RELEASED:
        animation->model = PLAYER_ANIM_THROW_RELEASE;
        break;
    case PLAYER_ACTIVITY_BATTER_READY:
        animation->model = PLAYER_ANIM_BATTER_READY;
        break;
    case PLAYER_ACTIVITY_SWINGING:
        animation->model = PLAYER_ANIM_BAT_SWING_1;
        break;
    case PLAYER_ACTIVITY_BUNTING:
        animation->model = PLAYER_ANIM_BAT_SWING_2;
        break;
    case PLAYER_ACTIVITY_WITHDRAWING:
        animation->model = PLAYER_ANIM_BAT_SWING_3;
        break;
    case PLAYER_ACTIVITY_NONE:
        break;
    }
}

static void advance_animation(PlayerAnimation* animation, bool throw_recovering)
{
    switch (animation->model) {
    case PLAYER_ANIM_WALK_NO_BALL:
    case PLAYER_ANIM_WALK_WITH_BALL:
    case PLAYER_ANIM_RUN_NO_BALL:
    case PLAYER_ANIM_RUN_WITH_BALL:
    case PLAYER_ANIM_WALK_BARE:
    case PLAYER_ANIM_RUN_BARE: {
        int cycle_ticks = animation->frame_count * animation->ticks_per_frame;
        if (cycle_ticks > 0) {
            animation->frame_tick = (animation->frame_tick + 1) % cycle_ticks;
        }
        break;
    }
    case PLAYER_ANIM_THROW_RELEASE:
        if (!throw_recovering) {
            animation->model = PLAYER_ANIM_STAND_NO_BALL;
            break;
        }
        // Fall through - a release holds its final mesh until physical recovery ends.
    case PLAYER_ANIM_PITCH_WINDUP:
    case PLAYER_ANIM_PITCH_THROW:
    case PLAYER_ANIM_BAT_SWING_1:
    case PLAYER_ANIM_BAT_SWING_2:
    case PLAYER_ANIM_BAT_SWING_3:
        if (animation->frame_tick != animation->frame_count * animation->ticks_per_frame - 1) {
            animation->frame_tick++;
        }
        break;
    default:
        break;
    }
}

static void advance_pallopoika(PlayerAnimation* pallopoika, bool world_reset)
{
    if (world_reset) {
        *pallopoika = (PlayerAnimation){
            .model = PLAYER_ANIM_THROW_RELEASE, .frame_tick = 0, .frame_count = 21, .ticks_per_frame = 2
        };
        return;
    }
    if (pallopoika->model == PLAYER_ANIM_THROW_RELEASE) {
        const int end_tick = pallopoika->frame_count * pallopoika->ticks_per_frame - 1;
        if (pallopoika->frame_tick >= end_tick) {
            *pallopoika = (PlayerAnimation){.model = PLAYER_ANIM_STAND_BARE, .ticks_per_frame = 1};
        } else {
            pallopoika->frame_tick++;
        }
    }
}

void player_view_init(PlayerView* view, const MatchSession* match)
{
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        bool wears_glove = player_wears_glove(match, i) != 0;
        view->players[i] = (PlayerAnimation){.model = wears_glove ? PLAYER_ANIM_STAND_NO_BALL : PLAYER_ANIM_STAND_BARE,
                                             .ticks_per_frame = 1};
        PlayerTickFacts facts = {
            .activity = match->players[i].events, .holds_ball = match->ball.holder == i, .wears_glove = wears_glove
        };
        apply_activity(&view->players[i], &facts);
    }
    // Every fresh match/half-inning opens with the pallopoika lobbing the ball to the lukkari.
    view->pallopoika =
        (PlayerAnimation){.model = PLAYER_ANIM_THROW_RELEASE, .frame_tick = 0, .frame_count = 21, .ticks_per_frame = 2};
    const float home_yaw = atan2f(-(-0.65f - SIDELINE_REFEREE_Z), 0.0f - SIDELINE_REFEREE_X);
    view->referee_yaw = home_yaw;
    view->prev_referee_yaw = home_yaw;
}

void player_view_step_referee(PlayerView* view, Vector3D focus)
{
    view->prev_referee_yaw = view->referee_yaw;
    const float dx = focus.x - SIDELINE_REFEREE_X;
    const float dz = focus.z - SIDELINE_REFEREE_Z;
    if (dx * dx + dz * dz < 0.25f) return;

    const float target = atan2f(-dz, dx);
    float diff = target - view->referee_yaw;
    const float two_pi = 2.0f * (float)PI;
    while (diff > (float)PI)
        diff -= two_pi;
    while (diff < -(float)PI)
        diff += two_pi;
    // Calm human head/body turn: damped exponential step capped at ~0.07 rad/tick.
    float step = diff * 0.09f;
    if (step > 0.07f) step = 0.07f;
    if (step < -0.07f) step = -0.07f;
    view->referee_yaw += step;
}

void player_view_after_tick(PlayerView* view, const TickFacts* facts)
{
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        apply_activity(&view->players[i], &facts->simulated_players[i]);
        advance_animation(&view->players[i], facts->simulated_players[i].throw_recovering);
        apply_activity(&view->players[i], &facts->enforced_players[i]);
    }
    advance_pallopoika(&view->pallopoika, facts->world_reset);
}
