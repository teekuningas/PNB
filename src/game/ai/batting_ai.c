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

// ---- The hit, imagined
// -----------------------------------------------------------------------------------------------
//
// The batter pictures hits he might make, flies each through the field as it stands, asks the judge what his side would
// have on the bases afterwards, and tries the best. How many he pictures and how nearly he hits what he pictured are
// all his skill; which hits are good, and against whom, he has to see like anybody else.

// Each candidate hit is pictured this many times, a little differently: a hit that only works when
// struck exactly is a poor one. How many candidates are pictured is mind->dials.imagination.
#define TIMES_PICTURED 3
#define WIDEST_HEADING 0.55f // the front side lines open 0.555 rad from the middle
#define FLATTEST_LOFT (-0.20f)
#define STEEPEST_LOFT 0.75f
#define SOFTEST_HIT 0.15f
// Common batter hand error (same at every AI level), expressed in ticks on the real input laws:
//   - heading: ±2.0 ticks of arc walk (BATTER_ANGLE_SPEED_CONSTANT = 0.02 rad/tick -> ±0.04 rad).
//   - vertical: triangular half-width in ticks on the 52-frame descent (SWING_VERTICAL_SWEEP_FRAMES),
//     applied through swing_geometry.h so a fast-falling tolppa turns the same tick error into twice
//     the loft error (more pop-ups and occasional timing whiffs past SWING_LOFT_LIMIT).
#define AI_SWING_HEADING_TICKS 2.0f
#define AI_SWING_HAND_TICKS 1.8f
// Typical falling speed used when picturing hit robustness during the windup (before the pitch exists).
#define TYPICAL_PITCH_CONTACT_VY (-0.13f)

typedef struct {
    float heading;
    float loft;
    float power;
} PicturedHit;

static float draw_between(unsigned int* seed, float low, float high)
{
    return low + (high - low) * (float)seeded_rand(seed, 1001) / 1000.0f;
}

static float draw_hand_ticks(unsigned int* seed, float half_width)
{
    const float u1 = (float)seeded_rand(seed, 1001) / 1000.0f;
    const float u2 = (float)seeded_rand(seed, 1001) / 1000.0f;
    return (u1 + u2 - 1.0f) * half_width;
}

static PicturedHit draw_hit(unsigned int* seed)
{
    PicturedHit hit;
    hit.heading = draw_between(seed, -WIDEST_HEADING, WIDEST_HEADING);
    hit.loft = draw_between(seed, FLATTEST_LOFT, STEEPEST_LOFT);
    hit.power = draw_between(seed, SOFTEST_HIT, 1.0f);
    return hit;
}

static PicturedHit struck_a_little_off(PicturedHit hit, unsigned int* seed)
{
    hit.heading += draw_between(seed, -AI_SWING_HEADING_TICKS, AI_SWING_HEADING_TICKS) * BATTER_ANGLE_SPEED_CONSTANT;
    const float tick_err = draw_hand_ticks(seed, AI_SWING_HAND_TICKS);
    const float v_err = tick_err / (float)SWING_VERTICAL_SWEEP_FRAMES;
    hit.loft += SWING_LOFT_GAIN * (-TYPICAL_PITCH_CONTACT_VY) * v_err;
    return hit;
}

// Advance `runner` along `way[0..points-1]` for `ticks` under the real acceleration and corner-turn law,
// updating its waypoint index when it rounds 3rd base's turn marker (`run_left_point`).
static void advance_runner_along(PlayerInfo* runner, const Vector3D* way, int points, float ticks)
{
    const float top_speed = player_run_speed(runner);
    Vector3D from = runner->body.location;
    Vector3D velocity = runner->body.velocity;
    float remaining = ticks;
    for (int i = 0; i < points && remaining > 0.0f; i++) {
        const float dx = way[i].x - from.x;
        const float dz = way[i].z - from.z;
        const float dist = hypotf(dx, dz);
        if (dist < EPSILON) {
            if (i + 1 < points) {
                runner->path.waypoint = i + 1;
                runner->body.target_location = way[i + 1];
            }
            continue;
        }
        const float speed = running_speed_toward(velocity.x, velocity.z, dx, dz);
        const float leg = running_ticks(speed, top_speed, dist);
        if (remaining < leg) {
            const float metres = running_metres(speed, top_speed, remaining);
            const float end_speed = fminf(speed + RUN_ACCELERATION * remaining, top_speed);
            from.x += dx * metres / dist;
            from.z += dz * metres / dist;
            velocity = (Vector3D){dx * end_speed / dist, 0.0f, dz * end_speed / dist};
            remaining = 0.0f;
        } else {
            const float end_speed = fminf(speed + RUN_ACCELERATION * leg, top_speed);
            from = way[i];
            velocity = (Vector3D){dx * end_speed / dist, 0.0f, dz * end_speed / dist};
            remaining -= leg;
            if (i + 1 < points) {
                runner->path.waypoint = i + 1;
                runner->body.target_location = way[i + 1];
            }
        }
    }
    runner->body.location = from;
    runner->body.velocity = velocity;
}

// The base runners as they will be when the bat meets the ball, if they leave with the pitch.
static void run_with_the_pitch(MatchSession* world, const FieldPositions* field, int ticks)
{
    const int begin = team_player_begin(world->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        const BaseID base = world->players[i].batting.presence.base_id;
        if (world->players[i].batting.presence.state != PLAYER_STATE_ON_BASE || base < BASE_FIRST ||
            base > BASE_THIRD) {
            continue;
        }
        PlayerInfo* runner = &world->players[i];
        run_to_next_base(world, field, i, base);
        if (base == BASE_THIRD) {
            const Vector3D way[2] = {field->run_left_point, field->home_run_point};
            advance_runner_along(runner, way, 2, (float)ticks);
        } else {
            const Vector3D target = runner->body.target_location;
            advance_runner_along(runner, &target, 1, (float)ticks);
        }
    }
}

// Bitmask of bases that matter to runners currently in play (each runner's own base and next base).
static unsigned active_runner_base_mask(const MatchSession* match)
{
    unsigned mask = 0u;
    const int begin = team_player_begin(match->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        const BattingPresence* at = &match->players[i].batting.presence;
        const bool in_play = at->state == PLAYER_STATE_AT_BAT || at->state == PLAYER_STATE_ON_BASE ||
                             at->state == PLAYER_STATE_LEADING || at->state == PLAYER_STATE_RUNNING;
        if (in_play && at->base_id >= BASE_HOME && at->base_id <= BASE_THIRD) {
            mask |= (1u << at->base_id) | (1u << ((at->base_id + 1) % BASE_COUNT));
        }
    }
    return mask;
}

// Fly one pictured hit once and weigh it against both staying (`worlds[0]`) and leaving with the pitch
// (`worlds[1]`, when base runners exist). Fielders and ball flight are identical in both worlds, so the
// ball clock is computed once per hit.
static void weigh_hit_both_worlds(
    const MatchSession worlds[2], bool has_base_runners, const GameRulesState* rules, const FieldPositions* field,
    PicturedHit hit, BattingStake stake, float sight_scale, unsigned base_mask, float out_worth[2]
)
{
    // A perturbed loft past the bat's contact limit is a timing whiff (everybody stays put).
    if (fabsf(hit.loft - SWING_LEVEL_LOFT) > SWING_LOFT_LIMIT) {
        const float w = worth_after_laiton(&worlds[0], rules, field, stake);
        out_worth[0] += w;
        if (has_base_runners) out_worth[1] += w;
        return;
    }

    MatchSession ball_world = worlds[0];
    const int batter = get_active_batter_index(&worlds[0]);
    ball_world.ball.location = (Vector3D){0.0f, BAT_CONTACT_HEIGHT, 0.0f};
    launch_batted_ball(
        &ball_world.ball,
        batted_ball_velocity(hit.heading, hit.loft, hit_speed(hit.power, worlds[0].players[batter].attributes.power)),
        FIELDERS_REACTION_TICKS
    );
    ball_world.catching_action = (CatchingAction){0};

    // Fly catches happen in the air before a ball can land out of bounds (§30 before §29).
    const BallClock clock = ball_clock_with_sight(read_ball_clock_for(&ball_world, field, base_mask), sight_scale);
    if (clock.koppi_ticks <= 0.0f) {
        BallInfo lands = ball_world.ball;
        lands.location = ball_landing_point(ball_world.ball, &field->arena);
        if (is_ball_out_of_bounds(&lands, field)) {
            const float w = worth_after_laiton(&worlds[0], rules, field, stake);
            out_worth[0] += w;
            if (has_base_runners) out_worth[1] += w;
            return;
        }
    }

    out_worth[0] += judge_running(&ball_world, rules, field, &clock, stake).worth;
    if (has_base_runners) {
        MatchSession running_world = worlds[1];
        running_world.ball = ball_world.ball;
        running_world.catching_action = (CatchingAction){0};
        out_worth[1] += judge_running(&running_world, rules, field, &clock, stake).worth;
    }
}

static bool any_runner_on_field_bases(const MatchSession* match)
{
    const int begin = team_player_begin(match->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        const BattingPresence* at = &match->players[i].batting.presence;
        if (at->state == PLAYER_STATE_ON_BASE && at->base_id >= BASE_FIRST && at->base_id <= BASE_THIRD) {
            return true;
        }
    }
    return false;
}

// Look at the field once with the runners staying for the hit and once with them leaving as the pitch does, and picture
// hits into both.
static void picture_the_swing(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, BattingStake stake,
    AIMind* mind
)
{
    const int hits_pictured = (mind->dials.imagination > 0) ? mind->dials.imagination : AI_DEFAULT_IMAGINATION;
    const bool has_base_runners = any_runner_on_field_bases(match);
    MatchSession worlds[2] = {*match, *match};
    if (has_base_runners) {
        const BallInfo typical_pitch = {
            .location = {0.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f},
            .velocity = pitch_velocity_from_aim(0.25f, 0.0f),
            .moving = 1,
        };
        const int flight = ball_ticks_to_fall_to(typical_pitch, BAT_CONTACT_HEIGHT);
        run_with_the_pitch(&worlds[1], field, flight);
    }
    const unsigned base_mask = active_runner_base_mask(match);

    AISwingPlan* plan = &mind->swing;
    PicturedHit best = {.loft = SWING_LEVEL_LOFT, .power = 1.0f};
    float best_worth = -INFINITY;
    plan->with_the_pitch = 0;
    const int options = has_base_runners ? 2 : 1;
    for (int i = 0; i < hits_pictured; i++) {
        const PicturedHit meant = draw_hit(&mind->rng_seed);
        float worth[2] = {0.0f, 0.0f};
        for (int n = 0; n < TIMES_PICTURED; n++) {
            const PicturedHit struck = struck_a_little_off(meant, &mind->rng_seed);
            weigh_hit_both_worlds(
                worlds, has_base_runners, rules, field, struck, stake, mind->sight_scale, base_mask, worth
            );
        }
        for (int with_pitch = 0; with_pitch < options; with_pitch++) {
            if (worth[with_pitch] <= best_worth) continue;
            best_worth = worth[with_pitch];
            best = meant;
            plan->with_the_pitch = with_pitch;
        }
    }
    // Commit the intended hit plus the hand's execution error in ticks: heading walks slightly off target,
    // and vertical timing error is applied on the actual falling pitch through swing_geometry.h.
    const float heading_err =
        draw_between(&mind->rng_seed, -AI_SWING_HEADING_TICKS, AI_SWING_HEADING_TICKS) * BATTER_ANGLE_SPEED_CONSTANT;
    plan->power = best.power;
    plan->loft = best.loft;
    plan->vertical_tick_error = draw_hand_ticks(&mind->rng_seed, AI_SWING_HAND_TICKS);
    plan->angle = -(best.heading + heading_err);
    plan->decided = 1;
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
// something to cost the batter. The whole swing is pictured here, once per pitch. "As early as it legally can" rather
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
            // Fixed-plan robot: carry out the captain's constant hit through the exact same hand scatter.
            const float heading_err = draw_between(&mind->rng_seed, -AI_SWING_HEADING_TICKS, AI_SWING_HEADING_TICKS) *
                                      BATTER_ANGLE_SPEED_CONSTANT;
            plan->power = cap_plan->fixed_power;
            plan->loft = cap_plan->fixed_loft;
            plan->vertical_tick_error = draw_hand_ticks(&mind->rng_seed, AI_SWING_HAND_TICKS);
            plan->angle = -(cap_plan->fixed_heading + heading_err);
            plan->with_the_pitch = cap_plan->fixed_with_pitch;
            plan->decided = 1;
        } else {
            BattingStake stake = stake_now(rules);
            stake.tries_left = (stake.tries_left > 0) ? stake.tries_left - 1 : 0; // this swing spends one
            picture_the_swing(match, rules, field, stake, mind);
        }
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

    if (!mind->swing.wrong_pitch && swing_may_be_declared(match)) {
        commit_swing(match, rules, field, plan, mind, channel);
    }

    // The swing plan lives exactly as long as one pitch (windup through flight) and is wiped by the
    // controller itself once no pitch is being delivered.
    if (!pitch_is_being_delivered(match)) {
        mind->swing = (AISwingPlan){0};
    }

    run_the_bases(match, rules, field, mind, channel);
}
