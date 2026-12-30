#ifndef AI_CONTROLLER_H
#define AI_CONTROLLER_H

#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "ai/ai_memory.h"

// The AI half of the CONTROL stage (pipeline stage 1, at the frame top — game_frame.c), the mirror of
// action_invocations. Reads the settled World const, writes each AI team's own mind and intent
// channel, and nothing else: the signature is the whole of what a controller may touch.
void ai_update(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, AIControllerState* ai,
    IntentChannels* channels
);

// Fresh, independent minds for both sides of a new match, split from one seed.
void init_ai_controller(AIControllerState* ai, unsigned int rng_seed);

#endif /* AI_CONTROLLER_H */
