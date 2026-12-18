#include "player_view.h"

static bool walks(PlayerAnimationModel model)
{
    return model == PLAYER_ANIM_WALK_NO_BALL || model == PLAYER_ANIM_WALK_WITH_BALL || model == PLAYER_ANIM_WALK_BARE;
}

static bool runs(PlayerAnimationModel model)
{
    return model == PLAYER_ANIM_RUN_NO_BALL || model == PLAYER_ANIM_RUN_WITH_BALL || model == PLAYER_ANIM_RUN_BARE;
}

// A stride keeps its step: a body already walking that walks somewhere else, or already running that runs on, carries
// on from where its feet were, whatever it now carries; only a new gait starts from its first frame.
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
        if (!walks(animation->model))
            *animation = (PlayerAnimation){.frame_count = 16, .ticks_per_frame = PLAYER_WALK_TICKS_PER_FRAME};
        break;
    case PLAYER_ACTIVITY_RUNNING_ROUTE:
    case PLAYER_ACTIVITY_CONTROLLED_RUNNING:
        if (!runs(animation->model)) *animation = (PlayerAnimation){.frame_count = 20, .ticks_per_frame = 3};
        break;
    case PLAYER_ACTIVITY_PITCH_BEGUN:
        *animation = (PlayerAnimation){.frame_count = PITCH_DOWN_MAX, .ticks_per_frame = 3};
        break;
    case PLAYER_ACTIVITY_PITCH_RELEASED:
        *animation = (PlayerAnimation){.frame_count = PITCH_FINISH_FRAMES, .ticks_per_frame = 3};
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
        *animation = (PlayerAnimation){.frame_count = BATTING_FRAMES, .ticks_per_frame = 3};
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
        animation->model = PLAYER_ANIM_SWING;
        break;
    case PLAYER_ACTIVITY_BUNTING:
        animation->model = PLAYER_ANIM_BUNT;
        break;
    case PLAYER_ACTIVITY_WITHDRAWING:
        animation->model = PLAYER_ANIM_WITHDRAW;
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
    case PLAYER_ANIM_SWING:
    case PLAYER_ANIM_BUNT:
    case PLAYER_ANIM_WITHDRAW:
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
    // The pallopoika lobs the fresh ball to the lukkari once the teams are out (the reset that ends their walk), or
    // at once when the half-inning opens without one.
    view->pallopoika = (match->return_play.kind == RETURN_ENTRANCE)
                           ? (PlayerAnimation){.model = PLAYER_ANIM_STAND_BARE, .ticks_per_frame = 1}
                           : (PlayerAnimation){.model = PLAYER_ANIM_THROW_RELEASE,
                                               .frame_tick = 0,
                                               .frame_count = 21,
                                               .ticks_per_frame = 2};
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
