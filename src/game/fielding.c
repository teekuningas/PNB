/*
    fielding.c — the catching team's instinct, part of SIMULATE.

    A job for every man, worked out from the world each tick:
      - a throw is for the man who will be on its base before it
      - any other loose ball, hit or thrown, is for whoever can catch it soonest, whatever his post
      - a base its own man is away from is for the nearest man with nothing else to do
      - whoever has the ball stands and waits for a word; the lukkari, on his own base, steps up to the plate
      - everyone else goes to his post
    These are the team's behaviours, never "AI": the same under a person, a computer, or nobody at all.
*/

#include "fielding.h"
#include <math.h>
#include "actions/pitching_system.h" // pitch_is_being_delivered
#include "ball_catch.h"
#include "ball_physics.h"
#include "field_layout.h"
#include "player_motion.h"
#include "vector_math.h"

// Near enough to pass the ball from hand to hand.
#define HAND_OVER_METRES 1.8f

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

static const Vector3D* base_post(const MatchSession* match, BaseID base)
{
    return &match->players[match->fielding_posts.baseman[base]].body.home_location;
}

bool fielder_guards_base(const MatchSession* match, const FieldPositions* field, int fielder, BaseID base)
{
    const Vector3D* where = &match->players[fielder].body.location;
    return base_touched(field, base, where->x, where->z);
}

static bool has_a_base(const MatchSession* match, int fielder)
{
    for (int base = BASE_HOME; base < BASE_COUNT; base++) {
        if (match->fielding_posts.baseman[base] == fielder) return true;
    }
    return false;
}

BaseArrival soonest_to_base(const MatchSession* match, BaseID base, int thrower)
{
    BaseArrival soonest = {.fielder = -1, .ticks = INFINITY};
    const int begin = team_player_begin((match->batting_team + 1) % 2);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (i == thrower || !player_is_fielding(match, i)) continue;
        if (has_a_base(match, i) && match->fielding_posts.baseman[base] != i) continue;
        const PlayerInfo* player = &match->players[i];
        const float way = vec3_distance_xz(&player->body.location, base_post(match, base)) - CATCH_DISTANCE;
        const float ticks = (float)player->fielding.throw_recovery_ticks + fmaxf(way, 0.0f) / player_run_speed(player);
        if (ticks < soonest.ticks) soonest = (BaseArrival){.fielder = i, .ticks = ticks};
    }
    return soonest;
}

BaseArrival throw_receiver(const MatchSession* match)
{
    const BallInfo* ball = &match->ball;
    const BaseArrival nobody = {.fielder = -1};
    if (ball->holder != -1 || ball->thrown_to == BASE_NONE || ball->flight_has_hit_ground) return nobody;
    const BaseArrival man = soonest_to_base(match, ball->thrown_to, ball->released_by);
    const float ball_ticks = ball_ticks_to_cover(
        vec3_distance_xz(&ball->location, base_post(match, ball->thrown_to)), hypotf(ball->velocity.x, ball->velocity.z)
    );
    return (man.ticks <= ball_ticks) ? (BaseArrival){.fielder = man.fielder, .ticks = ball_ticks} : nobody;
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
            .speed = player_run_speed(player),
            .delay = (recovering > match->ball.reaction_ticks) ? recovering : match->ball.reaction_ticks,
            .eligible = player_is_fielding(match, begin + s),
        };
    }
    const CatchReach reach = {.height = CATCH_CENTER_HEIGHT, .radius = CATCH_DISTANCE};
    ball_race_find_meetings(match->ball, arena, reach, FENCE_OFFSET, bodies, ROSTER_SIZE, meetings);
}

// The free man for whom `ticks` is least, by roster slot, or -1; the men who have a base of their own only if asked.
static int
soonest_free(const MatchSession* match, const FieldingPlan* plan, const float ticks[ROSTER_SIZE], bool base_men_too)
{
    const int begin = team_player_begin((match->batting_team + 1) % 2);
    int soonest = -1;
    for (int s = 0; s < ROSTER_SIZE; s++) {
        if (!player_is_fielding(match, begin + s) || plan->of[s].job != JOB_NONE) continue;
        if (!base_men_too && has_a_base(match, begin + s)) continue;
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
    const int first = soonest_free(match, plan, ticks, true);
    if (first == -1) return;
    plan->whose_ball = begin + first;
    plan->of[first] = (FielderTask){JOB_BALL, meetings[first].point};
}

// Whether a base is without its own man. One who is going to the ball or to his base counts as being there already;
// anybody else, a man under orders too, holds his base for as long as he stands on it.
static bool
base_is_left_empty(const MatchSession* match, const FieldPositions* field, const FieldingPlan* plan, BaseID base)
{
    const int man = match->fielding_posts.baseman[base];
    const FielderTask* task = &plan->of[player_slot(man)];
    const bool as_good_as_there = task->job == JOB_BALL || task->job == JOB_BASE;
    const Vector3D* where = as_good_as_there ? &task->spot : &match->players[man].body.location;
    return !base_touched(field, base, where->x, where->z);
}

static void cover_bases(const MatchSession* match, const FieldPositions* field, FieldingPlan* plan)
{
    const int begin = team_player_begin((match->batting_team + 1) % 2);
    for (int base = BASE_HOME; base < BASE_COUNT; base++) {
        if (!base_is_left_empty(match, field, plan, (BaseID)base)) continue;
        const Vector3D* post = base_post(match, (BaseID)base);
        float ticks[ROSTER_SIZE];
        for (int s = 0; s < ROSTER_SIZE; s++) {
            const PlayerInfo* player = &match->players[begin + s];
            ticks[s] = vec3_distance_xz(&player->body.location, post) / player_run_speed(player);
        }
        const int cover = soonest_free(match, plan, ticks, false);
        if (cover != -1) plan->of[cover] = (FielderTask){JOB_BASE, *post};
    }
}

// Where the man with the ball belongs until he is told otherwise: where he stands. Only the lukkari has a place to go,
// and only on home base: his own pitch made him step aside from the plate, and he steps back to it.
static Vector3D holders_place(const MatchSession* match, const FieldPositions* field)
{
    const int holder = match->ball.holder;
    const PlayerBody* body = &match->players[holder].body;
    const bool is_lukkari = holder == match->fielding_posts.baseman[BASE_HOME];
    if (is_lukkari && fielder_guards_base(match, field, holder, BASE_HOME)) return body->home_location;
    return body->location;
}

static FieldingPlan make_plan(const MatchSession* match, const FieldPositions* field, FielderOrder order)
{
    FieldingPlan plan = {.whose_ball = -1};
    const int holder = match->ball.holder;
    if (order.fielder != -1) plan.of[player_slot(order.fielder)] = (FielderTask){JOB_ORDERED, order.point};
    if (holder != -1 && holder != order.fielder) {
        plan.of[player_slot(holder)] = (FielderTask){JOB_BALL, holders_place(match, field)};
    }
    const BallInfo* ball = &match->ball;
    const int receiver = throw_receiver(match).fielder;
    if (receiver != -1) {
        plan.whose_ball = receiver;
        FielderTask* task = &plan.of[player_slot(receiver)];
        if (task->job == JOB_NONE) *task = (FielderTask){JOB_BASE, *base_post(match, ball->thrown_to)};
    } else if (holder == -1 && !ball->pitch_in_flight && !ball->left_arena) {
        send_after_ball(match, &field->arena, &plan);
    }
    cover_bases(match, field, &plan);

    const int begin = team_player_begin((match->batting_team + 1) % 2);
    for (int s = 0; s < ROSTER_SIZE; s++) {
        if (plan.of[s].job != JOB_NONE || !player_is_fielding(match, begin + s)) continue;
        plan.of[s] = (FielderTask){JOB_POST, match->players[begin + s].body.home_location};
    }
    return plan;
}

// Set one man on his way. In the open field near enough to his place will do for a man who stands; on a base it will
// not, because throws come to the base and not to him.
static void follow_task(MatchSession* match, int player, const FielderTask* task)
{
    const bool moving = match->players[player].motion.moving != 0;
    const bool in_the_open = task->job == JOB_POST && !has_a_base(match, player);
    const float slack = (in_the_open && !moving) ? DISTANCE_FROM_HOME_LOCATION_THRESHOLD : TARGET_ACHIEVED_THRESHOLD;
    if (near_point(match, player, &task->spot, slack)) {
        if (moving) stop_movement(match->players, player);
    } else if (in_the_open) {
        // A base may be needed at any moment; a place in the field can wait.
        move_to_target(match->players, player, &task->spot);
    } else {
        run_to_target(match->players, player, &task->spot);
    }
}

// Whoever has brought the ball to the lukkari's side puts it in his hand.
static void hand_ball_to_lukkari(MatchSession* match)
{
    const int lukkari = match->fielding_posts.baseman[BASE_HOME];
    const int holder = match->ball.holder;
    if (holder == -1 || holder == lukkari || match->catching_action.kind != CATCHING_ACTION_NONE) return;
    if (!fielder_at_post(match, lukkari)) return;
    if (!near_point(match, lukkari, &match->players[holder].body.location, HAND_OVER_METRES)) return;
    record_player_activity(&match->players[holder].events, PLAYER_ACTIVITY_MOVEMENT_CANCELLED, false);
    record_player_activity(&match->players[lukkari].events, PLAYER_ACTIVITY_BALL_CAUGHT, false);
    match->ball.holder = lukkari;
    match->catching.controlled_fielder = lukkari;
}

void move_fielders(MatchSession* match, const FieldPositions* field, FielderOrder order)
{
    // While a pitch is on, everybody watches it: who was walking walks on, and nobody else stirs.
    if (pitch_is_being_delivered(match)) return;
    hand_ball_to_lukkari(match);

    const FieldingPlan plan = make_plan(match, field, order);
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
