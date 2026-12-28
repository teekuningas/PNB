/*
    ball_flight.c — the ball's own motion, part of SIMULATE.

    A loose ball flies by the one law in physics/ball_physics.c, and what it met on the way becomes this tick's
    events. A held ball is carried by its holder. And every actualizer that launches the ball (a pitch, a hit, a
    throw, a drop) does it through its typed launch helper here, setting the complete flight state in one place.
*/

#include "ball_flight.h"
#include "field.h"
#include "world.h"
#include "fielder_behaviours.h"
#include "ball_physics.h"
#include "vector_math.h"
#include <stddef.h>

void update_ball_status(MatchSession* match, const ArenaGeometry* arena)
{
    BallInfo* ball = &match->ball;
    if (ball->sync_previous_location == 1) {
        vec3_set_from_vector(&ball->previous_location, &ball->location);
        ball->sync_previous_location = 0;
    }
    if (ball->moving == 0) return;
    if (ball->holder != -1) {
        vec3_set_from_vector(&ball->previous_location, &ball->location);
        vec3_add(&ball->location, &ball->velocity);
        return;
    }

    const BallTouch touch = ball_step(ball, arena, match->return_play.kind != RETURN_NONE);

    if (touch.first_ground) {
        match->events.ball_hit_ground = 1;
        // §30: only a deliberately dropped ball (tactical drop) may cancel an active
        // koppi wounding evaluation on ground contact — never a bounced throw.
        if (ball->dropped_in_flight == 1) ball->hit_ground_to_unwound = 1;
    }
    if (touch.bounced) match->events.ball_bounced_ground = 1;
    if (touch.struck_wall) match->events.ball_bounced_wall = 1;
    if (touch.cleared_boards) match->events.ball_left_arena = 1;
    if (touch.splashed) match->events.ball_splashed_lake = 1;

    // What the ball met sent it somewhere new, and a ball at rest is one nobody met on its way: whoever chases it asks
    // again where to go.
    if (ball->left_arena == 0 && (touch.bounced || touch.settled || touch.stopped || touch.struck_wall)) {
        request_chase_replan(match, CHASE_REPLAN);
    }
}

void update_ball_to_player(MatchSession* match)
{
    if (match->ball.holder != -1) {
        const PlayerInfo* holder = &match->players[match->ball.holder];
        // Keep the carried ball locked to its holder's position (except while held over the plate during
        // a pitch windup) so accelerating or turning carriers never separate from the ball in hand.
        if (match->catching_action.kind != CATCHING_ACTION_PITCHING) {
            match->ball.location.x = holder->body.location.x;
            match->ball.location.y = BALL_HEIGHT_WITH_PLAYER;
            match->ball.location.z = holder->body.location.z;
        }
        // if someone has ball and that someone is moving and ball movement needs updating, give it same v as the player
        // has
        if (holder->motion.moving == 1) {
            if (match->ball.needs_move_update == 1) {
                match->ball.moving = 1;
                match->ball.needs_move_update = 0;
                vec3_set_xyz(&(match->ball.velocity), holder->body.velocity.x, 0.0f, holder->body.velocity.z);
            }
        }
        // if someone has ball and that someone doesn't move but ball still moves, stop the ball
        else {
            if (match->ball.moving == 1) {
                match->ball.moving = 0;
                match->ball.sync_previous_location = 1;
                vec3_set_xyz(&(match->ball.velocity), 0.0f, 0.0f, 0.0f);
            }
        }
    }
}

static void set_ball_in_motion(BallInfo* ball, Vector3D velocity)
{
    ball->visible = 1;
    ball->moving = 1;
    ball->flight_has_hit_ground = 0;
    ball->on_ground = 0;
    ball->holder = -1;
    vec3_set_xyz(&(ball->velocity), velocity.x, velocity.y, velocity.z);
}

void launch_pitched_ball(BallInfo* ball, Vector3D velocity, int pitcher)
{
    set_ball_in_motion(ball, velocity);
    ball->hit_ground_to_unwound = 0;
    ball->pitch_in_flight = 1;
    ball->thrown_to = BASE_NONE;
    ball->dropped_in_flight = 0;
    ball->batted_in_flight = 0;
    ball->left_arena = 0;
    ball->released_by = pitcher;
    ball->catch_delay_ticks = 0;
}

void launch_batted_ball(BallInfo* ball, Vector3D velocity, int catch_delay_ticks)
{
    set_ball_in_motion(ball, velocity);
    ball->hit_ground_to_unwound = 0;
    ball->pitch_in_flight = 0;
    ball->thrown_to = BASE_NONE;
    ball->dropped_in_flight = 0;
    ball->batted_in_flight = 1;
    ball->left_arena = 0;
    ball->released_by = -1;
    ball->catch_delay_ticks = catch_delay_ticks;
}

void launch_thrown_ball(BallInfo* ball, Vector3D velocity, int thrower, BaseID target)
{
    set_ball_in_motion(ball, velocity);
    ball->pitch_in_flight = 0;
    ball->thrown_to = target;
    ball->dropped_in_flight = 0;
    ball->batted_in_flight = 0;
    ball->left_arena = 0;
    ball->released_by = thrower;
    ball->catch_delay_ticks = 0;
}

void launch_dropped_ball(BallInfo* ball, Vector3D velocity, int dropper)
{
    set_ball_in_motion(ball, velocity);
    ball->pitch_in_flight = 0;
    ball->thrown_to = BASE_NONE;
    ball->dropped_in_flight = 1;
    ball->batted_in_flight = 0;
    ball->left_arena = 0;
    ball->released_by = dropper;
    ball->catch_delay_ticks = 0;
}
