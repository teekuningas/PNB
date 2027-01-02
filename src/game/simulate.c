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
#include "fielding.h"
#include "runner_paths.h"
#include "body_step.h"
#include "return_play.h"
#include "actions/throwing_system.h"

void simulate(
    MatchSession* match, const FieldPositions* field_positions, FielderOrder order, bool leave_ball,
    bool needs_field_base
)
{
    if (match->return_play.kind != RETURN_NONE) {
        return_play_step(match, field_positions);
        return;
    }

    update_ball_status(match, &field_positions->arena); // the loose ball flies one step, meets the arena and ground
    check_if_ball_can_be_caught(match, field_positions, leave_ball); // a fielder meets the ball
    move_fielders(match, field_positions, order, leave_ball, needs_field_base); // fielders set off to their tasks
    update_runner_instinct(match, field_positions); // runners' standing-lead return and ball-left-home retreat instinct
    player_location_orientation_and_targets(match, field_positions); // every body steps; arrivals happen
    base_runner_movements_on_base_arrivals(match); // answered the frame they happen
    update_ball_to_player(match); // the held ball follows its holder's new step
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        advance_throw_recovery(&match->players[i].fielding);
    }
}
