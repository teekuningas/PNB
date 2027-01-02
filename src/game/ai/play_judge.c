#include "ai/play_judge.h"
#include <math.h>
#include <stddef.h>
#include "actions/throwing_system.h" // throw_target_point
#include "actions_pure/throwing_physics.h"
#include "ball_catch.h"
#include "ball_physics.h"
#include "base_control.h"
#include "base_logic.h"
#include "field_layout.h"
#include "fielding.h"
#include "player_motion.h"
#include "referee.h"
#include "runner_paths.h"
#include "running.h"
#include "vector_math.h"

// Beyond ~28 m a full-effort throw always beats a softer throw (shorter flight outweighs windup);
// inside 28 m we also weigh a quick 0.60 throw whose shorter windup can win close plays.
#define SHORT_THROW_CHECK_METRES 28.0f
#define SHORT_THROW_POWER 0.60f
// Close-race pesäkilpa margin: if no sure burn exists, challenge an actively running runner who
// beats the throw by at most this many ticks (0.24 s ≈ 2 m) instead of giving up and throwing home.
#define CLOSE_RACE_MARGIN_TICKS 12.0f

static float value_at_base(BaseID base)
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
    const Vector3D velocity = (match->ball.holder == thrower) ? player->body.velocity : (Vector3D){0};
    const float speed_toward = running_speed_toward(velocity.x, velocity.z, target.x - from.x, target.z - from.z);
    const float walk =
        from_tick + running_ticks(speed_toward, player_run_speed(player), metres_to_base(field, base, from, target));
    const float receiver_ticks = soonest_to_base(match, field, base, thrower).ticks;

    // If carrying it on foot already beats the shortest possible throw windup or any receiver's arrival,
    // no throw can win — skip flying throw trajectories.
    if (walk <= from_tick + (float)THROW_WINDUP_MIN_FRAMES || walk <= receiver_ticks) {
        return (BallToBase){
            .ticks = walk,
            .power = 1.0f,
            .on_foot = true,
            .throw_ticks = INFINITY,
            .receiver_ticks = receiver_ticks,
        };
    }

    const Vector3D release = {from.x, BALL_HEIGHT_WITH_PLAYER, from.z};
    const Vector3D hands = {target.x, BALL_HEIGHT_WITH_PLAYER, target.z};
    const Vector3D catch_center = {target.x, CATCH_CENTER_HEIGHT, target.z};
    const float dist = vec3_distance_xz(&from, &target);
    const float powers[2] = {1.0f, SHORT_THROW_POWER};
    const int count = (dist <= SHORT_THROW_CHECK_METRES) ? 2 : 1;
    BallToBase best = {.ticks = INFINITY, .power = 1.0f, .throw_ticks = INFINITY, .receiver_ticks = receiver_ticks};
    for (int i = 0; i < count; i++) {
        const float power = powers[i];
        const float windup = (float)throw_windup_total_frames(power);
        const float limit = fminf(best.throw_ticks, walk - from_tick);
        if (windup >= limit) continue;
        int cap = isfinite(limit) ? (int)ceilf(limit - windup) : 300;
        if (cap > 300) cap = 300;
        if (cap < 1) continue;
        const float speed = throw_speed(power, player->attributes.power);
        const BallInfo thrown = {
            .location = release,
            .velocity = ball_throw_velocity(release, hands, speed, THROW_ATHLETIC_LOFT),
            .moving = 1,
            .visible = 1,
            .holder = -1,
        };
        const float flight = ball_ticks_to_reach(thrown, NULL, catch_center, CATCH_DISTANCE, cap);
        const float ticks = windup + flight;
        if (ticks < best.throw_ticks) {
            best.power = power;
            best.throw_ticks = ticks;
        }
    }
    best.ticks = fmaxf(from_tick + best.throw_ticks, receiver_ticks);
    if (walk < best.ticks) {
        best.ticks = walk;
        best.on_foot = true;
    }
    return best;
}

static BallClock
clock_from(const MatchSession* match, const FieldPositions* field, int man, Vector3D at, float tick, unsigned base_mask)
{
    BallClock clock = {0};
    for (int base = BASE_HOME; base < BASE_COUNT; base++) {
        if ((base_mask & (1u << base)) == 0u) {
            clock.to[base].ticks = INFINITY;
            continue;
        }
        clock.to[base] = ball_to_base(match, field, man, at, tick, (BaseID)base);
    }
    return clock;
}

BallClock read_ball_clock_for(const MatchSession* match, const FieldPositions* field, unsigned base_mask)
{
    const BallInfo* ball = &match->ball;
    if (ball->holder != -1) {
        return clock_from(match, field, ball->holder, match->players[ball->holder].body.location, 0.0f, base_mask);
    }
    const BaseArrival receiver = throw_receiver(match, field);
    if (receiver.fielder != -1) {
        const Vector3D target = throw_target_point(field, ball->thrown_to);
        BallClock clock = clock_from(match, field, receiver.fielder, target, receiver.ticks, base_mask);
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
    BallClock clock =
        clock_from(match, field, begin + soonest, meetings[soonest].point, meetings[soonest].ticks, base_mask);
    if (ball->batted_in_flight && meetings[soonest].on_the_fly) clock.koppi_ticks = meetings[soonest].ticks;
    return clock;
}

BallClock read_ball_clock(const MatchSession* match, const FieldPositions* field)
{
    return read_ball_clock_for(match, field, (1u << BASE_COUNT) - 1u);
}

// Ticks for `runner` to touch `target_base` (§14), running toward `inside` (optionally around `via_flag`
// first, losing at the turn what he loses on the field).
static float ticks_to_touch_base(
    const PlayerInfo* runner, const FieldPositions* field, BaseID target_base, Vector3D inside, const Vector3D* via_flag
)
{
    const float top_speed = player_run_speed(runner);
    float ticks = 0.0f;
    Vector3D from = runner->body.location;
    Vector3D velocity = runner->body.velocity;

    if (via_flag != NULL) {
        const float dx = via_flag->x - from.x;
        const float dz = via_flag->z - from.z;
        const float metres = fmaxf(hypotf(dx, dz), EPSILON);
        const float speed = running_speed_toward(velocity.x, velocity.z, dx, dz);
        const float leg = running_ticks(speed, top_speed, metres);
        const float then = fminf(speed + RUN_ACCELERATION * leg, top_speed);
        velocity = (Vector3D){dx * then / metres, 0.0f, dz * then / metres};
        from = *via_flag;
        ticks += leg;
    }

    const float metres = metres_to_runner_base(field, target_base, from, inside);
    if (metres <= 0.0f) return ticks;
    const float dx = inside.x - from.x;
    const float dz = inside.z - from.z;
    const float speed = running_speed_toward(velocity.x, velocity.z, dx, dz);
    return ticks + running_ticks(speed, top_speed, metres);
}

float runner_ticks_forward(const MatchSession* match, const FieldPositions* field, int runner)
{
    const PlayerInfo* player = &match->players[runner];
    switch (player->batting.presence.base_id) {
    case BASE_HOME:
        return ticks_to_touch_base(player, field, BASE_FIRST, field->first_base_run, NULL);
    case BASE_FIRST:
        return ticks_to_touch_base(player, field, BASE_SECOND, field->second_base_run, NULL);
    case BASE_SECOND:
        return ticks_to_touch_base(player, field, BASE_THIRD, field->third_base_run, NULL);
    case BASE_THIRD:
        return ticks_to_touch_base(
            player, field, BASE_HOME, field->home_run_point,
            (player->path.waypoint == 0) ? &field->run_left_point : NULL
        );
    default:
        return 0.0f;
    }
}

float runner_ticks_back(const MatchSession* match, const FieldPositions* field, int runner)
{
    const PlayerInfo* player = &match->players[runner];
    switch (player->batting.presence.base_id) {
    case BASE_HOME: {
        const Vector3D ready = {
            field->pitch_plate.x + cosf(ZERO_BATTING_ANGLE) * BATTING_RADIUS,
            0.0f,
            field->pitch_plate.z - sinf(ZERO_BATTING_ANGLE) * BATTING_RADIUS,
        };
        return ticks_to_touch_base(player, field, BASE_HOME, ready, NULL);
    }
    case BASE_FIRST:
        return ticks_to_touch_base(player, field, BASE_FIRST, field->first_base_run, NULL);
    case BASE_SECOND:
        return ticks_to_touch_base(player, field, BASE_SECOND, field->second_base_run, NULL);
    case BASE_THIRD:
        return ticks_to_touch_base(
            player, field, BASE_THIRD, field->third_base_run,
            (player->path.waypoint != 0) ? &field->run_left_point : NULL
        );
    default:
        return 0.0f;
    }
}

static bool status_is_koppi_doomed(RefereePlayerStatus status)
{
    return status == PLAYER_STATUS_WOUND_MARKED || status == PLAYER_STATUS_WOUND_PENDING ||
           status == PLAYER_STATUS_WOUND_MARKED_DOUBLE || status == PLAYER_STATUS_WOUND_PENDING_DOUBLE;
}

// One man on the bases, as the judge weighs him.
typedef struct {
    int player;
    BaseID from;
    bool holds_base; // §20: still legally holds `from` and may stand on or retreat safely to it
    bool can_retreat; // may run back (holds `from`, or tuplahaava retreating to take a wound instead of an out)
    bool doomed; // marked/pending from a koppi (§36): arriving wounds him instead of scoring/keeping a base
    bool standing; // holds `from` and stands safely on it
    float forward; // ticks to the next base
    float back; // ticks back to `from`
    float worth_there; // reached the next base
    float worth_here; // kept the one he has
} RunnerAtStake;

static RunnerAtStake weigh_runner(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, int player, BattingStake stake
)
{
    const BattingPresence* at = &match->players[player].batting.presence;
    const RefereePlayerState* legal = &rules->referee.batting_players[player_slot(player)];
    const bool holds = runner_holds_base(legal, at->base_id);
    const bool doomed = status_is_koppi_doomed(legal->status);
    const bool at_haven = at->state == PLAYER_STATE_ON_BASE || at->state == PLAYER_STATE_AT_BAT;

    RunnerAtStake runner = {
        .player = player,
        .from = at->base_id,
        .holds_base = holds,
        .can_retreat = holds || legal->status == PLAYER_STATUS_WOUND_PENDING_DOUBLE,
        .doomed = doomed,
        .standing = holds && at_haven,
        .forward = runner_ticks_forward(match, field, player),
        .back = runner_ticks_back(match, field, player),
        .worth_there =
            doomed ? 0.0f : value_at_base((at->base_id == BASE_THIRD) ? BASE_HOME_SCORED : (BaseID)(at->base_id + 1)),
        .worth_here = doomed ? 0.0f : value_at_base(at->base_id),
    };
    if (!doomed && at->base_id == BASE_HOME) runner.worth_here = VALUE_OF_A_TRY * (float)stake.tries_left;
    if (!doomed && stake.contest) {
        runner.worth_there = (at->base_id == BASE_THIRD) ? 1.0f : 0.0f;
        runner.worth_here = (at->base_id == BASE_THIRD) ? VALUE_AT_THIRD * (float)stake.tries_left / 2.0f : 0.0f;
    }
    if (match->ball.reaction_ticks > 0 && runner.standing) runner.forward += (float)match->ball.reaction_ticks;
    return runner;
}

// Everybody who stays keeps his base, so nobody may run to it; a runner who no longer holds his base
// (§20/§36, strike 3, displacement, or normal koppi doom) has no retreat and must go on.
static bool can_go_together(const RunnerAtStake* runners, int count, unsigned going, BattingStake stake)
{
    for (int i = 0; i < count; i++) {
        const bool goes = (going >> i) & 1u;
        if (!runners[i].can_retreat && !goes) return false;
        if (runners[i].from == BASE_HOME && stake.tries_left == 0 && !goes) return false;
        if (stake.contest && stake.tries_left == 0 && !goes) return false;
        for (int j = 0; j < count && !goes; j++) {
            if (((going >> j) & 1u) && runners[j].from + 1 == (int)runners[i].from) return false;
        }
    }
    return true;
}

// More men than bases are on their way at once only when one is leaving a base another is coming to.
#define MOST_RUNNERS_WEIGHED 6

// Worth of one runner-intent combination, respecting §20(3) (ball at own base strips safety while off it),
// §33 (base-race burn at next base), §36 (koppi wounds off-base runners), and §12(1) (with two outs, a
// third out ends the half-inning immediately, wiping all runners on base and any run arriving later).
static float
worth_of_going(const RunnerAtStake* runners, int count, unsigned going, const BallClock* clock, bool two_outs)
{
    float worth = 0.0f;
    float earliest_out = INFINITY;
    float scored_ticks[MOST_RUNNERS_WEIGHED];
    int scored_count = 0;

    for (int i = 0; i < count; i++) {
        const RunnerAtStake* r = &runners[i];
        const bool goes = (going >> i) & 1u;
        const BaseID next = (r->from == BASE_THIRD) ? BASE_HOME : (BaseID)(r->from + 1);
        const float ball_next = clock->to[next].ticks;
        const float ball_from = clock->to[r->from].ticks;

        if (!goes && r->standing) {
            worth += r->worth_here;
            continue;
        }
        if (goes) {
            if (ball_next <= r->forward) {
                if (ball_next < earliest_out) earliest_out = ball_next;
            } else if (clock->koppi_ticks <= 0.0f) {
                worth += r->worth_there;
                if (!r->doomed && r->from == BASE_THIRD) scored_ticks[scored_count++] = r->forward;
            }
            continue;
        }
        // Retreating while off-base: doomed tuplahaava avoids an out by reaching `from` before ball at `next`;
        // an active runner keeps his base only if he gets back before a koppi, a burn at `next`, and a
        // §20(3) pickoff at `from`.
        if (r->doomed) {
            if (ball_next <= r->back && ball_next < ball_from) {
                if (ball_next < earliest_out) earliest_out = ball_next;
            }
            continue;
        }
        if (ball_next <= r->back) {
            if (ball_next < earliest_out) earliest_out = ball_next;
            continue;
        }
        if (clock->koppi_ticks > 0.0f && r->back >= clock->koppi_ticks) continue;
        if (ball_from <= r->back) continue;
        worth += r->worth_here;
    }

    if (two_outs && isfinite(earliest_out)) {
        float runs_before_out = 0.0f;
        for (int s = 0; s < scored_count; s++) {
            if (scored_ticks[s] < earliest_out) runs_before_out += 1.0f;
        }
        return runs_before_out;
    }
    return worth;
}

static int gather_runners(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, BattingStake stake,
    RunnerAtStake runners[MOST_RUNNERS_WEIGHED]
)
{
    int count = 0;
    const int begin = team_player_begin(match->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE && count < MOST_RUNNERS_WEIGHED; i++) {
        const BattingPresence* at = &match->players[i].batting.presence;
        const RefereePlayerState* legal = &rules->referee.batting_players[player_slot(i)];
        if (legal->status == PLAYER_STATUS_OUT || legal->status == PLAYER_STATUS_WOUNDED || legal->has_scored) continue;
        const bool in_play = at->state == PLAYER_STATE_AT_BAT || at->state == PLAYER_STATE_ON_BASE ||
                             at->state == PLAYER_STATE_LEADING || at->state == PLAYER_STATE_RUNNING;
        if (in_play && at->base_id >= BASE_HOME && at->base_id <= BASE_THIRD) {
            runners[count++] = weigh_runner(match, rules, field, i, stake);
        }
    }
    return count;
}

float worth_after_laiton(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, BattingStake stake
)
{
    // §29 / §12(1): a third-strike foul burns the batter; with two outs that ends the half-inning.
    if (!stake.contest && rules->half_inning.outs >= 2 && stake.tries_left == 0) {
        return 0.0f;
    }
    RunnerAtStake runners[MOST_RUNNERS_WEIGHED];
    const int count = gather_runners(match, rules, field, stake, runners);
    float worth = 0.0f;
    for (int i = 0; i < count; i++) {
        worth += runners[i].worth_here;
    }
    return worth;
}

RunningPlan judge_running(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const BallClock* clock,
    BattingStake stake
)
{
    RunnerAtStake runners[MOST_RUNNERS_WEIGHED];
    const int count = gather_runners(match, rules, field, stake, runners);
    const bool two_outs = !stake.contest && rules->half_inning.outs >= 2;

    RunningPlan plan = {.worth = -INFINITY};
    unsigned best = 0;
    for (unsigned going = 0; going < (1u << count); going++) {
        if (!can_go_together(runners, count, going, stake)) continue;
        const float worth = worth_of_going(runners, count, going, clock, two_outs);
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

BaseID judge_best_burn(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const BallClock* clock,
    bool allow_pickoff
)
{
    if (rules->referee.foul_state != FOUL_STATE_NONE || rules->referee.end_of_inning_state != END_INNING_STATE_NONE ||
        rules->referee.next_pair_state != HR_PAIR_STATE_NONE) {
        return BASE_NONE;
    }

    const bool two_outs = rules->scoreboard.period < 4 && rules->half_inning.outs >= 2;
    const int ball_at_base = get_ball_at_base_index(match, field);
    const int begin = team_player_begin(match->batting_team);

    // With two outs, track the earliest tick any active 3rd-base runner would cross home, so a faster
    // third out elsewhere is preferred over a late or risky throw home.
    float home_score_ticks = INFINITY;
    if (two_outs) {
        for (int i = begin; i < begin + ROSTER_SIZE; i++) {
            const BattingPresence* at = &match->players[i].batting.presence;
            const RefereePlayerState* legal = &rules->referee.batting_players[player_slot(i)];
            if (at->base_id != BASE_THIRD || at->state != PLAYER_STATE_RUNNING || !match->players[i].path.going_forward)
                continue;
            if (legal->status != PLAYER_STATUS_ACTIVE || legal->has_scored) continue;
            const float t = runner_ticks_forward(match, field, i);
            if (t < home_score_ticks) home_score_ticks = t;
        }
    }

    BaseID best = BASE_NONE;
    float best_score = 0.0f;
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        const BattingPresence* at = &match->players[i].batting.presence;
        const RefereePlayerState* legal = &rules->referee.batting_players[player_slot(i)];
        if (legal->status == PLAYER_STATUS_OUT || legal->status == PLAYER_STATUS_WOUNDED || legal->has_scored) continue;
        if (at->state == PLAYER_STATE_ADVANCING_FREELY) continue;
        if (!base_can_advance(at->base_id) && at->base_id != BASE_THIRD) continue;

        const bool holds = runner_holds_base(legal, at->base_id);
        const bool off_base = at->state == PLAYER_STATE_RUNNING || at->state == PLAYER_STATE_LEADING;
        if (!off_base && holds) continue;

        const BaseID next = (at->base_id == BASE_THIRD) ? BASE_HOME : base_get_next(at->base_id);
        const float forward = runner_ticks_forward(match, field, i);
        const float back = runner_ticks_back(match, field, i);
        const bool running_forward = at->state == PLAYER_STATE_RUNNING && match->players[i].path.going_forward;

        // How soon this runner can avoid an OUT: a runner actively running toward `next` is challenged
        // directly at `next` (`forward`); one who is merely leading or retreating — and still holds his
        // base (§20) or is tuplahaava (§36) — can step back to `from`, whereas doomed/displaced/strike-3
        // runners have no safe retreat.
        float safe_in = forward;
        if (!running_forward && (holds || legal->status == PLAYER_STATUS_WOUND_PENDING_DOUBLE)) {
            safe_in = fminf(forward, back);
        } else if (legal->status == PLAYER_STATUS_WOUND_MARKED) {
            const float mark_rem = (float)((int)WOUNDING_CATCH_THRESHOLD - rules->referee.wounding_evaluation_timer);
            if (mark_rem > 0.0f && back < mark_rem && at->state == PLAYER_STATE_RUNNING &&
                !match->players[i].path.going_forward) {
                safe_in = back;
            }
        }

        const float ball_next = clock->to[next].ticks;
        if (ball_next < safe_in) {
            float score;
            if (two_outs) {
                const bool stops_run = (at->base_id == BASE_THIRD) || (ball_next < home_score_ticks);
                score = (stops_run ? 10.0f : 2.0f) - 0.001f * ball_next;
            } else {
                score = value_at_base(base_get_next(at->base_id)) - 0.0001f * ball_next;
            }
            if (score > best_score) {
                best_score = score;
                best = next;
            }
        } else if (running_forward && ball_next <= safe_in + CLOSE_RACE_MARGIN_TICKS) {
            // Close pesäkilpa challenge: strictly below any sure burn or pickoff so sure outs always win.
            const float score = 0.05f * value_at_base(base_get_next(at->base_id)) - 0.001f * (ball_next - safe_in);
            if (score > best_score) {
                best_score = score;
                best = next;
            }
        }

        // §20(3): a runner off his own field base loses safety if the ball reaches that base before he
        // gets back. Against a leading runner relying on 0.20 s body instinct, a throw beats him when
        // post-release arrival (ticks - windup) < RUNNER_THROW_REACTION_TICKS + back — automatically
        // ignoring modest leads while attacking greedy dares. Under a §22 heittely warning,
        // require a much tighter guarantee before throwing so the AI does not hand out free walks.
        if (allow_pickoff && holds && off_base && at->base_id >= BASE_FIRST && at->base_id <= BASE_THIRD &&
            ball_at_base != (int)at->base_id) {
            const BallToBase* to_from = &clock->to[at->base_id];
            const float ball_from = to_from->ticks;
            bool beats_runner = false;
            if (to_from->on_foot) {
                beats_runner = ball_from < back;
            } else if (to_from->receiver_ticks <= to_from->throw_ticks) {
                if (rules->half_inning.delay_warned) {
                    beats_runner = ball_from < back;
                } else {
                    const float windup = (float)throw_windup_total_frames(to_from->power);
                    const float post_release = ball_from - windup;
                    const float margin = (rules->half_inning.delay_throw_count > 0) ? 8.0f : 0.0f;
                    beats_runner = post_release + margin < (float)RUNNER_THROW_REACTION_TICKS + back;
                }
            }
            if (beats_runner) {
                const float score = 0.5f * value_at_base(at->base_id) - 0.0001f * ball_from;
                if (score > best_score) {
                    best_score = score;
                    best = at->base_id;
                }
            }
        }
    }
    return best;
}
