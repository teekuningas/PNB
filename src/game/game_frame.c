/*
    game_frame.c — the per-frame game pipeline, the tick.

    Each frame runs its stages in strict order, each named for its role:
      1. CONTROL      action_invocations + ai_update — every producer, reading the same settled world,
                      writing nothing but value messages into its own team's intent channel
      2. INGEST       ingest_intents — the gate: drains the channels, asks every permission, returns the
                      tick's commands
      3. ACTUALIZE    actualize — the engine's own actualization order over those commands
      4. SIMULATE     simulate — the physical step: the ball, the catch, the fielders, the bodies; the
                      ground, the catch and the arrivals are detected inside the steps that make them
      5. ADJUDICATE   update_referee — WRITES the legal world: RefereeState, HalfInningState,
                      BetweenPitchState, Scoreboard, HomeRunContestState
      6. ENFORCE      consolidation_update — READS the legal world (const); WRITES the bodies, the offers
                      to the batting side, the free-walk entitlement, the ball's flight and the at-bat;
                      performs the reset recipes
      7. SETTLE       referee_finalize — WRITES RefereeState (RESETTING→NONE only), after the resets
      8. VALIDATE     the pitch-start snapshot and the state validator (debug)
      9. CLEAR        clear_frame_events
*/

#include <stdio.h>
#include "rules_state.h"
#include "world.h"
#include "session.h"
#include "ball.h"
#include "actualize.h"
#include "action_invocations.h"
#include "ai/ai_controller.h"
#include "engine_tick.h"

#include "game_frame.h"
#include "player_renderer.h"
#include "state_validator.h"

// The menu a period's end opens, from why it ended. The session's routing, not the engine's: ENFORCE only says
// that the game screen is done and which transition finished it.
static void route_menu(MenuInfo* menu, PeriodTransitionType transition)
{
    switch (transition) {
    case PERIOD_TRANSITION_INTER_PERIOD:
        menu->mode = MENU_ENTRY_INTER_PERIOD;
        break;
    case PERIOD_TRANSITION_SUPER_INNING:
        menu->mode = MENU_ENTRY_SUPER_INNING;
        break;
    case PERIOD_TRANSITION_HOMERUN_CONTEST:
        menu->mode = MENU_ENTRY_HOMERUN_CONTEST;
        break;
    case PERIOD_TRANSITION_GAME_OVER:
        menu->mode = MENU_ENTRY_GAME_OVER;
        break;
    default:
        break;
    }
}

int init_game_frame(StateInfo* state, ResourceManager* rm)
{
    int result;

    result = init_ball(rm);
    if (result != 0) {
        printf("Could not init ball. Exiting.");
        return -1;
    }

    init_actualization(state->match);
    init_client_input(state->client_input);

    state->tick_facts = (TickFacts){0};
    state->tick_refusals = (TickRefusals){0};

    return 0;
}

int update_game_frame(StateInfo* state, MenuInfo* menu)
{
    if (state->paused) return 0;
    MatchSession* match = state->match;
    GameRulesState* rules = state->rules;

    // 1. CONTROL — every producer runs at the frame top against the same settled end-of-previous-tick world,
    // writing only value messages into its own team's intent channel.
    action_invocations(
        match, &state->field_positions->arena, state->client_input, state->key_states, &rules->scoreboard,
        &rules->referee, &rules->half_inning, &state->channels
    );
    ai_update(match, rules, state->field_positions, state->ai_controller, &state->channels);

    // StateInfo is destructured here (the assembly point): engine_tick receives only the worlds,
    // config, channels, and per-tick outputs — never controller memory, keys, pause, or menus.
    TickOutputs outputs;
    engine_tick(
        match, rules, state->field_positions, state->match_rosters, &state->channels, state->game_conclusion, &outputs
    );
    state->announcement = outputs.announcement;
    state->tick_facts = outputs.facts;
    state->tick_refusals = outputs.refusals;

    // Handle screen transition requests from consolidation
    if (outputs.consolidation.request_screen_change) {
        route_menu(menu, outputs.consolidation.period_transition);
        menu->period_break_skipped = outputs.consolidation.period_break_skipped;
        state->screen = outputs.consolidation.target_screen;
        state->change_screen = 1;
        state->updated = 0;
    }

    // 8. VALIDATE — capture a snapshot when a pitch is released, then check the state's invariants.
    if (outputs.facts.pitch_released) {
        state_validator_capture_snapshot(state, "PITCH_START");
    }

    // A failed check is dumped and logged, and play goes on. One report until the field is next entered.
    if (!state->state_fault && !state_validator_check(state)) {
        state->state_fault = 1;
        state_validator_dump(state, "State Consistency Check Failed");
    }

    return 1;
}
void draw_game_frame(
    const MatchSession* match, const Scoreboard* scoreboard, const TeamData* teams, int num_teams,
    const BodyView* bodies, Vector3D referee_watches, double alpha, float halo_size
)
{
#ifndef NO_RENDER
    draw_player_renderer(match, scoreboard, teams, num_teams, bodies, referee_watches, alpha, halo_size);
#else
    (void)match;
    (void)scoreboard;
    (void)teams;
    (void)num_teams;
    (void)bodies;
    (void)referee_watches;
    (void)alpha;
    (void)halo_size;
#endif
}
int clean_game_frame(void)
{
    int result;
    result = clean_ball();
    if (result != 0) {
        printf("Could not clean ball properly.\n");
        return -1;
    }
    return 0;
}
