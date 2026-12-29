#ifndef BALL_CATCH_H
#define BALL_CATCH_H

#include "field.h"
#include "world.h"

// A fielder reaches this far around the middle of a 1.80 m body: an arm and a lunging step. It is what a person can do
// and never a dial for the runs: at 2.30 m the men took their own side's throws out of the air on the way to a base.
#define CATCH_DISTANCE 1.80f
#define CATCH_CENTER_HEIGHT 0.95f
// A fifth of a second, a person's reaction, before anybody sets off after a hit or catches it. He reads the rest of the
// flight on the run.
#define FIELDERS_REACTION_TICKS 10

// If a fielder is within reach of the loose ball and may take it, he catches it; catch_made is raised here.
void check_if_ball_can_be_caught(MatchSession* match, const FieldPositions* field);

#endif /* BALL_CATCH_H */
