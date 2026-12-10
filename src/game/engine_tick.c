/*
    engine_tick.c — one deterministic tick of the game engine.

    Runs stages 2–7 and 9 of the pipeline without any controller, session, menu, or client state:
      2. INGEST       ingest_intents — drains channels, judges every permission -> IngestedCommands
      3. ACTUALIZE    actualize — applies commands in the engine's fixed order
      4. SIMULATE     simulate — steps ball, catches, fielders, bodies -> GameEvents + TickFacts
      5. ADJUDICATE   update_referee — const physical world -> legal verdicts + announcement
      6. ENFORCE      consolidation_update — const legal world -> physical enforcement, flow, resets
      7. SETTLE       referee_finalize — closes RESETTING -> NONE and rescans after resets
      9. CLEAR        clear_frame_events — drains one-tick physical events before returning
*/

#include "engine_tick.h"
#include "ingest.h"
#include "actualize.h"
#include "simulate.h"
#include "referee.h"
#include "frame_events.h"
#include "base_control.h"
#include "rules_pure/player_utils.h"

static ThirdBaseControl observe_third_base_control(const MatchSession* match, const RefereeState* referee)
{
    int runner = get_base_controller(match, referee, BASE_THIRD);
    if (runner == -1) return THIRD_NO_CONTROLLER;
    return match->players[runner].batting.presence.state == PLAYER_STATE_ON_BASE ? THIRD_CONTROLLER_ON_BASE
                                                                                 : THIRD_CONTROLLER_OFF_BASE;
}

static void collect_player_facts(MatchSession* match, PlayerTickFacts* facts)
{
    for (int i = 0; i < PLAYERS_IN_TEAM * 2 + JOKER_COUNT; i++) {
        facts[i] = (PlayerTickFacts){.activity = match->players[i].events,
                                     .holds_ball = match->ball.holder == i,
                                     .throw_recovering = match->players[i].fielding.throw_recovery_ticks != 0};
        match->players[i].events = (PlayerActivityEvents){0};
    }
}

void engine_tick(
    MatchSession* match, GameRulesState* rules, const FieldPositions* field_positions, const TeamData* team_data,
    IntentChannels* channels, GameConclusion* game_conclusion, TickOutputs* outputs
)
{
    *outputs = (TickOutputs){0};

    // 2. INGEST — every controller's declarations, judged against the settled top-of-tick world.
    IngestedCommands commands = ingest_intents(match, rules, field_positions, channels);
    outputs->refusals = commands.refusals;

    // 3. ACTUALIZE — the engine's own order, whatever order the messages arrived in.
    actualize(match, rules, field_positions, &commands);

    // 4. SIMULATE — the physical world takes its step.
    simulate(match, field_positions);

    int homeward_runs = match->events.homeward_runs_started;
    TickFacts facts = {
        .pitch_released = match->events.pitch_released,
        .bat_met_ball = match->events.ball_hit_by_bat,
        .ball_caught = match->events.catch_made,
        .homeward_run_started = homeward_runs != 0,
        .ball_home = ball_is_home(match, field_positions),
        .third_base_control = observe_third_base_control(match, &rules->referee)
    };
    collect_player_facts(match, facts.simulated_players);

    // 5. ADJUDICATE — the referee, the sole legal authority, reads the physical world const.
    update_referee(
        match, field_positions, &rules->referee, &rules->half_inning, &rules->between_pitch, &rules->scoreboard,
        &rules->homerun_contest, &outputs->announcement
    );

    // 6. ENFORCE — legal decisions made physical, flow offers, and reset recipes.
    consolidation_update(match, field_positions, team_data, game_conclusion, rules, &outputs->consolidation);
    facts.world_reset = outputs->consolidation.world_reset;
    facts.enforcement_completed = outputs->consolidation.enforcement_completed;
    facts.homeward_run_started_in_enforcement = match->events.homeward_runs_started > homeward_runs;
    collect_player_facts(match, facts.enforced_players);
    outputs->facts = facts;

    // 7. SETTLE — close RESETTING -> NONE and rescan after resets.
    referee_finalize(match, &rules->referee, &rules->between_pitch);

    // 9. CLEAR — frame events end with the tick.
    clear_frame_events(&match->events);
}
