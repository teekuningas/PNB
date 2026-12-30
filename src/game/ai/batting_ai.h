#ifndef BATTING_AI_H
#define BATTING_AI_H

#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "ai/ai_memory.h"

// Execute the batting captain's plan through value messages on `channel`. Reads only `plan` and
// the const World/law — never the captain's memory or robot mode.
void update_batting_ai(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const AIBattingPlan* plan,
    AIMind* mind, IntentChannel* channel
);

#endif
