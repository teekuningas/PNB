#include "ai/play_judge.h"
#include <math.h>
#include "actions/throwing_system.h" // throw_target_point
#include "actions_pure/throwing_physics.h"
#include "ball_physics.h"
#include "field_layout.h"
#include "fielding.h"
#include "player_motion.h"
#include "running.h"
#include "vector_math.h"

// The throws worth weighing: a harder one flies faster and takes longer to gather.
#define THROWS_WEIGHED 5
#define SOFTEST_THROW_WEIGHED 0.5f

float value_at_base(BaseID base)
{
    switch (base) {
    case BASE_FIRST:
        return VALUE_AT_FIRST;
    case BASE_SECOND:
        return VALUE_AT_SECOND;
    case BASE_THIRD:
        return VALUE_AT_THIRD;
    case BASE_HOME_SCORED:
        return 1.0f;
    default:
        return 0.0f;
    }
}

BallToBase ball_to_base(
    const MatchSession* match, const FieldPositions* field, int thrower, Vector3D from, float from_tick, BaseID base
)
{
    const PlayerInfo* player = &match->players[thrower];
    const Vector3D target = throw_target_point(field, base);
    const float distance = vec3_distance_xz(&from, &target);
    BallToBase best = {.ticks = INFINITY, .power = 1.0f, .throw_ticks = INFINITY};
    for (int i = 0; i < THROWS_WEIGHED; i++) {
        const float power =
            SOFTEST_THROW_WEIGHED + (1.0f - SOFTEST_THROW_WEIGHED) * (float)i / (float)(THROWS_WEIGHED - 1);
        const float ticks = (float)throw_windup_total_frames(power) +
                            ball_ticks_to_cover(distance, throw_speed(power, player->attributes.power));
        if (ticks < best.throw_ticks) best = (BallToBase){.ticks = ticks, .power = power, .throw_ticks = ticks};
    }
    best.receiver_ticks = soonest_to_base(match, field, base, thrower).ticks;
    best.ticks = fmaxf(from_tick + best.throw_ticks, best.receiver_ticks);
    // He runs with it from where he took it; one who has it already keeps the speed he has.
    const Vector3D velocity = (match->ball.holder == thrower) ? player->body.velocity : (Vector3D){0};
    const float speed = running_speed_toward(velocity.x, velocity.z, target.x - from.x, target.z - from.z);
    const float walk =
        from_tick + running_ticks(speed, player_run_speed(player), metres_to_base(field, base, from, target));
    if (walk < best.ticks) {
        best.ticks = walk;
        best.on_foot = true;
    }
    return best;
}

static BallClock clock_from(const MatchSession* match, const FieldPositions* field, int man, Vector3D at, float tick)
{
    BallClock clock = {0};
    for (int base = BASE_HOME; base < BASE_COUNT; base++) {
        clock.to[base] = ball_to_base(match, field, man, at, tick, (BaseID)base);
    }
    return clock;
}

BallClock read_ball_clock(const MatchSession* match, const FieldPositions* field)
{
    const BallInfo* ball = &match->ball;
    if (ball->holder != -1) {
        return clock_from(match, field, ball->holder, match->players[ball->holder].body.location, 0.0f);
    }
    const BaseArrival receiver = throw_receiver(match, field);
    if (receiver.fielder != -1) {
        const Vector3D target = throw_target_point(field, ball->thrown_to);
        BallClock clock = clock_from(match, field, receiver.fielder, target, receiver.ticks);
        clock.to[ball->thrown_to].ticks = receiver.ticks;
        return clock;
    }

    BallMeeting meetings[ROSTER_SIZE];
    fielding_meetings(match, &field->arena, meetings);
    const int begin = team_player_begin((match->batting_team + 1) % 2);
    int soonest = -1;
    for (int s = 0; s < ROSTER_SIZE; s++) {
        if (!player_is_fielding(match, begin + s)) continue;
        if (soonest == -1 || meetings[s].ticks < meetings[soonest].ticks) soonest = s;
    }
    if (soonest == -1) return (BallClock){0};
    BallClock clock = clock_from(match, field, begin + soonest, meetings[soonest].point, meetings[soonest].ticks);
    if (ball->batted_in_flight && meetings[soonest].on_the_fly) clock.koppi_ticks = meetings[soonest].ticks;
    return clock;
}

// From point to point, losing at each turn what he loses on the field.
static float ticks_along(const PlayerInfo* runner, const Vector3D* way, int points)
{
    const float top_speed = player_run_speed(runner);
    float ticks = 0.0f;
    Vector3D from = runner->body.location;
    Vector3D velocity = runner->body.velocity;
    for (int i = 0; i < points; i++) {
        const float dx = way[i].x - from.x;
        const float dz = way[i].z - from.z;
        const float metres = fmaxf(hypotf(dx, dz), EPSILON);
        const float speed = running_speed_toward(velocity.x, velocity.z, dx, dz);
        const float leg = running_ticks(speed, top_speed, metres);
        const float then = fminf(speed + RUN_ACCELERATION * leg, top_speed);
        velocity = (Vector3D){dx * then / metres, 0.0f, dz * then / metres};
        from = way[i];
        ticks += leg;
    }
    return ticks;
}

float runner_ticks_forward(const MatchSession* match, const FieldPositions* field, int runner)
{
    const PlayerInfo* player = &match->players[runner];
    switch (player->batting.presence.base_id) {
    case BASE_HOME:
        return ticks_along(player, &field->first_base_run, 1);
    case BASE_FIRST:
        return ticks_along(player, &field->second_base_run, 1);
    case BASE_SECOND:
        return ticks_along(player, &field->third_base_run, 1);
    case BASE_THIRD: {
        const Vector3D way[2] = {field->run_left_point, field->home_run_point};
        return (player->path.waypoint == 0) ? ticks_along(player, way, 2) : ticks_along(player, &way[1], 1);
    }
    default:
        return 0.0f;
    }
}

float runner_ticks_back(const MatchSession* match, const FieldPositions* field, int runner)
{
    const PlayerInfo* player = &match->players[runner];
    switch (player->batting.presence.base_id) {
    case BASE_HOME:
        return ticks_along(player, &field->pitch_plate, 1);
    case BASE_FIRST:
        return ticks_along(player, &field->first_base_run, 1);
    case BASE_SECOND:
        return ticks_along(player, &field->second_base_run, 1);
    case BASE_THIRD: {
        const Vector3D way[2] = {field->run_left_point, field->third_base_run};
        return (player->path.waypoint == 0) ? ticks_along(player, &way[1], 1) : ticks_along(player, way, 2);
    }
    default:
        return 0.0f;
    }
}

// One man on the bases, as the judge weighs him.
typedef struct {
    int player;
    BaseID from;
    bool standing; // on his base, where nothing can happen to him
    float forward; // ticks to the next base
    float back; // ticks back to safety
    float worth_there; // reached the next base
    float worth_here; // kept the one he has
} RunnerAtStake;

static RunnerAtStake
weigh_runner(const MatchSession* match, const FieldPositions* field, int player, BattingStake stake)
{
    const BattingPresence* at = &match->players[player].batting.presence;
    RunnerAtStake runner = {
        .player = player,
        .from = at->base_id,
        .standing = at->state == PLAYER_STATE_ON_BASE || at->state == PLAYER_STATE_AT_BAT,
        .forward = runner_ticks_forward(match, field, player),
        .back = runner_ticks_back(match, field, player),
        .worth_there = value_at_base((at->base_id == BASE_THIRD) ? BASE_HOME_SCORED : (BaseID)(at->base_id + 1)),
        .worth_here = value_at_base(at->base_id),
    };
    if (at->base_id == BASE_HOME) runner.worth_here = VALUE_OF_A_TRY * (float)stake.tries_left;
    if (stake.contest) {
        runner.worth_there = (at->base_id == BASE_THIRD) ? 1.0f : 0.0f;
        runner.worth_here = (at->base_id == BASE_THIRD) ? VALUE_AT_THIRD * (float)stake.tries_left / 2.0f : 0.0f;
    }
    if (match->ball.reaction_ticks > 0 && runner.standing) runner.forward += (float)match->ball.reaction_ticks;
    return runner;
}

// Everybody who stays keeps his base, so nobody may run to it.
static bool can_go_together(const RunnerAtStake* runners, int count, unsigned going, BattingStake stake)
{
    for (int i = 0; i < count; i++) {
        const bool goes = (going >> i) & 1u;
        if (runners[i].from == BASE_HOME && stake.tries_left == 0 && !goes) return false;
        for (int j = 0; j < count && !goes; j++) {
            if (((going >> j) & 1u) && runners[j].from + 1 == (int)runners[i].from) return false;
        }
    }
    return true;
}

// Whether he is safe, going on or going back, with the ball at the next base after `ball_ticks`.
static bool is_safe(const RunnerAtStake* runner, bool goes, float ball_ticks, float koppi_ticks)
{
    if (!goes && runner->standing) return true;
    // A hit caught in the air wounds whoever is off his base.
    if (koppi_ticks > 0.0f) return !goes && runner->back < koppi_ticks;
    return (goes ? runner->forward : runner->back) < ball_ticks;
}

static float worth_of_going(const RunnerAtStake* runners, int count, unsigned going, const BallClock* clock)
{
    float worth = 0.0f;
    for (int i = 0; i < count; i++) {
        const bool goes = (going >> i) & 1u;
        const float ball_ticks = clock->to[(runners[i].from + 1) % BASE_COUNT].ticks;
        if (!is_safe(&runners[i], goes, ball_ticks, clock->koppi_ticks)) continue;
        worth += goes ? runners[i].worth_there : runners[i].worth_here;
    }
    return worth;
}

// More men than bases are on their way at once only when one is leaving a base another is coming to.
#define MOST_RUNNERS_WEIGHED 6

static int gather_runners(
    const MatchSession* match, const FieldPositions* field, BattingStake stake,
    RunnerAtStake runners[MOST_RUNNERS_WEIGHED]
)
{
    int count = 0;
    const int begin = team_player_begin(match->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE && count < MOST_RUNNERS_WEIGHED; i++) {
        const BattingPresence* at = &match->players[i].batting.presence;
        const bool in_play = at->state == PLAYER_STATE_AT_BAT || at->state == PLAYER_STATE_ON_BASE ||
                             at->state == PLAYER_STATE_LEADING || at->state == PLAYER_STATE_RUNNING;
        if (in_play && at->base_id >= BASE_HOME && at->base_id <= BASE_THIRD) {
            runners[count++] = weigh_runner(match, field, i, stake);
        }
    }
    return count;
}

float worth_after_laiton(const MatchSession* match, const FieldPositions* field, BattingStake stake)
{
    RunnerAtStake runners[MOST_RUNNERS_WEIGHED];
    const int count = gather_runners(match, field, stake, runners);
    float worth = 0.0f;
    for (int i = 0; i < count; i++) {
        worth += runners[i].worth_here;
    }
    return worth;
}

RunningPlan
judge_running(const MatchSession* match, const FieldPositions* field, const BallClock* clock, BattingStake stake)
{
    RunnerAtStake runners[MOST_RUNNERS_WEIGHED];
    const int count = gather_runners(match, field, stake, runners);

    RunningPlan plan = {.worth = -INFINITY};
    unsigned best = 0;
    for (unsigned going = 0; going < (1u << count); going++) {
        if (!can_go_together(runners, count, going, stake)) continue;
        const float worth = worth_of_going(runners, count, going, clock);
        if (worth > plan.worth) {
            plan.worth = worth;
            best = going;
        }
    }
    for (int i = 0; i < count; i++) {
        plan.goes[runners[i].player] = (best >> i) & 1u;
    }
    return plan;
}
