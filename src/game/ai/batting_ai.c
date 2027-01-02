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
#include "fielding.h"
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

// The batting controller's one-line helpers for runner order and lead place.
static void declare_run(IntentChannel* channel, BaseID base, RunnerOrder order)
{
    intent_push(
        channel, (IntentMessage){.kind = INTENT_RUNNER_ORDER, .as.runner_order = {.base = base, .order = order}}
    );
}

static void declare_lead(IntentChannel* channel, BaseID base, float metres)
{
    intent_push(
        channel, (IntentMessage){.kind = INTENT_RUNNER_LEAD, .as.runner_lead = {.base = base, .metres = metres}}
    );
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
// While standing ready before the pitch, the batter pictures hits one thought at a time and keeps the best
// (hit_picture.h). When the pitcher crouches he commits to that hit — power, aim, loft, and whether runners leave
// with the pitch — and does not re-search the field while the ball is in the air.

static void take_the_swing(AISwingPlan* plan, PicturedHit hit)
{
    plan->power = hit.power;
    plan->loft = hit.loft;
    plan->angle = -(hit.heading + plan->heading_error);
}

// Expected run-value risk of leaving with the pitch when balls == 0 (no väärä alla), scaled by the
// batter's observed opponent väärä rate: a caught väärä at home burns the 3rd-base runner instantly
// (§33), while 1st/2nd still force a throw. Once balls >= 1 (väärä alla), a second väärä yields a
// free walk (§26/§39), so the risk drops to zero.
static float vaara_leave_risk(const MatchSession* match, const GameRulesState* rules, const AIMind* mind)
{
    if (!mind->dials.use_tactics || rules->half_inning.balls >= 1) return 0.0f;
    if (get_base_controller(match, &rules->referee, BASE_THIRD) != -1) {
        return mind->expected_vaara_rate * (VALUE_AT_THIRD + 0.25f);
    }
    if (get_base_controller(match, &rules->referee, BASE_FIRST) != -1 ||
        get_base_controller(match, &rules->referee, BASE_SECOND) != -1) {
        return mind->expected_vaara_rate * 0.30f * VALUE_AT_SECOND;
    }
    return 0.0f;
}

// Observe the opponent's toss height once per pitch from physical ball launch speed (zero peeking at
// CatchingAction). Decays smoothly toward recent pitches so tolppa spam is automatically recognized.
static void observe_pitch_height(const MatchSession* match, AIMind* mind)
{
    if (!match->ball.pitch_in_flight) {
        mind->pitch_height_observed = 0;
        return;
    }
    if (mind->pitch_height_observed) return;
    mind->pitch_height_observed = 1;
    if (mind->dials.memory_decay <= 0.0f) return;
    const float obs = fminf(fmaxf((match->ball.velocity.y - PITCH_BASE_SPEED) / PITCH_POWER_CONSTANT, 0.0f), 1.0f);
    mind->expected_pitch_power += 0.35f * (obs - mind->expected_pitch_power);
}

// One thought before the pitch is let go.
static void
look_at_the_field(const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, AIMind* mind)
{
    SwingMoment moment;
    foresee_the_windup(&moment, match, rules, field, mind->expected_pitch_power, vaara_leave_risk(match, rules, mind));
    const PicturedHit fresh = draw_a_hit(&mind->rng_seed);
    think_of_a_hit(&mind->idea, &fresh, &moment, rules, field, mind->sight_scale, &mind->rng_seed);
}

static void think_ahead(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const AIBattingPlan* plan,
    AIMind* mind
)
{
    if (plan->fixed_hit || get_active_batter_index(match) == -1) return;
    const bool waiting = !mind->swing.decided && batter_stands_ready(&match->at_bat) && ball_is_home(match, field);
    if (!waiting) return;
    if (mind->thought_wait > 0) {
        mind->thought_wait--;
        return;
    }
    mind->thought_wait = mind->dials.thought_ticks - 1;
    look_at_the_field(match, rules, field, mind);
}

// ---- The runners
// -----------------------------------------------------------------------------------------------------

// Before the pitch is let go: a base runner who is to leave with it is armed, and one who is not
// stays calmly at his current lead (never dropping his lead as a tell). Both are repeat-safe values.
static void order_runners_for_the_pitch(
    const MatchSession* match, const GameRulesState* rules, int with_the_pitch, IntentChannel* channel
)
{
    for (int base = BASE_FIRST; base < BASE_COUNT; base++) {
        const int runner = get_base_controller(match, &rules->referee, (BaseID)base);
        if (runner == -1) continue;
        const PlayerUnitState state = match->players[runner].batting.presence.state;
        if (state != PLAYER_STATE_ON_BASE && state != PLAYER_STATE_LEADING) continue;
        declare_run(channel, (BaseID)base, with_the_pitch ? RUNNER_ORDER_WITH_PITCH : RUNNER_ORDER_STAY);
    }
}

// While play rests calmly at home before a pitch, execute the captain's planned dare leads on 1st/2nd.
static void maintain_pre_pitch_leads(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const AIBattingPlan* plan,
    IntentChannel* channel
)
{
    if (rules->referee.foul_state != FOUL_STATE_NONE || match->offers.free_walk != 0) return;
    const int lukkari = match->fielding_posts.baseman[BASE_HOME];
    if (lukkari == -1 || match->ball.holder != lukkari || !fielder_guards_base(match, field, lukkari, BASE_HOME)) {
        return;
    }
    if (match->catching_action.kind != CATCHING_ACTION_NONE || match->ball.pitch_in_flight ||
        !batter_stands_ready(&match->at_bat)) {
        return;
    }
    for (int base = BASE_FIRST; base <= BASE_SECOND; base++) {
        const int runner = get_base_controller(match, &rules->referee, (BaseID)base);
        if (runner == -1) continue;
        const PlayerUnitState state = match->players[runner].batting.presence.state;
        if (state == PLAYER_STATE_ON_BASE || state == PLAYER_STATE_LEADING) {
            declare_lead(channel, (BaseID)base, plan->lead_metres[base]);
        }
    }
}

// Pure physical check: is the ball-holder's body orientation during a throw gather facing near `base`?
// Reads ONLY physical body.orientation (never catching_action.as.throw.target), so mid-charge
// re-aim fakes fool the AI runner just like a human.
static bool thrower_faces_base(const MatchSession* match, const FieldPositions* field, BaseID base)
{
    const int holder = match->ball.holder;
    if (holder == -1) return false;
    const PlayerBody* body = &match->players[holder].body;
    const float olen = hypotf(body->orientation.x, body->orientation.z);
    if (olen < EPSILON) return false;
    const Vector3D target = (base == BASE_FIRST) ? field->first_base : field->second_base;
    const float dx = target.x - body->location.x;
    const float dz = target.z - body->location.z;
    const float dlen = hypotf(dx, dz);
    if (dlen < EPSILON) return false;
    const float cos_angle = (body->orientation.x * dx + body->orientation.z * dz) / (olen * dlen);
    return cos_angle > 0.92f; // within ~23 degrees
}

// The ball in play or a between-pitch pickoff / loose ball: everybody goes on or goes back as the
// judge has it, asked afresh every tick. Quiet between-pitch moments leave pre-pitch leads undisturbed,
// and during a between-pitch throw gather a leading runner only reacts after `gather_react_ticks` when
// the thrower's physical body orientation faces his base.
static void run_the_bases(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const AIBattingPlan* cap_plan,
    const AIMind* mind, IntentChannel* channel
)
{
    if (rules->referee.foul_state != FOUL_STATE_NONE || pitch_is_being_delivered(match)) return;
    // A hit has to be read by the runners too.
    if (match->ball.reaction_ticks > 0) return;

    const bool gathering_throw = (match->catching_action.kind == CATCHING_ACTION_THROWING);
    const bool loose_or_field_ball = (match->ball.holder == -1 || !ball_is_home(match, field));
    const bool hit_still_active =
        (rules->between_pitch.bat_outcome != BAT_OUTCOME_NONE && !batter_stands_ready(&match->at_bat));
    const int begin = team_player_begin(match->batting_team);
    bool any_running = false;
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (match->players[i].batting.presence.state == PLAYER_STATE_RUNNING) {
            any_running = true;
            break;
        }
    }

    // Between-pitch throw gather at home: read the thrower's physical body orientation after a
    // human-like reaction beat (never peeking at catching_action.as.throw.target).
    if (!hit_still_active && !loose_or_field_ball && !any_running) {
        if (gathering_throw && match->catching_action.timer >= cap_plan->gather_react_ticks) {
            for (int base = BASE_FIRST; base <= BASE_SECOND; base++) {
                const int runner = get_base_controller(match, &rules->referee, (BaseID)base);
                if (runner == -1 || match->players[runner].batting.presence.state != PLAYER_STATE_LEADING) continue;
                if (thrower_faces_base(match, field, (BaseID)base)) {
                    declare_run(channel, (BaseID)base, RUNNER_ORDER_RETURN);
                }
            }
        }
        return;
    }

    // During a clean between-pitch pickoff throw (not a batted ball, not dropped/on ground),
    // a batter standing at home does not jump out of the box to challenge a crisp throw to 2nd/3rd.
    const bool routine_pickoff_throw =
        !hit_still_active && !match->ball.batted_in_flight && !match->ball.on_ground && !match->ball.dropped_in_flight;

    const BallClock clock = ball_clock_with_sight(read_ball_clock(match, field), mind->sight_scale);
    const RunningPlan plan = judge_running(match, rules, field, &clock, stake_now(rules));
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        const PlayerInfo* player = &match->players[i];
        const BaseID base = player->batting.presence.base_id;
        if (base < BASE_HOME || base > BASE_THIRD) continue;
        // The command reaches whoever holds the base in law; anybody else on his way is past calling.
        if (get_base_controller(match, &rules->referee, base) != i) continue;
        const PlayerUnitState state = player->batting.presence.state;
        const bool forward = (state == PLAYER_STATE_RUNNING && player->path.going_forward);
        const bool leading = (state == PLAYER_STATE_LEADING);
        if (plan.goes[i] && !forward) {
            if (base == BASE_HOME && state == PLAYER_STATE_AT_BAT && routine_pickoff_throw) continue;
            if (base != BASE_HOME || rules->half_inning.batter_may_leave_home) {
                declare_run(channel, base, RUNNER_ORDER_NOW);
            }
        } else if (!plan.goes[i] && (forward || (leading && (hit_still_active || loose_or_field_ball)))) {
            declare_run(channel, base, RUNNER_ORDER_RETURN);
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

// Post-apex physical trigger: a batter cannot judge a pitch on tick 1 while it is still rising. Wait
// until the ball has clearly turned past its apex (or is descending well outside bat reach), then
// evaluate the perceived plate crossing with a sight_error-scaled visual spread.
static bool can_judge_pitch_flight(const BallInfo* ball)
{
    return ball->velocity.y < -0.04f || (ball->velocity.y < 0.0f && fabsf(ball->location.x) > BALL_MAX_OFFSET);
}

// The flight: judge the pitch once it is falling past its apex, and restate the swing for as long as
// the ball is up.
static void
play_the_flight(const MatchSession* match, const GameRulesState* rules, AIMind* mind, IntentChannel* channel)
{
    AISwingPlan* plan = &mind->swing;
    if (plan->pitch_judged == 0) {
        if (!can_judge_pitch_flight(&match->ball)) return;
        plan->pitch_judged = 1;
        const float u1 = (float)seeded_rand(&mind->rng_seed, 1001) / 1000.0f;
        const float u2 = (float)seeded_rand(&mind->rng_seed, 1001) / 1000.0f;
        const float spread = 0.08f + 0.60f * mind->dials.sight_error;
        const float est_x = ball_landing_point(match->ball, NULL).x + (u1 + u2 - 1.0f) * spread;
        if (fabsf(est_x) > PLATE_WIDTH * 0.5f + 0.10f) {
            plan->wrong_pitch = 1;
        }
        if (rules->half_inning.balls == 0 && mind->dials.memory_decay > 0.0f) {
            const bool has_runner = get_base_controller(match, &rules->referee, BASE_FIRST) != -1 ||
                                    get_base_controller(match, &rules->referee, BASE_SECOND) != -1 ||
                                    get_base_controller(match, &rules->referee, BASE_THIRD) != -1;
            if (has_runner) {
                mind->expected_vaara_rate += 0.30f * ((plan->wrong_pitch ? 1.0f : 0.0f) - mind->expected_vaara_rate);
            }
        }
    }

    if (plan->wrong_pitch == 1) {
        // Väärä — and nobody can say so until the ball is falling past its apex, which is what gives
        // a tactical väärä real bite against runners who broke with the pitch. Any runner who already
        // broke for the next base is called back; RUN_BACK turns a forward run into a return.
        for (int i = 1; i < BASE_COUNT; i++) {
            int index = get_base_controller(match, &rules->referee, (BaseID)i);
            if (index != -1 && (match->players[index].path.going_forward == 1 ||
                                match->players[index].batting.presence.state == PLAYER_STATE_LEADING)) {
                declare_run(channel, (BaseID)i, RUNNER_ORDER_RETURN);
            }
        }
        // The power was committed during the windup; taking it back now is worth a ball, where
        // swinging and missing would be worth a strike.
        if (plan->decided) {
            intent_push(channel, (IntentMessage){.kind = INTENT_SWING_PASS});
        }
    } else if (plan->decided == 1) {
        // The elevation is the flight's beat: where on the ball the bat meets it, which is a question
        // the batter answers while watching the pitch descend.
        intent_push(
            channel,
            (IntentMessage){.kind = INTENT_SWING_VERTICAL, .as.swing_vertical = {.vertical = vertical_for(match, plan)}}
        );
    }
}

// COMMIT THE POWER while the pitcher is still crouching — the batter's beat of the dance, and the AI takes it on the
// same terms a human does: there is no ball yet, so committing is a real commitment (a wrong pitch can still trap them)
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
    observe_pitch_height(match, mind);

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
        play_the_flight(match, rules, mind, channel);
    }
    maintain_pre_pitch_leads(match, rules, field, plan, channel);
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

    run_the_bases(match, rules, field, plan, mind, channel);
}
