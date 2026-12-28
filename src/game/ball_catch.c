/*
    ball_catch.c — a fielder meets the loose ball, part of SIMULATE.

    It runs right after the ball's flight and before any fielder moves this tick, so it sees the fielders
    where the previous tick left them; asked anywhere later in the step, catches would fall on other frames.
    A catch is detected and enacted at once — possession, control, the ball's state — and the frame's
    catchMade event is born here; whether it was a koppi is the referee's question, not this file's.
*/

#include "ball_catch.h"
#include "field.h"
#include "tick_outputs.h"
#include "world.h"
#include "player_motion.h"
#include "vector_math.h"

#define PLAYER_TOO_CLOSE_TO_CATCH_LIMIT 12.0f

static int fielder_may_catch_released_ball(const MatchSession* match, int fielder_id)
{
    if (match->ball.released_by == -1 || match->ball.flight_has_hit_ground == 1) return 1;
    if (fielder_id == match->ball.released_by) return 0;
    if (match->ball.thrown_to != BASE_NONE && (fielder_id == match->fielding_posts.baseman[match->ball.thrown_to] ||
                                               fielder_id == match->fielding_posts.cover[match->ball.thrown_to])) {
        return 1;
    }
    const Vector3D p1 = match->players[fielder_id].body.location;
    const Vector3D p2 = match->players[match->ball.released_by].body.location;
    return !vec3_is_small_enough_circle_xz(p1.x - p2.x, p1.z - p2.z, PLAYER_TOO_CLOSE_TO_CATCH_LIMIT);
}

static void complete_catch(MatchSession* match, int catcher_id, int catch_begin, int catch_end)
{
    // Stop any previously controlled fielder so a held key doesn't carry them on after control passes.
    const int prev = match->catching.controlled_fielder;
    if (prev != -1 && match->players[prev].motion.moving == 1) {
        stop_movement(match->players, prev);
    }
    if (prev != -1 && match->players[prev].fielding.throw_recovery_ticks == 0) {
        record_player_activity(&match->players[prev].events, PLAYER_ACTIVITY_MOVEMENT_CANCELLED, false);
    }

    // Release every busy chaser so idling logic can walk them back to their posts.
    for (int j = catch_begin; j < catch_end; j++) {
        if (player_is_fielding(match, j) && match->players[j].fielding.busy_catching == 1) {
            match->players[j].fielding.busy_catching = 0;
            stop_movement(match->players, j);
        }
    }

    stop_movement(match->players, catcher_id);
    record_player_activity(&match->players[catcher_id].events, PLAYER_ACTIVITY_BALL_CAUGHT, false);
    match->events.catch_made = 1;

    match->ball.thrown_to = BASE_NONE;
    match->ball.dropped_in_flight = 0;
    match->ball.batted_in_flight = 0;
    match->ball.left_arena = 0;
    match->ball.reaction_ticks = 0;
    match->catching.controlled_fielder = catcher_id;
    match->ball.holder = catcher_id;

    match->players[catcher_id].motion.running = 1;
    match->ball.visible = 0;
    match->ball.moving = 0;
    match->ball.on_ground = 0;
    match->ball.flight_has_hit_ground = 0;
    vec3_set_from_vector(&(match->ball.location), &(match->players[catcher_id].body.location));
    match->ball.location.y = BALL_HEIGHT_WITH_PLAYER;
}

void check_if_ball_can_be_caught(MatchSession* match)
{
    if (match->ball.holder != -1 || match->ball.pitch_in_flight || match->ball.left_arena ||
        match->chase_replan != CHASE_REPLAN_NONE || match->ball.reaction_ticks != 0) {
        return;
    }

    const int catch_team = (match->batting_team + 1) % 2;
    const int catch_begin = team_player_begin(catch_team);
    const int catch_end = team_player_end(catch_team);
    for (int i = catch_begin; i < catch_end; i++) {
        if (!player_is_fielding(match, i)) continue;
        if (i == match->ball.released_by && match->ball.flight_has_hit_ground != 1) continue;

        const Vector3D distance = {
            match->players[i].body.location.x - match->ball.location.x,
            CATCH_CENTER_HEIGHT - match->ball.location.y,
            match->players[i].body.location.z - match->ball.location.z,
        };
        if (!vec3_is_small_enough_sphere(&distance, CATCH_DISTANCE)) continue;
        if (!fielder_may_catch_released_ball(match, i)) continue;

        complete_catch(match, i, catch_begin, catch_end);
        break;
    }
}
