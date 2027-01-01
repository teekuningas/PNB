/*
    fielding.c — the catching team's instinct, part of SIMULATE.

    A job for every man, worked out from the world each tick:
      - a throw is for the man who will be on its base before it
      - any other loose ball, hit or thrown, is for whoever can catch it soonest, whatever his post
      - while play rests at home or a pitch is in flight, everybody holds his formation post
      - once a batted ball is live (or a throw/run is underway), nobody owns a base: every open base goes to
        whoever is there soonest
      - whoever has the ball stands and waits for a word; the lukkari, on his own base, steps up to the plate
      - everyone else goes to his formation post
    These are the team's behaviours, never "AI": the same under a person, a computer, or nobody at all.
*/

#include "fielding.h"
#include <math.h>
#include "actions/pitching_system.h" // pitch_is_being_delivered
#include "ball_catch.h"
#include "ball_physics.h"
#include "field_layout.h"
#include "formations.h"
#include "player_motion.h"
#include "running.h"
#include "vector_math.h"

// Near enough to pass the ball from hand to hand.
#define HAND_OVER_METRES 1.8f
// A fielder farther than this from his formation post runs into place; nearer, he walks calmly onto it.
#define POST_RUN_THRESHOLD 8.0f

typedef enum { JOB_NONE = 0, JOB_ORDERED, JOB_BALL, JOB_BASE, JOB_POST } FielderJob;

typedef struct {
    FielderJob job;
    Vector3D spot;
} FielderTask;

typedef struct {
    FielderTask of[ROSTER_SIZE]; // by roster slot
    int whose_ball; // the player the ball in the air or on the ground is for, -1 when it is in a hand
} FieldingPlan;

static bool near_point(const MatchSession* match, int player, const Vector3D* point, float radius)
{
    return vec3_distance_xz(&match->players[player].body.location, point) <= radius;
}

bool fielder_at_post(const MatchSession* match, int fielder)
{
    return near_point(
        match, fielder, &match->players[fielder].body.home_location, DISTANCE_FROM_HOME_LOCATION_THRESHOLD
    );
}

bool fielder_in_formation(const MatchSession* match, const FieldPositions* field, int fielder)
{
    const Vector3D spot = fielder_formation_spot(match, field, fielder);
    return near_point(match, fielder, &spot, DISTANCE_FROM_HOME_LOCATION_THRESHOLD);
}

bool fielder_guards_base(const MatchSession* match, const FieldPositions* field, int fielder, BaseID base)
{
    const Vector3D* where = &match->players[fielder].body.location;
    return base_touched(field, base, where->x, where->z);
}

// How many ticks `player` needs before he both touches `base` (§15) and can catch a ball thrown to its guard point.
static float ticks_to_guard_base(const PlayerInfo* player, const FieldPositions* field, BaseID base)
{
    const Vector3D guard = field_base_guard_point(field, base);
    const Vector3D from = player->body.location;
    const float to_edge = metres_to_base(field, base, from, guard);
    const float to_reach = vec3_distance_xz(&from, &guard) - CATCH_DISTANCE;
    const float metres = fmaxf(to_edge, to_reach);
    const float speed =
        running_speed_toward(player->body.velocity.x, player->body.velocity.z, guard.x - from.x, guard.z - from.z);
    return (float)player->fielding.throw_recovery_ticks + running_ticks(speed, player_run_speed(player), metres);
}

BaseArrival soonest_to_base(const MatchSession* match, const FieldPositions* field, BaseID base, int thrower)
{
    BaseArrival soonest = {.fielder = -1, .ticks = INFINITY};
    const int begin = team_player_begin((match->batting_team + 1) % 2);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (i == thrower || !player_is_fielding(match, i)) continue;
        const float ticks = ticks_to_guard_base(&match->players[i], field, base);
        if (ticks < soonest.ticks) soonest = (BaseArrival){.fielder = i, .ticks = ticks};
    }
    return soonest;
}

BaseArrival throw_receiver(const MatchSession* match, const FieldPositions* field)
{
    const BallInfo* ball = &match->ball;
    const BaseArrival nobody = {.fielder = -1};
    if (ball->holder != -1 || ball->thrown_to == BASE_NONE || ball->flight_has_hit_ground) return nobody;
    const BaseArrival man = soonest_to_base(match, field, ball->thrown_to, ball->released_by);
    if (man.fielder == -1) return nobody;

    // Simulate the throw's flight alongside the soonest baseman's run to his guard point: he takes the throw if there
    // is a tick where he is touching the base (§15) and the ball is within catch reach — checking the whole catch
    // window across the base rather than only the ball's first entry tick.
    const PlayerInfo* player = &match->players[man.fielder];
    const Vector3D from = player->body.location;
    const Vector3D guard = field_base_guard_point(field, ball->thrown_to);
    const float dx_g = guard.x - from.x;
    const float dz_g = guard.z - from.z;
    const float dist = hypotf(dx_g, dz_g);
    const float speed_toward = running_speed_toward(player->body.velocity.x, player->body.velocity.z, dx_g, dz_g);
    const float top_speed = player_run_speed(player);
    const int delay = player->fielding.throw_recovery_ticks;
    const float r_sq = CATCH_DISTANCE * CATCH_DISTANCE;

    BallInfo probe = *ball;
    for (int tick = 0; tick <= 300; tick++) {
        float px = guard.x;
        float pz = guard.z;
        if (dist > EPSILON) {
            const float move_ticks = (tick > delay) ? (float)(tick - delay) : 0.0f;
            const float covered = running_metres(speed_toward, top_speed, move_ticks);
            const float frac = (covered < dist) ? (covered / dist) : 1.0f;
            px = from.x + frac * dx_g;
            pz = from.z + frac * dz_g;
        }
        if (base_touched(field, ball->thrown_to, px, pz)) {
            const float bx = probe.location.x - px;
            const float by = probe.location.y - CATCH_CENTER_HEIGHT;
            const float bz = probe.location.z - pz;
            if (bx * bx + by * by + bz * bz <= r_sq) {
                return (BaseArrival){.fielder = man.fielder, .ticks = (float)tick};
            }
        }
        if (!probe.moving) break;
        ball_step(&probe, &field->arena, false);
    }
    return nobody;
}

void fielding_meetings(const MatchSession* match, const ArenaGeometry* arena, BallMeeting meetings[ROSTER_SIZE])
{
    const int begin = team_player_begin((match->batting_team + 1) % 2);
    BallRaceBody bodies[ROSTER_SIZE];
    for (int s = 0; s < ROSTER_SIZE; s++) {
        const PlayerInfo* player = &match->players[begin + s];
        const int recovering = player->fielding.throw_recovery_ticks;
        bodies[s] = (BallRaceBody){
            .location = player->body.location,
            .velocity = player->body.velocity,
            .top_speed = player_run_speed(player),
            .delay = (recovering > match->ball.reaction_ticks) ? recovering : match->ball.reaction_ticks,
            .eligible = player_is_fielding(match, begin + s),
        };
    }
    const CatchReach reach = {.height = CATCH_CENTER_HEIGHT, .radius = CATCH_DISTANCE};
    ball_race_find_meetings(match->ball, arena, reach, FENCE_OFFSET, bodies, ROSTER_SIZE, meetings);
}

// The free active fielder for whom `ticks` is least, by roster slot, or -1.
static int soonest_free(const MatchSession* match, const FieldingPlan* plan, const float ticks[ROSTER_SIZE])
{
    const int begin = team_player_begin((match->batting_team + 1) % 2);
    int soonest = -1;
    for (int s = 0; s < ROSTER_SIZE; s++) {
        if (!player_is_fielding(match, begin + s) || plan->of[s].job != JOB_NONE) continue;
        if (soonest == -1 || ticks[s] < ticks[soonest]) soonest = s;
    }
    return soonest;
}

static void send_after_ball(const MatchSession* match, const ArenaGeometry* arena, FieldingPlan* plan)
{
    BallMeeting meetings[ROSTER_SIZE];
    float ticks[ROSTER_SIZE];
    fielding_meetings(match, arena, meetings);
    for (int s = 0; s < ROSTER_SIZE; s++) {
        ticks[s] = meetings[s].ticks;
    }

    const int begin = team_player_begin((match->batting_team + 1) % 2);
    const int first = soonest_free(match, plan, ticks);
    if (first == -1) return;
    plan->whose_ball = begin + first;
    plan->of[first] = (FielderTask){JOB_BALL, meetings[first].point};
}

static bool any_runner_is_running(const MatchSession* match)
{
    const int begin = team_player_begin(match->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        const PlayerUnitState state = match->players[i].batting.presence.state;
        if (state == PLAYER_STATE_RUNNING || state == PLAYER_STATE_ADVANCING_FREELY) return true;
    }
    return false;
}

// Men hold their formation posts while play rests at home or a pitch is on; once a ball is batted or loose in play,
// or §24 pitch rights still need a field-base visit, every open base goes to whoever gets there soonest so receivers
// are on the bases when the throw comes.
static bool play_needs_base_cover(const MatchSession* match, const FieldPositions* field, bool needs_field_base)
{
    const BallInfo* ball = &match->ball;
    if (ball->pitch_in_flight) return false;
    if (ball->holder == -1) {
        // The pallopoika toss at reset is for the lukkari alone; any batted or loose ball is live play.
        return !(ball->thrown_to == BASE_HOME && ball->released_by == -1);
    }
    if (needs_field_base) return true;
    if (match->catching_action.kind == CATCHING_ACTION_THROWING) return true;
    if (any_runner_is_running(match)) return true;
    return !fielder_guards_base(match, field, ball->holder, BASE_HOME);
}

// Whether any already-assigned fielder (ordered, fetching/holding, or covering) guards or is going to `base`.
static bool
base_is_covered(const MatchSession* match, const FieldPositions* field, const FieldingPlan* plan, BaseID base)
{
    const int begin = team_player_begin((match->batting_team + 1) % 2);
    for (int s = 0; s < ROSTER_SIZE; s++) {
        const int man = begin + s;
        if (!player_is_fielding(match, man)) continue;
        const FielderTask* task = &plan->of[s];
        if (task->job == JOB_NONE) continue;
        const bool as_good_as_there = task->job == JOB_BALL || task->job == JOB_BASE;
        const Vector3D* where = as_good_as_there ? &task->spot : &match->players[man].body.location;
        if (base_touched(field, base, where->x, where->z)) return true;
    }
    return false;
}

static void
cover_bases(const MatchSession* match, const FieldPositions* field, FieldingPlan* plan, bool needs_field_base)
{
    if (!play_needs_base_cover(match, field, needs_field_base)) return;
    const int begin = team_player_begin((match->batting_team + 1) % 2);
    for (int base = BASE_HOME; base < BASE_COUNT; base++) {
        if (base_is_covered(match, field, plan, (BaseID)base)) continue;
        const Vector3D guard = field_base_guard_point(field, (BaseID)base);
        float ticks[ROSTER_SIZE];
        for (int s = 0; s < ROSTER_SIZE; s++) {
            ticks[s] = player_ticks_to(&match->players[begin + s], &guard, 0.0f);
        }
        const int cover = soonest_free(match, plan, ticks);
        if (cover != -1) plan->of[cover] = (FielderTask){JOB_BASE, guard};
    }
}

// Where the man with the ball belongs until he is told otherwise: where he stands. Only the lukkari has a place to go,
// and only on home base: his own pitch made him step aside from the plate, and he steps back to it.
static Vector3D holders_place(const MatchSession* match, const FieldPositions* field)
{
    const int holder = match->ball.holder;
    const bool is_lukkari = holder == match->fielding_posts.baseman[BASE_HOME];
    if (is_lukkari && fielder_guards_base(match, field, holder, BASE_HOME)) return field->pitcher;
    return match->players[holder].body.location;
}

static FieldingPlan make_plan(
    const MatchSession* match, const FieldPositions* field, FielderOrder order, bool leave_ball, bool needs_field_base
)
{
    FieldingPlan plan = {.whose_ball = -1};
    const int holder = match->ball.holder;
    if (order.fielder != -1) plan.of[player_slot(order.fielder)] = (FielderTask){JOB_ORDERED, order.point};
    if (holder != -1 && holder != order.fielder) {
        plan.of[player_slot(holder)] = (FielderTask){JOB_BALL, holders_place(match, field)};
    }
    const BallInfo* ball = &match->ball;
    const bool leaving = leave_ball && ball_may_be_left(match);
    const int receiver = throw_receiver(match, field).fielder;
    if (receiver != -1) {
        plan.whose_ball = receiver;
        FielderTask* task = &plan.of[player_slot(receiver)];
        if (task->job == JOB_NONE) *task = (FielderTask){JOB_BASE, field_base_guard_point(field, ball->thrown_to)};
    } else if (holder == -1 && !ball->pitch_in_flight && !ball->left_arena && !leaving) {
        send_after_ball(match, &field->arena, &plan);
    }
    cover_bases(match, field, &plan, needs_field_base);

    const int begin = team_player_begin((match->batting_team + 1) % 2);
    for (int s = 0; s < ROSTER_SIZE; s++) {
        if (plan.of[s].job != JOB_NONE || !player_is_fielding(match, begin + s)) continue;
        // While "Leave it!" is active on an airborne hit, unassigned fielders pull up where they stand and watch the
        // ball instead of sprinting underneath it or retreating to their formation posts.
        const Vector3D spot =
            leaving ? match->players[begin + s].body.location : fielder_formation_spot(match, field, begin + s);
        plan.of[s] = (FielderTask){JOB_POST, spot};
    }
    return plan;
}

// Set one man on his way. In the open field near enough to his place will do for a man who stands; on a base or at the
// pitching plate it will not.
static void follow_task(MatchSession* match, int player, const FielderTask* task)
{
    const bool moving = match->players[player].motion.moving != 0;
    const bool in_the_open = task->job == JOB_POST && player != match->fielding_posts.baseman[BASE_HOME];
    const float slack = (in_the_open && !moving) ? DISTANCE_FROM_HOME_LOCATION_THRESHOLD : TARGET_ACHIEVED_THRESHOLD;
    if (near_point(match, player, &task->spot, slack)) {
        if (moving) stop_movement(match->players, player);
    } else if (in_the_open && !near_point(match, player, &task->spot, POST_RUN_THRESHOLD)) {
        run_to_target(match->players, player, &task->spot);
    } else if (in_the_open) {
        // Near his place in the field, he walks calmly into position.
        move_to_target(match->players, player, &task->spot);
    } else {
        run_to_target(match->players, player, &task->spot);
    }
}

// Whoever has brought the ball to the lukkari's side puts it in his hand.
static void hand_ball_to_lukkari(MatchSession* match, const FieldPositions* field)
{
    const int lukkari = match->fielding_posts.baseman[BASE_HOME];
    const int holder = match->ball.holder;
    if (holder == -1 || holder == lukkari || match->catching_action.kind != CATCHING_ACTION_NONE) return;
    if (!near_point(match, lukkari, &field->pitcher, DISTANCE_FROM_HOME_LOCATION_THRESHOLD)) return;
    if (!near_point(match, lukkari, &match->players[holder].body.location, HAND_OVER_METRES)) return;
    stop_movement(match->players, holder);
    stop_movement(match->players, lukkari);
    record_player_activity(&match->players[lukkari].events, PLAYER_ACTIVITY_BALL_CAUGHT, false);
    match->ball.holder = lukkari;
    match->catching.controlled_fielder = lukkari;
}

void move_fielders(
    MatchSession* match, const FieldPositions* field, FielderOrder order, bool leave_ball, bool needs_field_base
)
{
    // While a pitch is on, everybody watches it: who was walking walks on, and nobody else stirs.
    if (pitch_is_being_delivered(match)) return;
    hand_ball_to_lukkari(match, field);

    const FieldingPlan plan = make_plan(match, field, order, leave_ball, needs_field_base);
    if (match->catching.controlled_fielder == -1) match->catching.controlled_fielder = plan.whose_ball;

    // A new hit is first read: until the moment that takes has passed nobody sets off, and then everybody does.
    if (match->ball.reaction_ticks > 0) match->ball.reaction_ticks--;
    if (match->ball.reaction_ticks > 0) return;

    const int begin = team_player_begin((match->batting_team + 1) % 2);
    for (int s = 0; s < ROSTER_SIZE; s++) {
        const int player = begin + s;
        if (plan.of[s].job == JOB_NONE || match->players[player].fielding.throw_recovery_ticks != 0) continue;
        // A gathered throw owns the thrower's feet until the ball leaves his hand.
        if (player == match->ball.holder && match->catching_action.kind == CATCHING_ACTION_THROWING) continue;
        follow_task(match, player, &plan.of[s]);
    }
}
