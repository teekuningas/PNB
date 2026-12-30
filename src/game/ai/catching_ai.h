#ifndef CATCHING_AI_H
#define CATCHING_AI_H

#include <stdbool.h>
#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "ai/ai_memory.h"

// True on the tick the catching AI pitcher has settled, has pitch rights, and all fielders stand
// in formation so the captain may draw this pitch's height and placement.
bool catching_ai_ready_to_pitch(
    const MatchSession* match, const FieldPositions* field, const RefereeState* referee,
    const HalfInningState* half_inning, const AIMind* mind
);

// Execute the catching captain's plan through value messages on `channel`. Reads only `plan` and
// the const World/law — never the captain's memory or robot mode.
void update_catching_ai(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const AICatchingPlan* plan,
    AIMind* mind, IntentChannel* channel
);

#endif
