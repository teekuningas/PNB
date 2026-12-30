#include "ai/catching_ai.h"
#include <math.h>
#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "ai/ai_memory.h"
#include "intent_channel.h"
#include "actions/throwing_system.h"
#include "actions/batting_system.h"
#include "ai/play_judge.h"
#include "fielding.h"
#include "pitching_ai_strategy.h"
#include "rng.h"
#include "base_logic.h"
#include "base_control.h"

// Frames after the batter is ready that the AI waits before pitching — a deliberate pause so a
// human batter can settle and fielders reach their posts.
#define AI_PITCH_DELAY 150

static void update_ai_pitching(
    const MatchSession* match, const FieldPositions* field, const RefereeState* referee,
    const HalfInningState* half_inning, AIMind* mind, IntentChannel* channel
)
{
    const int pitcher = match->fielding_posts.baseman[0];
    const int play_stopped =
        (referee->foul_state != FOUL_STATE_NONE || referee->end_of_inning_state != END_INNING_STATE_NONE ||
         referee->next_pair_state != HR_PAIR_STATE_NONE);

    // Pitch when the pitcher holds the ball at home, play is not stopped for a pending reset, §24
    // pitch rights are granted, no catching action or pitch is running, the batter has settled, and
    // every fielder is in formation.
    if (!play_stopped && pitcher != -1 && match->ball.holder == pitcher &&
        fielder_in_formation(match, field, pitcher) && half_inning->pitch_rights == PITCH_RIGHTS_GRANTED &&
        match->catching_action.kind == CATCHING_ACTION_NONE && !match->ball.pitch_in_flight &&
        mind->batter_ready_timer > AI_PITCH_DELAY) {

        const int catch_team = (match->batting_team + 1) % 2;
        const int catch_begin = team_player_begin(catch_team);
        const int catch_end = team_player_end(catch_team);
        int fielders_home = 1;
        for (int i = catch_begin; i < catch_end; i++) {
            if (player_is_fielding(match, i) && !fielder_in_formation(match, field, i)) {
                fielders_home = 0;
            }
        }

        if (fielders_home) {
            int rand_power = seeded_rand(&mind->rng_seed, 5);
            int rand_dir = seeded_rand(&mind->rng_seed, 7);
            int rand_choice = seeded_rand(&mind->rng_seed, 10);
            PitchAim aim = decide_pitch_aim(
                count_active_batting_players(match), half_inning->strikes, half_inning->balls, rand_power, rand_dir,
                rand_choice
            );
            intent_push(channel, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {.power = aim.power}});
            intent_push(
                channel, (IntentMessage){.kind = INTENT_PITCH_AIM, .as.pitch_aim = {.direction = aim.direction}}
            );
        }
    }

    // Pre-pitch pause clock: counts up while the pitcher holds the ball with pitch rights granted and
    // a ready batter; resets otherwise (including during a pickoff throw) so a return throw cannot
    // quick-pitch on arrival.
    const int can_settle = !play_stopped && pitcher != -1 && match->ball.holder == pitcher &&
                           batter_stands_ready(&match->at_bat) && half_inning->pitch_rights == PITCH_RIGHTS_GRANTED;
    if (can_settle && mind->batter_ready_timer == -1) {
        mind->batter_ready_timer = 0;
    } else if (!can_settle) {
        mind->batter_ready_timer = -1;
    }
    if (mind->batter_ready_timer != -1) {
        mind->batter_ready_timer++;
    }
}

static void run_with_the_ball(IntentChannel* channel, Vector3D point)
{
    intent_push(channel, (IntentMessage){.kind = INTENT_MOVE_TARGET, .as.move_target.point = point});
}

static void throw_to(IntentChannel* channel, BaseID base, float power)
{
    intent_push(channel, (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {.base = base}});
    intent_push(channel, (IntentMessage){.kind = INTENT_THROW_POWER, .as.throw_power = {.power = power}});
}

// The burn to go for: the most valuable runner the ball can beat to the next base, before he is safe there or back
// where he came from. BASE_NONE when nobody can be had.
static BaseID best_burn(const MatchSession* match, const FieldPositions* field, const BallClock* clock)
{
    BaseID best = BASE_NONE;
    float best_worth = 0.0f;
    const int begin = team_player_begin(match->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        const BattingPresence* at = &match->players[i].batting.presence;
        if (at->state != PLAYER_STATE_RUNNING && at->state != PLAYER_STATE_LEADING) continue;
        if (!base_can_advance(at->base_id) && at->base_id != BASE_THIRD) continue;
        const BaseID next = (at->base_id == BASE_THIRD) ? BASE_HOME : base_get_next(at->base_id);
        const float safe_in = fminf(runner_ticks_forward(match, field, i), runner_ticks_back(match, field, i));
        const float worth = value_at_base(base_get_next(at->base_id));
        if (clock->to[next].ticks < safe_in && worth > best_worth) {
            best_worth = worth;
            best = next;
        }
    }
    return best;
}

// Where the ball belongs when nobody can be burnt: with the lukkari at home, by way of whichever field base can be
// reached soonest if the next pitch still needs one (§24).
static BaseID resting_place(const GameRulesState* rules, const BallClock* clock)
{
    const RefereeState* referee = &rules->referee;
    const bool needs_field_base = rules->half_inning.pitch_rights == PITCH_RIGHTS_NEED_FIELD_BASE &&
                                  referee->foul_state == FOUL_STATE_NONE &&
                                  referee->end_of_inning_state == END_INNING_STATE_NONE;
    if (!needs_field_base) return BASE_HOME;
    BaseID best = BASE_FIRST;
    for (int base = BASE_SECOND; base <= BASE_THIRD; base++) {
        if (clock->to[base].ticks < clock->to[best].ticks) best = (BaseID)base;
    }
    return best;
}

static void bring_ball_to(const MatchSession* match, const FieldPositions* field, BaseID base, IntentChannel* channel)
{
    const int holder = match->ball.holder;
    const Vector3D target = throw_target_point(field, base);
    const BallToBase way = ball_to_base(match, field, holder, match->players[holder].body.location, 0.0f, base);
    if (way.on_foot || way.receiver_ticks > way.throw_ticks) {
        run_with_the_ball(channel, target);
    } else {
        throw_to(channel, base, way.power);
    }
}

void update_catching_ai(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, AIMind* mind,
    IntentChannel* channel
)
{
    update_ai_pitching(match, field, &rules->referee, &rules->half_inning, mind, channel);

    // The chase is the fielders' own instinct (fielding.c). What takes a decision is what to do with the ball.
    if (match->ball.holder == -1 || match->catching_action.kind != CATCHING_ACTION_NONE) return;
    const BallClock clock = ball_clock_with_sight(read_ball_clock(match, field), mind->sight_scale);
    const BaseID burn = best_burn(match, field, &clock);
    if (burn != BASE_NONE) {
        if (get_ball_at_base_index(match, field) != (int)burn) {
            bring_ball_to(match, field, burn, channel);
        }
        return;
    }
    const BaseID rest = resting_place(rules, &clock);
    const int lukkari = match->fielding_posts.baseman[BASE_HOME];
    if (rest == BASE_HOME && match->ball.holder == lukkari) {
        // He carries it to the plate, where the next pitch is given.
        run_with_the_ball(channel, field->pitcher);
        return;
    }
    bring_ball_to(match, field, rest, channel);
}
