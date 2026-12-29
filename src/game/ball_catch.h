#ifndef BALL_CATCH_H
#define BALL_CATCH_H

#include "field.h"
#include "world.h"

// A fielder reaches this far around the middle of a 1.80 m body: an arm and a lunging step. A choice, found together
// with the reaction below: the two of them set how often a hit gets through (tools/balance).
#define CATCH_DISTANCE 1.80f
#define CATCH_CENTER_HEIGHT 0.95f
// Half a second, for every fielder and every base runner, to see where a hit is going and to get under way: a person
// reacts in a good 0.2 s, reads the ball, and is not at full speed at once. Until then nobody runs and nobody catches.
#define FIELDERS_REACTION_TICKS 25

// If a fielder is within reach of the loose ball and may take it, he catches it; catch_made is raised here.
void check_if_ball_can_be_caught(MatchSession* match, const FieldPositions* field);

#endif /* BALL_CATCH_H */
