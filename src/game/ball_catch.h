#ifndef BALL_CATCH_H
#define BALL_CATCH_H

#include <stdbool.h>
#include "field.h"
#include "world.h"

// A fielder reaches this far around the middle of a 1.80 m body: an arm and a lunging step. It is what a person can do
// and never a dial for the runs: at 2.30 m the men took their own side's throws out of the air on the way to a base.
#define CATCH_DISTANCE 1.80f
#define CATCH_CENTER_HEIGHT 0.95f
// A fifth of a second, a person's reaction, before anybody sets off after a hit or catches it. He reads the rest of the
// flight on the run.
#define FIELDERS_REACTION_TICKS 10

// Whether the loose ball is an unbounced batted fly ball that the defence may deliberately let drop ("Leave it!").
static inline int ball_may_be_left(const MatchSession* match)
{
    const BallInfo* ball = &match->ball;
    return ball->holder == -1 && ball->batted_in_flight && !ball->flight_has_hit_ground && !ball->left_arena;
}

// If a fielder is within reach of the loose ball and may take it, he catches it; catch_made is raised here.
// When `leave_ball` is true, unbounced batted flies are left alone until after their first ground contact.
void check_if_ball_can_be_caught(MatchSession* match, const FieldPositions* field, bool leave_ball);

#endif /* BALL_CATCH_H */
