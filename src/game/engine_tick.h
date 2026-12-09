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
    int play_sound_effect; // 0 when no sound triggered this tick
    ConsolidationOutput consolidation;
} TickOutputs;

void engine_tick(
    MatchSession* match, GameRulesState* rules, const FieldPositions* field_positions, const TeamData* team_data,
    IntentChannels* channels, GameConclusion* game_conclusion, TickOutputs* outputs
);

#endif /* ENGINE_TICK_H */
