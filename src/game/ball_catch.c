/*
    ball_catch.c — a fielder meets the loose ball, part of SIMULATE.

    It runs right after the ball's flight and before any fielder moves this tick, so it sees the fielders
    where the previous tick left them; asked anywhere later in the step, catches would fall on other frames.
    A catch is detected and enacted at once — possession, control, the ball's state — and the frame's
    catchMade event is born here; whether it was a koppi is the referee's question, not this file's.
*/

#include "ball_catch.h"
#include <stdbool.h>
#include "field.h"
#include "tick_outputs.h"
#include "world.h"
#include "fielding.h"
#include "player_motion.h"
#include "vector_math.h"

// A throw to a base goes past teammates on the way while someone will guard that base in time; when nobody will,
// fielding treats it as a loose ball and an off-base fielder may take it in the air once clear of the thrower.
#define THROW_CLEARS_METRES 12.0f

static bool may_catch_released_ball(const MatchSession* match, const FieldPositions* field, int fielder)
{
    const BallInfo* ball = &match->ball;
    if (ball->released_by == -1 || ball->flight_has_hit_ground == 1) return true;
    if (fielder == ball->released_by) return false;
    if (ball->thrown_to != BASE_NONE) {
        if (fielder_guards_base(match, field, fielder, ball->thrown_to)) return true;
        if (throw_receiver(match, field).fielder != -1) return false;
    }
    return vec3_distance_xz(&match->players[fielder].body.location, &match->players[ball->released_by].body.location) >
           THROW_CLEARS_METRES;
}

static void complete_catch(MatchSession* match, int catcher)
{
    stop_movement(match->players, catcher);
    record_player_activity(&match->players[catcher].events, PLAYER_ACTIVITY_BALL_CAUGHT, false);
    match->events.catch_made = 1;
    match->catching.controlled_fielder = catcher;

    BallInfo* ball = &match->ball;
    ball->holder = catcher;
    ball->visible = 0;
    ball->moving = 0;
    ball->on_ground = 0;
    ball->flight_has_hit_ground = 0;
    ball->thrown_to = BASE_NONE;
    ball->dropped_in_flight = 0;
    ball->batted_in_flight = 0;
    ball->left_arena = 0;
    ball->reaction_ticks = 0;
    ball->flight_ticks = 0;
    ball->location = match->players[catcher].body.location;
    ball->location.y = BALL_HEIGHT_WITH_PLAYER;
}

void check_if_ball_can_be_caught(MatchSession* match, const FieldPositions* field, bool leave_ball)
{
    const BallInfo* ball = &match->ball;
    if (ball->holder != -1 || ball->pitch_in_flight || ball->left_arena || ball->reaction_ticks != 0) return;
    // "Leave it!" suppresses catching an unbounced batted fly ball — including the exact tick it first touches the
    // ground, so the referee judges foul vs fair at the true landing point before any fielder scoops a fair bounce.
    if (leave_ball && ball->batted_in_flight && (!ball->flight_has_hit_ground || match->events.ball_hit_ground)) {
        return;
    }

    const int begin = team_player_begin((match->batting_team + 1) % 2);
    int nearest = -1;
    float nearest_sq = CATCH_DISTANCE * CATCH_DISTANCE;
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (!player_is_fielding(match, i) || !may_catch_released_ball(match, field, i)) continue;
        const Vector3D* body = &match->players[i].body.location;
        const float dx = body->x - ball->location.x;
        const float dy = CATCH_CENTER_HEIGHT - ball->location.y;
        const float dz = body->z - ball->location.z;
        const float distance_sq = dx * dx + dy * dy + dz * dz;
        if (distance_sq > nearest_sq) continue;
        nearest = i;
        nearest_sq = distance_sq;
    }
    if (nearest != -1) complete_catch(match, nearest);
}
