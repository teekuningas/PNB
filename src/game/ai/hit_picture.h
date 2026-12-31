#ifndef HIT_PICTURE_H
#define HIT_PICTURE_H

// A hit, pictured: what would come of it if it were struck now? The batter asks it to find his best hit, and whoever
// sets the field may ask the same of the same hits. A picture is played forward with the game's own functions and
// judged by the one judge, so it knows no more than they do and no tactic is written into it.
//
// Nobody pictures many hits at once. One thought a tick: the best so far is weighed again on the field as it is now,
// and one new hit is held against it. So the load is even, a longer look sees more, and nothing goes stale.

#include "ai/ai_memory.h"
#include "ai/play_judge.h"
#include "field.h"
#include "rules_state.h"
#include "world.h"

// The moment the bat meets the ball, as far as it can be foreseen.
typedef struct {
    MatchSession world[2]; // the runners staying for the hit, and leaving with the pitch
    int choices; // 2 while they may still do either
    unsigned base_mask; // the bases a runner has a race to
    float falling; // the ball's vertical speed at the bat (m/tick, negative)
    BattingStake stake;
} SwingMoment;

// Before the pitch is let go: an ordinary one is expected.
void foresee_the_windup(
    SwingMoment* moment, const MatchSession* match, const GameRulesState* rules, const FieldPositions* field
);
// With the pitch in the air, the ball's fall is known and every runner is where he is.
void foresee_the_flight(
    SwingMoment* moment, const MatchSession* match, const GameRulesState* rules, const FieldPositions* field
);

// Any hit a bat can make.
PicturedHit draw_a_hit(unsigned int* seed);

// One thought. `fresh` (NULL: none this time) is the new hit held against the best so far.
void think_of_a_hit(
    HitIdea* best, const PicturedHit* fresh, const SwingMoment* moment, const GameRulesState* rules,
    const FieldPositions* field, float sight_scale, unsigned int* seed
);

// The hand is the same at every level: up to 2 ticks off along the arc, and a triangular 1.8 on the 52-frame bar, where
// a ball that falls fast turns the same error into more loft.
float hand_heading_error(unsigned int* seed);
float hand_vertical_ticks(unsigned int* seed);

#endif /* HIT_PICTURE_H */
