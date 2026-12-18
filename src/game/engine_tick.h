#ifndef ENGINE_TICK_H
#define ENGINE_TICK_H

// The deterministic engine tick: World(T) = engine_tick(World(T-1), channels, match_config).
//
// Runs the pure engine pipeline — INGEST -> ACTUALIZE -> SIMULATE -> ADJUDICATE -> ENFORCE ->
// SETTLE -> CLEAR — with zero controller, session, menu, pause, screen, or rendering dependencies.
// `update_game_frame()` wraps this with Stage 1 (CONTROL), pause, menu routing, and debug validation;
// headless replay drives `engine_tick()` directly from recorded IntentChannels alone.

#include "field.h"
#include "team_data.h"
#include "rules_state.h"
#include "world.h"
#include "intents.h"
#include "tick_outputs.h"
#include "game_consolidation.h"

typedef struct _TickOutputs {
    TickFacts facts;
    TickRefusals refusals;
    GameEventType announcement;
    ConsolidationOutput consolidation;
} TickOutputs;

// Bring both teams onto the field for a fresh half-inning: the match's start, a period's or the super inning's
// start, and the contest's. The physical world is built by its reset recipe, then the referee clears its legal
// state and scans that world to begin tracking it; then the teams walk from their opening formation into it, and play
// begins when they arrive or anyone skips. Every entry onto the field comes through here.
void engine_enter_field(
    MatchSession* match, GameRulesState* rules, const FieldPositions* field_positions, const TeamData* team_data,
    EntranceFormation formation
);

void engine_tick(
    MatchSession* match, GameRulesState* rules, const FieldPositions* field_positions, const TeamData* team_data,
    IntentChannels* channels, GameConclusion* game_conclusion, TickOutputs* outputs
);

#endif /* ENGINE_TICK_H */
