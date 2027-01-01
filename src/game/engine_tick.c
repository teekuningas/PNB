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
#include "game_reset.h"
#include "return_play.h"
#include "game_record.h"

static void collect_player_facts(MatchSession* match, PlayerTickFacts* facts)
{
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        facts[i] = (PlayerTickFacts){.activity = match->players[i].events,
                                     .holds_ball = match->ball.holder == i,
                                     .throw_recovering = match->players[i].fielding.throw_recovery_ticks != 0,
                                     .wears_glove = player_wears_glove(match, i) != 0};
        match->players[i].events = (PlayerActivityEvents){0};
    }
}

// Everything remembers where the tick found it, so whatever moves it, at whatever stage, is drawn as one smooth step,
// and whatever does not move is drawn standing still.
static void remember_places(MatchSession* match)
{
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        match->players[i].body.previous_location = match->players[i].body.location;
    }
    match->ball.previous_location = match->ball.location;
}

void engine_enter_field(
    MatchSession* match, GameRulesState* rules, const FieldPositions* field_positions, const TeamData* team_data,
    EntranceFormation formation
)
{
    reset_for_new_half_inning(match, field_positions, team_data, rules);
    referee_reset_for_new_inning(&rules->referee, &rules->half_inning, &rules->between_pitch);
    initialize_referee(match, &rules->scoreboard, &rules->referee);
    game_record_open_phase(&rules->record, &rules->scoreboard);
    return_play_begin_entrance(match, field_positions, rules, formation);
}

void engine_tick(
    MatchSession* match, GameRulesState* rules, const FieldPositions* field_positions, const TeamData* team_data,
    IntentChannels* channels, GameConclusion* game_conclusion, TickOutputs* outputs
)
{
    *outputs = (TickOutputs){0};
    remember_places(match);

    // 2. INGEST — every controller's declarations, judged against the settled top-of-tick world.
    IngestedCommands commands = ingest_intents(match, rules, field_positions, channels);
    outputs->refusals = commands.refusals;

    // 3. ACTUALIZE — the engine's own order, whatever order the messages arrived in.
    actualize(match, rules, field_positions, &commands);

    // 4. SIMULATE — the physical world takes its step.
    const bool play_stopped = rules->referee.foul_state != FOUL_STATE_NONE ||
                              rules->referee.end_of_inning_state != END_INNING_STATE_NONE ||
                              rules->referee.next_pair_state != HR_PAIR_STATE_NONE;
    const bool needs_field_base = !play_stopped && rules->half_inning.pitch_rights == PITCH_RIGHTS_NEED_FIELD_BASE;
    simulate(match, field_positions, commands.fielder_order, commands.leave_ball != 0, needs_field_base);

    TickFacts facts = {
        .pitch_released = match->events.pitch_released,
        .bat_met_ball = match->events.ball_hit_by_bat,
        .ball_caught = match->events.catch_made,
        .ball_bounced_ground = match->events.ball_bounced_ground,
        .ball_bounced_wall = match->events.ball_bounced_wall,
        .ball_splashed_lake = match->events.ball_splashed_lake,
    };
    collect_player_facts(match, facts.simulated_players);

    // 5. ADJUDICATE — the referee, the sole legal authority, reads the physical world const.
    RefereeCalls calls;
    update_referee(
        match, field_positions, &rules->referee, &rules->half_inning, &rules->between_pitch, &rules->scoreboard,
        &rules->homerun_contest, &rules->record, &calls
    );
    outputs->announcement = calls.announcement;
    facts.verdicts = calls.verdicts;

    // 6. ENFORCE — legal decisions made physical, flow offers, and reset recipes.
    consolidation_update(match, field_positions, team_data, game_conclusion, rules, &outputs->consolidation);
    facts.world_reset = outputs->consolidation.world_reset;
    facts.return_completed_smoothly = outputs->consolidation.return_completed_smoothly;
    facts.field_entered = outputs->consolidation.field_entered;
    collect_player_facts(match, facts.enforced_players);
    outputs->facts = facts;

    // 7. SETTLE — close RESETTING -> NONE and rescan after resets.
    referee_finalize(match, &rules->referee, &rules->between_pitch);

    // 9. CLEAR — frame events end with the tick.
    clear_frame_events(&match->events);
}
