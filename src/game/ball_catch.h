#ifndef BALL_CATCH_H
#define BALL_CATCH_H

#include "world.h"

// A fielder reaches this far around the middle of a 1.80 m body: an arm and a lunging step. A choice, found together
// with the reaction below: the two of them set how often a hit gets through (tools/balance).
#define CATCH_DISTANCE 1.80f
#define CATCH_CENTER_HEIGHT 0.95f
// The highest a ball can be and still be taken by a fielder standing under it.
#define CATCH_TOP_HEIGHT (CATCH_CENTER_HEIGHT + CATCH_DISTANCE)

// How long every fielder needs to see where a hit is going (0.4 s): a person reacts in a good 0.2 s and needs about as
// long again to read the ball. Until then nobody runs after it and nobody catches it.
#define FIELDERS_REACTION_TICKS 20

// If a fielder is within reach of the loose ball and may take it, he catches it; catch_made is raised here.
void check_if_ball_can_be_caught(MatchSession* match);

#endif /* BALL_CATCH_H */
