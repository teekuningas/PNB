/*
    simulate.c — SIMULATE, stage 4 of the tick: the order of the physical step.

    The order is the behaviour. Detection is not a stage of its own after the motion, because it is not
    after it: the catch is asked between the ball's step and the fielders', against the fielders where
    the previous tick left them; the ground is met inside the ball's step, an arrival inside the body's.
    Moving any of them would change which frame a catch, a bounce or an arrival happens on.
*/

#include "simulate.h"
#include "field.h"
#include "world.h"
#include "ball_flight.h"
#include "ball_catch.h"
#include "fielder_behaviours.h"
#include "body_step.h"
#include "return_play.h"
#include "actions/throwing_system.h"

void simulate(MatchSession* match, const FieldPositions* field_positions)
{
    if (match->return_play.kind != RETURN_NONE) {
        return_play_step(match, field_positions);
        return;
    }

    update_ball_status(match, &field_positions->arena); // the loose ball flies one step, meets the arena and ground
    check_if_ball_can_be_caught(match); // a fielder meets the ball
    check_if_near_home_location(match);
    basemen_replacements(match);
    move_idling_players_to_home_location(match);
    rank_players_and_move_them(match, &field_positions->arena); // its ranked lists are also what control changes walk
    player_location_orientation_and_targets(match, field_positions); // every body steps; arrivals happen
    base_runner_movements_on_base_arrivals(match); // answered the frame they happen
    update_ball_to_player(match); // the held ball follows its holder's new step
    for (int i = 0; i < PLAYERS_IN_TEAM * 2 + JOKER_COUNT; i++) {
        advance_throw_recovery(&match->players[i].fielding);
    }
    advance_ball_catch_delay(&match->ball);
}
