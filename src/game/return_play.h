#ifndef RETURN_PLAY_H
#define RETURN_PLAY_H

// Dead-ball return choreography: no body ever teleports. Walks/jogs every body cleanly to its reset-recipe
// destination — back after a foul or a contest pair, across at a side change, into the dugouts at a break, out of
// them onto every half-inning a match starts, and into the winners' voittorinki at the match end.
// Engine-owned and deterministic so every peer sees the same bodies, and skipping with
// INTENT_SKIP_RETURN reaches the exact same post-reset World.

#include "field.h"
#include "rules_state.h"
#include "world.h"

// Start a dead-ball return if the referee has entered a DETECTED state and none is active yet.
void return_play_begin_if_needed(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules
);

// Walk both teams from their opening formation to the reset recipe's posts, reusing its kaari spots when the
// recipe runs again at arrival. Walking and skipping reach the same World.
void return_play_begin_entrance(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules, EntranceFormation formation
);

// Advance an active dead-ball return by one 50 Hz tick (hold beat, loose-ball rollout, body walk/jog).
void return_play_step(MatchSession* match, const FieldPositions* field_positions);

#endif /* RETURN_PLAY_H */
