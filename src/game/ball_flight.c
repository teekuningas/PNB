/*
    ball_flight.c — the ball's own motion, part of SIMULATE.

    A loose ball flies by the one law in physics/ball_physics.c, and what it met on the way becomes this tick's
    events. A held ball is carried by its holder. And every actualizer that launches the ball (a pitch, a hit, a
    throw, a drop) does it through its typed launch helper here, setting the complete flight state in one place.
*/

#include "ball_flight.h"
#include "field.h"
#include "world.h"
#include "ball_physics.h"
#include "vector_math.h"
#include <stddef.h>

void update_ball_status(MatchSession* match, const ArenaGeometry* arena)
{
    BallInfo* ball = &match->ball;
    if (ball->holder != -1 || ball->moving == 0) return;

    const BallTouch touch = ball_step(ball, arena, match->return_play.kind != RETURN_NONE);
    ball->flight_ticks++;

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
}

void update_ball_to_player(MatchSession* match)
{
    BallInfo* ball = &match->ball;
    // A pitcher winding up holds it out over the plate, where his windup put it.
    if (ball->holder == -1 || match->catching_action.kind == CATCHING_ACTION_PITCHING) return;
    const PlayerInfo* holder = &match->players[ball->holder];
    ball->location = (Vector3D){holder->body.location.x, BALL_HEIGHT_WITH_PLAYER, holder->body.location.z};
    ball->moving = holder->motion.moving;
    ball->velocity = holder->motion.moving ? (Vector3D){holder->body.velocity.x, 0.0f, holder->body.velocity.z}
                                           : (Vector3D){0.0f, 0.0f, 0.0f};
}

static void set_ball_in_motion(BallInfo* ball, Vector3D velocity)
{
    ball->visible = 1;
    ball->moving = 1;
    ball->flight_has_hit_ground = 0;
    ball->on_ground = 0;
    ball->holder = -1;
    ball->flight_ticks = 0;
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
    ball->reaction_ticks = 0;
}

void launch_batted_ball(BallInfo* ball, Vector3D velocity, int reaction_ticks)
{
    set_ball_in_motion(ball, velocity);
    ball->hit_ground_to_unwound = 0;
    ball->pitch_in_flight = 0;
    ball->thrown_to = BASE_NONE;
    ball->dropped_in_flight = 0;
    ball->batted_in_flight = 1;
    ball->left_arena = 0;
    ball->released_by = -1;
    ball->reaction_ticks = reaction_ticks;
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
    ball->reaction_ticks = 0;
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
    ball->reaction_ticks = 0;
}
