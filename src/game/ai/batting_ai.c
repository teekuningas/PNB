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

// How crowded the bases are, in the three grades the batting strategy distinguishes.
static AIFieldOccupancy field_status(const MatchSession* match, const RefereeState* referee)
{
    if (get_base_controller(match, referee, BASE_FIRST) != -1) return AI_FIELD_FIRST_OCCUPIED;
    if (get_base_controller(match, referee, BASE_SECOND) != -1 ||
        get_base_controller(match, referee, BASE_THIRD) != -1) {
        return AI_FIELD_SCORING;
    }
    return AI_FIELD_EMPTY;
}

// §27 gives the list, the strategy picks from it, and the pick is declared as a value. Restated every
// frame the decision is open rather than sent once: the value means the same thing however often it
// arrives, so the AI never has to track when the seat becomes free.
static void declare_batter_choice(const MatchSession* match, const GameRulesState* rules, IntentChannel* channel)
{
    int candidates[BATTER_CANDIDATE_MAX];
    const int count = list_batter_candidates(match, &rules->scoreboard, &rules->half_inning, candidates);
    if (count == 0) return;

    const int bat_base = team_player_begin(match->batting_team);
    BatterCandidate scored[BATTER_CANDIDATE_MAX];
    for (int c = 0; c < count; c++) {
        const int pid = bat_base + candidates[c];
        scored[c].index = candidates[c];
        scored[c].power = match->players[pid].attributes.power;
        scored[c].speed = match->players[pid].attributes.speed;
    }

    const int choice = choose_batter(scored, count, field_status(match, &rules->referee));
    if (choice != -1) {
        intent_push(channel, (IntentMessage){.kind = INTENT_SELECT_BATTER, .as.select_batter = {.index = choice}});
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
// How far a hit comes off from what was meant, at most, in radians.
#define HEADING_ERROR 0.05f
#define LOFT_ERROR 0.09f

typedef struct {
    float heading;
    float loft;
    float power;
} PicturedHit;

static float draw_between(unsigned int* seed, float low, float high)
{
    return low + (high - low) * (float)seeded_rand(seed, 1001) / 1000.0f;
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
    hit.heading += draw_between(seed, -HEADING_ERROR, HEADING_ERROR);
    hit.loft += draw_between(seed, -LOFT_ERROR, LOFT_ERROR);
    return hit;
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
        const float dx = runner->body.target_location.x - runner->body.location.x;
        const float dz = runner->body.target_location.z - runner->body.location.z;
        const float way = fmaxf(hypotf(dx, dz), EPSILON);
        const float top_speed = player_run_speed(runner);
        const float metres = running_metres(0.0f, top_speed, (float)ticks);
        const float speed = fminf(RUN_ACCELERATION * (float)ticks, top_speed);
        vec3_add_xz(&runner->body.location, dx * metres / way, dz * metres / way);
        vec3_set_xz(&runner->body.velocity, dx * speed / way, dz * speed / way);
    }
}

// What the batting side has once a hit off this bat has been played out, in runs.
static float worth_of_hit(
    const MatchSession* match, const FieldPositions* field, PicturedHit hit, BattingStake stake, float sight_scale
)
{
    MatchSession world = *match;
    const int batter = get_active_batter_index(match);
    world.ball.location = (Vector3D){0.0f, BAT_CONTACT_HEIGHT, 0.0f};
    launch_batted_ball(
        &world.ball,
        batted_ball_velocity(hit.heading, hit.loft, hit_speed(hit.power, match->players[batter].attributes.power)),
        FIELDERS_REACTION_TICKS
    );
    world.catching_action = (CatchingAction){0};

    BallInfo lands = world.ball;
    lands.location = ball_landing_point(world.ball, &field->arena);
    if (is_ball_out_of_bounds(&lands, field)) {
        return worth_after_laiton(match, field, stake);
    }
    const BallClock clock = ball_clock_with_sight(read_ball_clock(&world, field), sight_scale);
    return judge_running(&world, field, &clock, stake).worth;
}

// Look at the field once with the runners staying for the hit and once with them leaving as the pitch does, and picture
// hits into both.
static void picture_the_swing(const MatchSession* match, const FieldPositions* field, BattingStake stake, AIMind* mind)
{
    const int hits_pictured = (mind->dials.imagination > 0) ? mind->dials.imagination : AI_DEFAULT_IMAGINATION;
    const float typical_pitch = pitch_velocity_from_aim(0.5f, 0.0f).y;
    const int flight = (int)(2.0f * typical_pitch / GRAVITY);
    MatchSession worlds[2] = {*match, *match};
    run_with_the_pitch(&worlds[1], field, flight);

    AISwingPlan* plan = &mind->swing;
    PicturedHit best = {.loft = SWING_LEVEL_LOFT, .power = 1.0f};
    float best_worth = -INFINITY;
    for (int i = 0; i < hits_pictured; i++) {
        const PicturedHit meant = draw_hit(&mind->rng_seed);
        float worth[2] = {0.0f, 0.0f};
        for (int n = 0; n < TIMES_PICTURED; n++) {
            const PicturedHit struck = struck_a_little_off(meant, &mind->rng_seed);
            worth[0] += worth_of_hit(&worlds[0], field, struck, stake, mind->sight_scale);
            worth[1] += worth_of_hit(&worlds[1], field, struck, stake, mind->sight_scale);
        }
        for (int with_pitch = 0; with_pitch < 2; with_pitch++) {
            if (worth[with_pitch] <= best_worth) continue;
            best_worth = worth[with_pitch];
            best = meant;
            plan->with_the_pitch = with_pitch;
        }
    }
    const PicturedHit struck = struck_a_little_off(best, &mind->rng_seed);
    plan->power = struck.power;
    plan->loft = struck.loft;
    plan->angle = -struck.heading;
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
    const RunningPlan plan = judge_running(match, field, &clock, stake_now(rules));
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

// The bat's elevation that gives the hit its loft, for this ball as it will be falling when the bat meets it.
static float vertical_for(const MatchSession* match, const AISwingPlan* plan)
{
    BallInfo ball = match->ball;
    for (int ticks = ball_ticks_to_fall_to(ball, BAT_CONTACT_HEIGHT); ticks > 0; ticks--) {
        ball_step(&ball, NULL, false);
    }
    return swing_vertical_for_loft(plan->loft - SWING_LEVEL_LOFT, ball.velocity.y);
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
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, AIMind* mind,
    IntentChannel* channel
)
{
    AISwingPlan* plan = &mind->swing;
    if (plan->decided == 0) {
        if (get_active_batter_index(match) == -1) return;
        BattingStake stake = stake_now(rules);
        stake.tries_left = (stake.tries_left > 0) ? stake.tries_left - 1 : 0; // this swing spends one
        picture_the_swing(match, field, stake, mind);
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
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, AIMind* mind,
    IntentChannel* channel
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

    // Choose the batter once the ball is home, so the strategy sees the settled bases.
    const int ball_home = ball_is_home(match, field);
    if (match->offers.batter_seat == 1 && ball_home) {
        declare_batter_choice(match, rules, channel);
    } else if (airborne) {
        play_the_flight(match, rules, &mind->swing, channel);
    }

    if (!mind->swing.wrong_pitch && swing_may_be_declared(match)) {
        commit_swing(match, rules, field, mind, channel);
    }

    // The swing plan lives exactly as long as one pitch (windup through flight) and is wiped by the
    // controller itself once no pitch is being delivered.
    if (!pitch_is_being_delivered(match)) {
        mind->swing = (AISwingPlan){0};
    }

    run_the_bases(match, rules, field, mind, channel);
}
