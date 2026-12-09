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
#include "player.h"
#include "actualize.h"
#include "action_invocations.h"
#include "ai/ai_controller.h"
#include "engine_tick.h"

#include "game_frame.h"
#include "player_renderer.h"
#include "state_validator.h"

// The menu a period's end opens, from why it ended. The session's routing, not the engine's: ENFORCE only says
// that the game screen is done and which transition finished it.
static void route_menu(MenuInfo* menuInfo, PeriodTransitionType transition)
{
    switch (transition) {
    case PERIOD_TRANSITION_INTER_PERIOD:
        menuInfo->mode = MENU_ENTRY_INTER_PERIOD;
        break;
    case PERIOD_TRANSITION_SUPER_INNING:
        menuInfo->mode = MENU_ENTRY_SUPER_INNING;
        break;
    case PERIOD_TRANSITION_HOMERUN_CONTEST:
        menuInfo->mode = MENU_ENTRY_HOMERUN_CONTEST;
        break;
    case PERIOD_TRANSITION_GAME_OVER:
        menuInfo->mode = MENU_ENTRY_GAME_OVER;
        break;
    default:
        break;
    }
}

int init_game_frame(StateInfo* stateInfo, ResourceManager* rm)
{
    int result;

    // The init_player is now handled by init_player_renderer, which is called by init_player in player.c
    // No direct call to init_player_renderer here.
    result = init_player(rm);
    if (result != 0) {
        printf("Could not init player. Exiting.");
        return -1;
    }

    result = init_ball(rm);
    if (result != 0) {
        printf("Could not init ball. Exiting.");
        return -1;
    }

    init_actualization(stateInfo->match);
    init_client_input(stateInfo->client_input);

    stateInfo->tick_facts = (TickFacts){0};
    stateInfo->tick_refusals = (TickRefusals){0};

    return 0;
}

int update_game_frame(StateInfo* stateInfo, MenuInfo* menuInfo)
{
    if (stateInfo->paused) return 0;
    MatchSession* game = stateInfo->match;
    GameRulesState* rules = stateInfo->rules;

    // 1. CONTROL — every producer, one stage, one settled world.
    // Both controllers run here at the frame top and read the SAME end-of-previous-tick world:
    // the human's keys through action_invocations, the AI through ai_update. Their intents are
    // then consumed by the SAME frame's execution, so neither producer is privileged and the AI
    // has no 1-frame input buffer (that buffer was an accident of call placement, not a design).
    // This is controller symmetry: the engine cannot tell the producers apart by when they ran.
    //
    // Order within the stage is free, and deliberately so: every check* in action_invocations
    // returns early on CONTROL_AI and ai_update dispatches per team on team_is_ai(), so the two
    // producers write disjoint per-team channels and cannot see each other's writes. Human first
    // only because that is the order that held before this stage existed.
    //
    // Frame-top placement also makes one-frame transients structurally invisible: events is
    // drained by the tick that produced it (stage 9), so a controller here can only ever read
    // DURABLE world state. tests/sim/test_ai_ignores_frame_events.c holds that mechanically.
    action_invocations(
        game, stateInfo->client_input, stateInfo->key_states, &rules->scoreboard, &rules->referee, &rules->half_inning,
        &stateInfo->channels
    );
    ai_update(game, rules, stateInfo->field_positions, stateInfo->ai_controller, &stateInfo->channels);

    // StateInfo is destructured here (the assembly point): engine_tick receives only the worlds,
    // config, channels, and per-tick outputs — never controller memory, keys, pause, or menus.
    TickOutputs outputs;
    engine_tick(
        game, rules, stateInfo->field_positions, stateInfo->team_data, &stateInfo->channels, stateInfo->game_conclusion,
        &outputs
    );
    stateInfo->announcement = outputs.announcement;
    if (outputs.play_sound_effect != 0) {
        stateInfo->play_sound_effect = outputs.play_sound_effect;
    }
    stateInfo->tick_facts = outputs.facts;
    stateInfo->tick_refusals = outputs.refusals;

    // Handle screen transition requests from consolidation
    if (outputs.consolidation.request_screen_change) {
        route_menu(menuInfo, outputs.consolidation.period_transition);
        stateInfo->screen = outputs.consolidation.target_screen;
        stateInfo->change_screen = 1;
        stateInfo->updated = 0;
    }

    // 8. VALIDATE — capture a snapshot when a pitch is released, then check the state's invariants.
    if (outputs.facts.pitch_released) {
        state_validator_capture_snapshot(stateInfo, "PITCH_START");
    }

    // Validate state consistency (Debug only)
    if (!state_validator_check(stateInfo)) {
        state_validator_dump(stateInfo, "State Consistency Check Failed");
        stateInfo->paused = 1;
    }

    return 1;
}
void draw_game_frame(
    const MatchSession* match, const Scoreboard* scoreboard, const TeamData* teams, int num_teams,
    const PlayerView* players, double alpha
)
{
    // players and ball are the building blocks of all the action on the screen.
#ifndef NO_RENDER
    draw_player_renderer(match, scoreboard, teams, num_teams, players, alpha);
    draw_ball(&(match->ball), alpha);
#else
    (void)match;
    (void)scoreboard;
    (void)teams;
    (void)num_teams;
    (void)players;
    (void)alpha;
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
#ifndef NO_RENDER
    result = clean_player_renderer();
    if (result != 0) {
        printf("Could not clean player properly.\n");
        return -1;
    }
#endif
    return 0;
}
