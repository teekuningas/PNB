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
#include "actions/pitching_system.h"
#include "actions_pure/pitching_physics.h"
#include "actions_pure/swing_geometry.h"
#include "ai/play_judge.h"
#include "fielding.h"
#include "rng.h"
#include "base_logic.h"
#include "base_control.h"

// Frames after the batter is ready that the AI waits before pitching — a deliberate pause so a
// human batter can settle and fielders reach their posts.
#define AI_PITCH_DELAY 150
// Common pitch-aim hand scatter in ticks on the 52-frame aim bar (triangular half-width, identical at
// every AI level; std dev ~4.0 ticks ≈ 80 ms). Low pitches (~±7.9-tick plate window) land on the plate
// ~96% of the time with ~4% genuine accidental balls, while full tolppas (~±4.5 ticks) drift off the
// plate ~29% of the time — the exact same meter law a human feels.
#define AI_PITCH_HAND_TICKS 9.8f

static float draw_pitch_hand_ticks(unsigned int* seed)
{
    const float u1 = (float)seeded_rand(seed, 1001) / 1000.0f;
    const float u2 = (float)seeded_rand(seed, 1001) / 1000.0f;
    return (u1 + u2 - 1.0f) * AI_PITCH_HAND_TICKS;
}

bool catching_ai_ready_to_pitch(
    const MatchSession* match, const FieldPositions* field, const RefereeState* referee,
    const HalfInningState* half_inning, const AIMind* mind
)
{
    const int pitcher = match->fielding_posts.baseman[0];
    const int play_stopped =
        (referee->foul_state != FOUL_STATE_NONE || referee->end_of_inning_state != END_INNING_STATE_NONE ||
         referee->next_pair_state != HR_PAIR_STATE_NONE);

    if (play_stopped || pitcher == -1 || match->ball.holder != pitcher ||
        !fielder_in_formation(match, field, pitcher) || half_inning->pitch_rights != PITCH_RIGHTS_GRANTED ||
        match->catching_action.kind != CATCHING_ACTION_NONE || match->ball.pitch_in_flight ||
        mind->batter_ready_timer <= AI_PITCH_DELAY) {
        return false;
    }

    const int catch_team = (match->batting_team + 1) % 2;
    const int catch_begin = team_player_begin(catch_team);
    const int catch_end = team_player_end(catch_team);
    for (int i = catch_begin; i < catch_end; i++) {
        if (player_is_fielding(match, i) && !fielder_in_formation(match, field, i)) {
            return false;
        }
    }
    return true;
}

static void update_ai_pitching(
    const MatchSession* match, const FieldPositions* field, const RefereeState* referee,
    const HalfInningState* half_inning, const AICatchingPlan* plan, AIMind* mind, IntentChannel* channel
)
{
    const int pitcher = match->fielding_posts.baseman[0];
    const int play_stopped =
        (referee->foul_state != FOUL_STATE_NONE || referee->end_of_inning_state != END_INNING_STATE_NONE ||
         referee->next_pair_state != HR_PAIR_STATE_NONE);

    if (catching_ai_ready_to_pitch(match, field, referee, half_inning, mind)) {
        // Apply the pitcher's hand timing error in ticks through the shared 52-frame aim bar law.
        float declared_dir = plan->pitch_direction + draw_pitch_hand_ticks(&mind->rng_seed) *
                                                         pitch_direction_per_tick(SWING_VERTICAL_SWEEP_FRAMES);
        if (declared_dir < -1.0f) declared_dir = -1.0f;
        if (declared_dir > 1.0f) declared_dir = 1.0f;
        intent_push(
            channel, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {.power = plan->pitch_power}}
        );
        intent_push(channel, (IntentMessage){.kind = INTENT_PITCH_AIM, .as.pitch_aim = {.direction = declared_dir}});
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
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const AICatchingPlan* plan,
    AIMind* mind, IntentChannel* channel
)
{
    if (!pitch_is_being_delivered(match) && match->fielding_posts.formation != plan->formation) {
        intent_push(
            channel, (IntentMessage){.kind = INTENT_SET_FORMATION, .as.set_formation = {.formation = plan->formation}}
        );
    }

    update_ai_pitching(match, field, &rules->referee, &rules->half_inning, plan, mind, channel);

    // The chase is the fielders' own instinct (fielding.c). What takes a decision is what to do with the ball.
    if (match->ball.holder == -1 || match->catching_action.kind != CATCHING_ACTION_NONE) {
        mind->ball_holder_id = -1;
        mind->ball_held_ticks = 0;
        return;
    }
    if (match->ball.holder != mind->ball_holder_id) {
        mind->ball_holder_id = match->ball.holder;
        mind->ball_held_ticks = 0;
    } else if (mind->ball_held_ticks < mind->dials.throw_delay_ticks) {
        mind->ball_held_ticks++;
    }
    if (mind->ball_held_ticks < mind->dials.throw_delay_ticks) return;

    const BallClock clock = ball_clock_with_sight(read_ball_clock(match, field), mind->sight_scale);
    BaseID burn = judge_best_burn(match, rules, field, &clock, plan->pickoff_leads != 0);
    if (burn == BASE_NONE && plan->force_pickoff && match->ball.holder == match->fielding_posts.baseman[BASE_HOME] &&
        rules->half_inning.pitch_rights == PITCH_RIGHTS_GRANTED && match->offers.free_walk == 0) {
        for (int b = BASE_SECOND; b >= BASE_FIRST; b--) {
            const int runner = get_base_controller(match, &rules->referee, (BaseID)b);
            if (runner != -1 && match->players[runner].batting.presence.state == PLAYER_STATE_LEADING) {
                burn = (BaseID)b;
                break;
            }
        }
    }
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
