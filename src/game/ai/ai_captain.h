#ifndef AI_CAPTAIN_H
#define AI_CAPTAIN_H

// The AI captain (pelinjohto): observes opponent hit habits across the match and produces plain
// catching and batting plans for the hands to execute. The captain never emits intents, throws, or
// swings; fixed-plan exploit robots live here as constant plans handed to the exact same hands.

#include <stdbool.h>
#include "ai/ai_memory.h"
#include "field.h"
#include "rules_state.h"
#include "world.h"

// Record an opponent batted ball into `mind->memory` once per hit, reading only durable World state.
void ai_captain_observe_hit(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, AIMind* mind
);

// Decide the catching side's current formation (from hit memory or robot override). Pure over `mind`.
FieldingFormation ai_captain_choose_formation(const AIMind* mind);

// Build the catching plan for this tick. When `draw_pitch` is true, also draws the intended pitch
// height and placement from the mind's RNG against the current base/count/batter situation.
AICatchingPlan
ai_captain_plan_catching(const MatchSession* match, const GameRulesState* rules, AIMind* mind, bool draw_pitch);

// Build the batting plan for this tick: batter selection (when an offer is open) and whether the
// hands should imagine hits or execute a fixed robot hit.
AIBattingPlan ai_captain_plan_batting(const MatchSession* match, const GameRulesState* rules, const AIMind* mind);

#endif /* AI_CAPTAIN_H */
