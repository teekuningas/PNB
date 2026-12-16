#ifndef RETURN_PLAY_H
#define RETURN_PLAY_H

// Dead-ball return choreography: walks/jogs every body cleanly to its reset-recipe destination
// between DETECTED and RESETTING (fouls, contest next-pair, side-change crossings, and period breaks).
// Engine-owned and deterministic so every peer sees the same bodies, and skipping with
// INTENT_SKIP_RETURN reaches the exact same post-reset World.

#include "field.h"
#include "rules_state.h"
#include "world.h"

// Start a dead-ball return if the referee has entered a DETECTED state and none is active yet.
void return_play_begin_if_needed(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules
);

// Walk both teams out of their dugouts onto the half-inning the reset recipe has just built: every body starts at
// its own dugout spot, heads for where the recipe placed it, and the recipe runs again when the walk ends, reusing
// the kaari spots it rolled, so a walked and a skipped entrance reach the same World.
void return_play_begin_entrance(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules
);

// Advance an active dead-ball return by one 50 Hz tick (hold beat, loose-ball rollout, body walk/jog).
void return_play_step(MatchSession* match, const FieldPositions* field_positions);

#endif /* RETURN_PLAY_H */
