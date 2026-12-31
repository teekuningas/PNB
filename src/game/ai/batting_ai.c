#include <math.h>
#include "ball_physics.h"
#include "field.h"
#include "rules_state.h"
#include "game_record.h"
#include "intents.h"
#include "world.h"
#include "ai/ai_memory.h"
#include <stdlib.h>

#include "ai/batting_ai.h"
#include "batting_ai_strategy.h"
#include "intent_channel.h"
#include "actions/batting_system.h"
#include "actions_pure/batting_physics.h"
#include "actions_pure/pitching_physics.h"
#include "actions_pure/swing_geometry.h"
#include "ai/hit_picture.h"
#include "ai/play_judge.h"
#include "ball_catch.h"
#include "ball_flight.h"
#include "running.h"
#include "vector_math.h"
#include "player_motion.h"
#include "runner_paths.h"
#include "actions/pitching_system.h" // pitch_is_being_delivered — the plan lives exactly as long as the pitch
#include "rng.h"
#include "base_logic.h"
#include "base_control.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/rules_strikes.h"

// The batting controller's one-line way of saying "this base, this command". Every run this AI
// declares goes through here, so the message shape is written once rather than at five call sites.
static void declare_run(IntentChannel* channel, BaseID base, RunIntent command)
{
    intent_push(channel, (IntentMessage){.kind = INTENT_BASE_RUN, .as.base_run = {.base = base, .command = command}});
}

// §27 gives the list, the captain chooses from it, and the hands declare the chosen slot as a value.
// Restated every frame the decision is open rather than sent once: the value means the same thing
// however often it arrives, so the AI never has to track when the seat becomes free.
static void declare_batter_choice(const AIBattingPlan* plan, IntentChannel* channel)
{
    if (plan->batter_slot != -1) {
        intent_push(
            channel, (IntentMessage){.kind = INTENT_SELECT_BATTER, .as.select_batter = {.index = plan->batter_slot}}
        );
    }
}

static BattingStake stake_now(const GameRulesState* rules)
{
    const int left = CORRECT_PITCHES_PER_BATTING_TURN - rules->half_inning.strikes;
    return (BattingStake){.tries_left = (left > 0) ? left : 0, .contest = rules->scoreboard.period >= 4};
}

// ---- The hit ----------------------------------------------------------------------------------------------------
//
// From the moment he stands ready until the ball comes down the batter pictures hits, one thought at a time, and keeps
// the best (hit_picture.h). Until the pitcher crouches everything is open. Then the power is given, and what he still
// sees may change where he aims and how he meets the ball.

// Too late to change a swing that is already on its way.
#define LAST_LOOK_TICKS 8

static float within(float value, float low, float high)
{
    return fminf(fmaxf(value, low), high);
}

static void take_the_swing(AISwingPlan* plan, PicturedHit hit)
{
    plan->power = hit.power;
    plan->loft = hit.loft;
    plan->angle = -(hit.heading + plan->heading_error);
}

// One thought before the power is given.
static void
look_at_the_field(const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, AIMind* mind)
{
    SwingMoment moment;
    foresee_the_windup(&moment, match, rules, field);
    const PicturedHit fresh = draw_a_hit(&mind->rng_seed);
    think_of_a_hit(&mind->idea, &fresh, &moment, rules, field, mind->sight_scale, &mind->rng_seed);
}

// One thought with the ball in the air: the power is spent, and he aims only where he can still walk to.
static void
look_at_the_pitch(const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, AIMind* mind)
{
    const int left = ball_ticks_to_fall_to(match->ball, BAT_CONTACT_HEIGHT);
    if (left < LAST_LOOK_TICKS) return;
    SwingMoment moment;
    foresee_the_flight(&moment, match, rules, field);
    PicturedHit fresh = mind->idea.hit; // what he meant to do is the first thing to weigh again
    if (mind->idea.weighed > 0) {
        const float reach = (float)left * BATTER_ANGLE_SPEED_CONSTANT;
        fresh = draw_a_hit(&mind->rng_seed);
        fresh.power = mind->swing.power;
        fresh.heading = within(fresh.heading, -match->at_bat.arc_angle - reach, -match->at_bat.arc_angle + reach);
    }
    think_of_a_hit(&mind->idea, &fresh, &moment, rules, field, mind->sight_scale, &mind->rng_seed);
    take_the_swing(&mind->swing, mind->idea.hit);
}

static void think_ahead(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const AIBattingPlan* plan,
    AIMind* mind
)
{
    if (plan->fixed_hit || get_active_batter_index(match) == -1) return;
    const bool waiting = !mind->swing.decided && batter_stands_ready(&match->at_bat) && ball_is_home(match, field);
    const bool watching = match->ball.pitch_in_flight && mind->swing.decided && !mind->swing.wrong_pitch;
    if (!waiting && !watching) return;
    if (mind->thought_wait > 0) {
        mind->thought_wait--;
        return;
    }
    mind->thought_wait = mind->dials.thought_ticks - 1;
    if (watching) {
        look_at_the_pitch(match, rules, field, mind);
    } else {
        look_at_the_field(match, rules, field, mind);
    }
}

// ---- The runners
// -----------------------------------------------------------------------------------------------------

// Before the pitch is let go: a base runner who is to leave with it is told so, and one who is not is told to stay.
// Both say the same thing however often they arrive.
static void order_runners_for_the_pitch(
    const MatchSession* match, const GameRulesState* rules, int with_the_pitch, IntentChannel* channel
)
{
    for (int base = BASE_FIRST; base < BASE_COUNT; base++) {
        const int runner = get_base_controller(match, &rules->referee, (BaseID)base);
        if (runner == -1) continue;
        const PlayerUnitState state = match->players[runner].batting.presence.state;
        if (with_the_pitch && state == PLAYER_STATE_ON_BASE) declare_run(channel, (BaseID)base, RUN_FORWARD);
        if (!with_the_pitch && (state == PLAYER_STATE_ON_BASE || state == PLAYER_STATE_LEADING)) {
            declare_run(channel, (BaseID)base, RUN_BACK);
        }
    }
}

// The ball in play: everybody goes on or goes back as the judge has it, asked afresh every tick.
static void run_the_bases(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const AIMind* mind,
    IntentChannel* channel
)
{
    if (rules->referee.foul_state != FOUL_STATE_NONE || pitch_is_being_delivered(match)) return;
    if (rules->between_pitch.bat_outcome == BAT_OUTCOME_NONE) return;
    // A hit has to be read by the runners too.
    if (match->ball.reaction_ticks > 0) return;

    const BallClock clock = ball_clock_with_sight(read_ball_clock(match, field), mind->sight_scale);
    const RunningPlan plan = judge_running(match, rules, field, &clock, stake_now(rules));
    const int begin = team_player_begin(match->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        const PlayerInfo* player = &match->players[i];
        const BaseID base = player->batting.presence.base_id;
        if (base < BASE_HOME || base > BASE_THIRD) continue;
        // The command reaches whoever holds the base in law; anybody else on his way is past calling.
        if (get_base_controller(match, &rules->referee, base) != i) continue;
        const bool forward = player->batting.presence.state == PLAYER_STATE_RUNNING && player->path.going_forward;
        if (plan.goes[i] && !forward) {
            if (base != BASE_HOME || rules->half_inning.batter_may_leave_home) declare_run(channel, base, RUN_COMMIT);
        } else if (!plan.goes[i] && forward) {
            declare_run(channel, base, RUN_BACK);
        }
    }
}

// The bat's elevation that gives the hit its loft, for this ball as it will be falling when the bat meets it,
// plus the hand's execution error in ticks on the 52-frame vertical bar.
static float vertical_for(const MatchSession* match, const AISwingPlan* plan)
{
    BallInfo ball = match->ball;
    for (int ticks = ball_ticks_to_fall_to(ball, BAT_CONTACT_HEIGHT); ticks > 0; ticks--) {
        ball_step(&ball, NULL, false);
    }
    float vertical = swing_vertical_for_loft(plan->loft - SWING_LEVEL_LOFT, ball.velocity.y);
    vertical += plan->vertical_tick_error / (float)SWING_VERTICAL_SWEEP_FRAMES;
    if (vertical < 0.0f) vertical = 0.0f;
    if (vertical > 1.0f) vertical = 1.0f;
    return vertical;
}

// The flight: judge the pitch, and restate the swing for as long as the ball is up.
//
// The swing is three complete values, decided once and restated for as long as the pitch lasts.
//
// Restating costs nothing and buys the property the whole design turns on: a value means the same thing
// however often it arrives, so a duplicate is a no-op and a message that goes missing is repaired by the
// next tick rather than by a retry.
static void
play_the_flight(const MatchSession* match, const GameRulesState* rules, AISwingPlan* plan, IntentChannel* channel)
{
    if (plan->pitch_judged == 0) {
        plan->pitch_judged = 1;
        if (fabsf(ball_landing_point(match->ball, NULL).x) > PLATE_WIDTH / 2.0f) {
            plan->wrong_pitch = 1;
        }
    }

    if (plan->wrong_pitch == 1) {
        // Väärä — and nobody can say so until the ball is in the air, which is exactly why the
        // withdrawal exists. Any runner who already broke for the next base is called back, since the
        // pitch is going to be a ball; RUN_BACK turns a forward run into a return, and once it is no
        // longer going forward the command stops.
        for (int i = 1; i < BASE_COUNT; i++) {
            int index = get_base_controller(match, &rules->referee, (BaseID)i);
            if (index != -1 && match->players[index].path.going_forward == 1) {
                declare_run(channel, (BaseID)i, RUN_BACK);
            }
        }
        // The power was committed during the windup; taking it back now is worth a ball, where
        // swinging and missing would be worth a strike. Whether there is a power to take back is the
        // plan's own memory — it was decided, and said, when the swing was open — never the engine's
        // copy of what this controller declared.
        if (plan->decided) {
            intent_push(channel, (IntentMessage){.kind = INTENT_SWING_PASS});
        }
    } else if (plan->decided == 1) {
        // The elevation is the flight's beat: where on the ball the bat meets it, which is a question
        // the batter answers while watching the pitch rather than before it exists.
        intent_push(
            channel,
            (IntentMessage){.kind = INTENT_SWING_VERTICAL, .as.swing_vertical = {.vertical = vertical_for(match, plan)}}
        );
    }
}

// COMMIT THE POWER while the pitcher is still crouching — the batter's beat of the dance, and the AI takes it on the
// same terms a human does: there is no ball yet, so committing is a real commitment, which is what gives a valesyöttö
// something to cost the batter. "As early as it legally can" rather
// than "only during the windup": a windup can begin while the previous swing is still following through.
static void commit_swing(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const AIBattingPlan* cap_plan,
    AIMind* mind, IntentChannel* channel
)
{
    AISwingPlan* plan = &mind->swing;
    if (plan->decided == 0) {
        if (get_active_batter_index(match) == -1) return;
        if (cap_plan->fixed_hit) {
            mind->idea = (HitIdea){.hit = cap_plan->hit, .with_the_pitch = cap_plan->fixed_with_pitch};
        } else if (mind->idea.weighed == 0) {
            look_at_the_field(match, rules, field, mind); // a pitch before he had a thought
        }
        plan->heading_error = hand_heading_error(&mind->rng_seed);
        plan->vertical_tick_error = hand_vertical_ticks(&mind->rng_seed);
        plan->with_the_pitch = mind->idea.with_the_pitch;
        take_the_swing(plan, mind->idea.hit);
        plan->decided = 1;
        mind->idea.weighed = 0; // seen again with the ball in the air, it is to be weighed anew
        mind->thought_wait = 0;
    }
    intent_push(channel, (IntentMessage){.kind = INTENT_SWING_POWER, .as.swing_power = {.power = plan->power}});
    // Start walking to the chosen aim angle during the windup (just as a human strafes before release).
    intent_push(channel, (IntentMessage){.kind = INTENT_SWING_ANGLE, .as.swing_angle = {.angle = plan->angle}});
    if (match->catching_action.kind == CATCHING_ACTION_PITCHING) {
        order_runners_for_the_pitch(match, rules, plan->with_the_pitch, channel);
    }
}

// The batting controller, one tick: the dance's beats in the order they can arise.
void update_batting_ai(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const AIBattingPlan* plan,
    AIMind* mind, IntentChannel* channel
)
{
    const int airborne = match->ball.pitch_in_flight;

    // Answer an open free-walk offer, restated for as long as it is offered.
    if (match->offers.free_walk == 1) {
        const Scoreboard* sb = &rules->scoreboard;
        const int batting_team = get_batting_team_index(sb);
        const int catching_team = (batting_team + 1) % 2;
        const int accept = should_accept_free_walk(
            sb->period, sb->inning, rules->homerun_contest.pair_index, sb->pair_count,
            game_record_current_runs(&rules->record, sb, batting_team),
            game_record_current_runs(&rules->record, sb, catching_team)
        );
        intent_push(channel, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = accept}});
    }

    // Choose the batter once the ball is home, so the captain sees the settled bases.
    const int ball_home = ball_is_home(match, field);
    if (match->offers.batter_seat == 1 && ball_home) {
        declare_batter_choice(plan, channel);
    } else if (airborne) {
        play_the_flight(match, rules, &mind->swing, channel);
    }
    think_ahead(match, rules, field, plan, mind);

    if (!mind->swing.wrong_pitch && swing_may_be_declared(match)) {
        commit_swing(match, rules, field, plan, mind, channel);
    }

    // The swing plan lives exactly as long as one pitch (windup through flight) and is wiped by the
    // controller itself once no pitch is being delivered.
    if (!pitch_is_being_delivered(match) && mind->swing.decided) {
        mind->swing = (AISwingPlan){0};
        mind->idea = (HitIdea){0};
        mind->thought_wait = 0;
    }

    run_the_bases(match, rules, field, mind, channel);
}
