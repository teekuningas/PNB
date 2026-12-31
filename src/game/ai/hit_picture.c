#include "ai/hit_picture.h"
#include <math.h>
#include <stddef.h>
#include "actions/batting_system.h"
#include "actions_pure/batting_physics.h"
#include "actions_pure/pitching_physics.h"
#include "actions_pure/swing_geometry.h"
#include "ball_catch.h"
#include "ball_flight.h"
#include "ball_physics.h"
#include "base_logic.h"
#include "player_motion.h"
#include "rng.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/rules_strikes.h"
#include "runner_paths.h"
#include "running.h"
#include "vector_math.h"

// A hit that only works when struck exactly is a poor one, so each is struck this many times.
#define TIMES_PICTURED 3
// The best so far is remembered as the mean of its weighings, the last ones above all: the field may have moved.
#define WEIGHINGS_REMEMBERED 12
#define WIDEST_HEADING 0.55f // the front side lines open 0.555 rad from the middle
#define FLATTEST_LOFT (-0.20f)
#define STEEPEST_LOFT 0.75f
#define SOFTEST_HIT 0.15f
#define HAND_HEADING_TICKS 2.0f
#define HAND_VERTICAL_TICKS 1.8f
#define ORDINARY_PITCH 0.25f

static float draw_between(unsigned int* seed, float low, float high)
{
    return low + (high - low) * (float)seeded_rand(seed, 1001) / 1000.0f;
}

float hand_heading_error(unsigned int* seed)
{
    return draw_between(seed, -HAND_HEADING_TICKS, HAND_HEADING_TICKS) * BATTER_ANGLE_SPEED_CONSTANT;
}

float hand_vertical_ticks(unsigned int* seed)
{
    const float u1 = (float)seeded_rand(seed, 1001) / 1000.0f;
    const float u2 = (float)seeded_rand(seed, 1001) / 1000.0f;
    return (u1 + u2 - 1.0f) * HAND_VERTICAL_TICKS;
}

PicturedHit draw_a_hit(unsigned int* seed)
{
    PicturedHit hit;
    hit.heading = draw_between(seed, -WIDEST_HEADING, WIDEST_HEADING);
    hit.loft = draw_between(seed, FLATTEST_LOFT, STEEPEST_LOFT);
    hit.power = draw_between(seed, SOFTEST_HIT, 1.0f);
    return hit;
}

// ---- The moment of the hit --------------------------------------------------------------------------------------

// Take `runner` on along his way for `ticks` by the law of running, round third's corner when he comes to it.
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

static bool on_a_field_base(const PlayerInfo* player)
{
    const BattingPresence* at = &player->batting.presence;
    return at->base_id >= BASE_FIRST && at->base_id <= BASE_THIRD;
}

// Every base runner who is on his way forward, as far on as he will be in `ticks`.
static void advance_the_runners(MatchSession* world, const FieldPositions* field, int ticks)
{
    const int begin = team_player_begin(world->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        PlayerInfo* runner = &world->players[i];
        if (!on_a_field_base(runner) || runner->batting.presence.state != PLAYER_STATE_RUNNING ||
            !runner->path.going_forward) {
            continue;
        }
        if (runner->batting.presence.base_id == BASE_THIRD) {
            const Vector3D way[2] = {field->run_left_point, field->home_run_point};
            const int passed = (runner->path.waypoint != 0) ? 1 : 0;
            advance_runner_along(runner, &way[passed], 2 - passed, (float)ticks);
        } else {
            const Vector3D target = runner->body.target_location;
            advance_runner_along(runner, &target, 1, (float)ticks);
        }
    }
}

// Everybody who stands on a field base sets off for the next. False when nobody does.
static bool send_the_runners(MatchSession* world, const FieldPositions* field)
{
    bool anybody = false;
    const int begin = team_player_begin(world->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        const BattingPresence* at = &world->players[i].batting.presence;
        if (!on_a_field_base(&world->players[i]) || at->state != PLAYER_STATE_ON_BASE) continue;
        run_to_next_base(world, field, i, at->base_id);
        anybody = true;
    }
    return anybody;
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

// What is at stake once this swing is spent.
static BattingStake stake_after_the_swing(const GameRulesState* rules)
{
    const int left = CORRECT_PITCHES_PER_BATTING_TURN - rules->half_inning.strikes - 1;
    return (BattingStake){.tries_left = (left > 0) ? left : 0, .contest = rules->scoreboard.period >= 4};
}

// How long the pitch still falls before the bat can meet it; `ball` ends there.
static int fall_to_the_bat(BallInfo* ball)
{
    const int ticks = ball_ticks_to_fall_to(*ball, BAT_CONTACT_HEIGHT);
    for (int t = 0; t < ticks; t++) {
        ball_step(ball, NULL, false);
    }
    return ticks;
}

void foresee_the_windup(
    SwingMoment* moment, const MatchSession* match, const GameRulesState* rules, const FieldPositions* field
)
{
    BallInfo pitch = {
        .location = {0.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f},
        .velocity = pitch_velocity_from_aim(ORDINARY_PITCH, 0.0f),
        .moving = 1,
    };
    const int flight = fall_to_the_bat(&pitch);
    moment->world[0] = *match;
    moment->world[1] = *match;
    moment->choices = send_the_runners(&moment->world[1], field) ? 2 : 1;
    advance_the_runners(&moment->world[1], field, flight);
    moment->base_mask = active_runner_base_mask(match);
    moment->falling = pitch.velocity.y;
    moment->stake = stake_after_the_swing(rules);
}

void foresee_the_flight(
    SwingMoment* moment, const MatchSession* match, const GameRulesState* rules, const FieldPositions* field
)
{
    BallInfo pitch = match->ball;
    const int flight = fall_to_the_bat(&pitch);
    moment->world[0] = *match;
    moment->choices = 1;
    advance_the_runners(&moment->world[0], field, flight);
    moment->base_mask = active_runner_base_mask(match);
    moment->falling = pitch.velocity.y;
    moment->stake = stake_after_the_swing(rules);
}

// ---- The picture ------------------------------------------------------------------------------------------------

// Nothing came of it: a miss or a hit outside, and everybody is where he was.
static void add_for_everybody(const SwingMoment* moment, float value, float worth[2])
{
    for (int c = 0; c < moment->choices; c++) {
        worth[c] += value;
    }
}

// Strike `hit` just so. The men in the field and the ball's flight are the same whatever the runners do, so the ball's
// clock is read once.
static void strike(
    const SwingMoment* moment, const GameRulesState* rules, const FieldPositions* field, PicturedHit hit,
    float sight_scale, float worth[2]
)
{
    const MatchSession* now = &moment->world[0];
    if (fabsf(hit.loft - SWING_LEVEL_LOFT) > SWING_LOFT_LIMIT) {
        add_for_everybody(moment, worth_after_laiton(now, rules, field, moment->stake), worth);
        return;
    }

    MatchSession struck = *now;
    const int batter = get_active_batter_index(now);
    struck.ball.location = (Vector3D){0.0f, BAT_CONTACT_HEIGHT, 0.0f};
    launch_batted_ball(
        &struck.ball,
        batted_ball_velocity(hit.heading, hit.loft, hit_speed(hit.power, now->players[batter].attributes.power)),
        FIELDERS_REACTION_TICKS
    );
    struck.catching_action = (CatchingAction){0};

    // A ball caught in the air never lands outside (§30 before §29).
    const BallClock clock = ball_clock_with_sight(read_ball_clock_for(&struck, field, moment->base_mask), sight_scale);
    if (clock.koppi_ticks <= 0.0f) {
        BallInfo lands = struck.ball;
        lands.location = ball_landing_point(struck.ball, &field->arena);
        if (is_ball_out_of_bounds(&lands, field)) {
            add_for_everybody(moment, worth_after_laiton(now, rules, field, moment->stake), worth);
            return;
        }
    }

    worth[0] += judge_running(&struck, rules, field, &clock, moment->stake).worth;
    if (moment->choices == 1) return;
    MatchSession running = moment->world[1];
    running.ball = struck.ball;
    running.catching_action = (CatchingAction){0};
    worth[1] += judge_running(&running, rules, field, &clock, moment->stake).worth;
}

// Weigh `hit` a few times, each a little off as a hand is: what the judge says is left, staying and leaving.
static void weigh_a_hit(
    const SwingMoment* moment, const GameRulesState* rules, const FieldPositions* field, PicturedHit hit,
    float sight_scale, unsigned int* seed, float worth[2]
)
{
    worth[0] = 0.0f;
    worth[1] = 0.0f;
    for (int n = 0; n < TIMES_PICTURED; n++) {
        PicturedHit struck = hit;
        struck.heading += hand_heading_error(seed);
        struck.loft +=
            SWING_LOFT_GAIN * (-moment->falling) * hand_vertical_ticks(seed) / (float)SWING_VERTICAL_SWEEP_FRAMES;
        strike(moment, rules, field, struck, sight_scale, worth);
    }
    worth[0] /= (float)TIMES_PICTURED;
    worth[1] /= (float)TIMES_PICTURED;
}

void think_of_a_hit(
    HitIdea* best, const PicturedHit* fresh, const SwingMoment* moment, const GameRulesState* rules,
    const FieldPositions* field, float sight_scale, unsigned int* seed
)
{
    float worth[2];
    if (best->weighed > 0) {
        weigh_a_hit(moment, rules, field, best->hit, sight_scale, seed, worth);
        const int with = (moment->choices == 2) ? best->with_the_pitch : 0;
        const float before = (float)((best->weighed < WEIGHINGS_REMEMBERED) ? best->weighed : WEIGHINGS_REMEMBERED);
        best->worth = (best->worth * before + worth[with]) / (before + 1.0f);
        best->weighed++;
    }
    if (!fresh) return;
    weigh_a_hit(moment, rules, field, *fresh, sight_scale, seed, worth);
    for (int with = 0; with < moment->choices; with++) {
        if (best->weighed > 0 && worth[with] <= best->worth) continue;
        *best = (HitIdea){.hit = *fresh, .with_the_pitch = with, .worth = worth[with], .weighed = 1};
    }
}
