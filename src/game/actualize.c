/*
    actualize.c — ACTUALIZE, stage 3 of the tick.

    Run the engine's own fixed order of actualization — throw windup, control changes,
    drops, the pitch clock, batting, base running — reading the commands the INGEST gate left. The order
    here is the engine's, never the order messages happened to arrive in, so which producer spoke first
    can never change the simulation. The gate has asked every permission; what is left here is physics
    (a seat still taken by a batter who has not yet lost home).
*/

#include "actualize.h"
#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "runner_paths.h"
#include "actions/pitching_system.h"
#include "actions/batting_system.h"
#include "actions/throwing_system.h"

static void take_free_walk_decision(
    MatchSession* match, const Scoreboard* scoreboard, const FieldPositions* fieldPositions, int accepted
);
static void apply_runner_order(
    MatchSession* match, const FieldPositions* fieldPositions, BaseID base, int index, RunnerOrder order
);

void init_actualization(MatchSession* match)
{
    match->catching_action = (CatchingAction){0};
    init_batting_system(match);
}

void actualize(
    MatchSession* match, const GameRulesState* rules, const FieldPositions* fieldPositions,
    const IngestedCommands* commands
)
{
    int i;

    if (match->return_play.kind != RETURN_NONE) {
        if (commands->skip_return) {
            match->return_play.skip_requested = 1;
            match->return_play.finished = 1;
        } else if (match->at_bat.cycle == BATTING_CYCLE_FACING_PITCH &&
                   match->return_play.phase_ticks < RETURN_SWING_FOLLOWTHROUGH_CAP_TICKS) {
            // Let an already-started swing follow-through finish cleanly while everyone else walks back.
            update_batting(match, &rules->referee, fieldPositions, 0, 0.0f, 0);
        }
        return;
    }

    /*
     * CATCHING TEAM
     */

    // THROW — a declared target begins the gather, a declared power is held on it, and the engine releases
    // once the power is known and its windup has elapsed: one rule for both producers, no client
    // "fire-now" edge. The AI declares both values in one tick; a human declares the power when it lets
    // go of the key, a trusted value from its own charge widget — never a live meter or this clock.
    update_throw_actualization(match, fieldPositions, &commands->throw);
    // (No charging-thrower facing pass: the throw windup begins the instant a throw is declared —
    // begin_throw_windup faces the thrower at the target base and movement is suppressed for the whole
    // windup — so there is no pre-windup charge window whose orientation needs a separate writer.)

    // Where the ball-holder goes is not settled here: his order goes to SIMULATE with the other fielders'
    // instincts (fielding.c), which it replaces for him.
    if (commands->formation_declared) match->fielding_posts.formation = commands->formation;
    // Put the held ball on the ground. Permission (someone is holding it, and no throw or pitch has a
    // claim on it) was settled at the gate; nothing between there and here can have taken the ball
    // away, because a release requires exactly the throw the gate refuses to drop through.
    if (commands->drop_ball) {
        drop_ball(match);
    }
    // PITCH — a declared power begins the windup, a declared aim is held on it, and the engine's clock
    // decides the release: aimed, a real pitch; unaimed, a valesyöttö. No meter read, no phase.
    update_pitch_actualization(match, &rules->referee, fieldPositions, &commands->pitch);

    /*
     * BATTING TEAM
     */
    // §27: somebody was named to take the bat. The seating owns the one question the gate left it —
    // whether the seat is physically free — because a batter who has left the plate keeps safety at
    // home for a while yet, and that is true of the body whoever asked for what.
    if (commands->seat_batter_index != -1) {
        seat_batter(match, &rules->referee, fieldPositions, commands->seat_batter_index);
    }
    // The offered free walk was answered this tick — taking it starts the run, declining it just
    // closes the offer. Either answer ends the prompt.
    if (commands->take_free_walk != FREE_WALK_IDLE) {
        take_free_walk_decision(
            match, &rules->scoreboard, fieldPositions, commands->take_free_walk == FREE_WALK_ACCEPT
        );
    }

    // Runner place (lead) first, then runner order, so a same-tick NOW or RETURN overrides a lead cleanly.
    for (i = 0; i < BASE_COUNT; i++) {
        if (commands->runner_lead_declared[i]) {
            set_runner_lead(
                match, fieldPositions, commands->runner_lead_player[i], (BaseID)i, commands->runner_lead_metres[i]
            );
        }
    }
    for (i = 0; i < BASE_COUNT; i++) {
        if (commands->runner_order[i] != RUNNER_ORDER_NONE) {
            apply_runner_order(
                match, fieldPositions, (BaseID)i, commands->runner_order_player[i], commands->runner_order[i]
            );
        }
    }
    // SWING — the batter's frame. The two declared VALUES are not passed: the gate wrote them into
    // at_bat.swing, where they are held until the contact frame consumes them. Only the
    // aim and the withdrawal come through as per-tick commands, because only they are things that
    // HAPPEN; a power and an elevation are things that ARE.
    update_batting(
        match, &rules->referee, fieldPositions, commands->swing_angle_declared, commands->swing_angle,
        commands->swing_pass
    );
}

static void take_free_walk_decision(
    MatchSession* match, const Scoreboard* scoreboard, const FieldPositions* fieldPositions, int accepted
)
{
    if (accepted) {
        int index = match->free_walk.runner;
        BaseID base = match->free_walk.from;
        if (index != -1) {
            // The walk's legal consequence is the referee's: the event is all it is told. What is left
            // here is the body's part of it, and the home-run contest's walk has none.
            match->events.free_walk_accepted = 1;
            // there can be a little gap between the decision and when the possibility to decide came
            // so player might have run already to the following base, and free walk actually
            // gave him the right to go to just that base.
            // so if he still has the same base as before we can go on
            if (scoreboard->period < 4 && match->players[index].batting.presence.base_id == base &&
                base != BASE_THIRD) {
                // Start running to the next base
                run_to_next_base(match, fieldPositions, index, base);
                // Protected from wounds/tags while advancing freely
                match->players[index].batting.presence.state = PLAYER_STATE_ADVANCING_FREELY;
            }
            // 3rd base: no physical run needed — the referee scores the run directly and sets
            // has_scored, which is what makes enforce_legal_state remove the player
        }
    }
    // no more decision to make.
    match->offers.free_walk = 0;
}

// Runner order actualizer — repeat-safe value orders split cleanly from lead place (set_runner_lead).
//
//   RUNNER_ORDER_STAY       — disarm any pending cue; keep current place (on base or leading).
//   RUNNER_ORDER_WITH_PITCH — arm settled or leading runner to break on pitch release (or on hit
//                             when pitch is already in flight, or for the batter at home). Never
//                             starts a settled or leading runner moving immediately.
//   RUNNER_ORDER_NOW        — sprint to the next base immediately (§32 gated at INGEST for home).
//   RUNNER_ORDER_RETURN     — disarm, drop any lead, and return immediately to `base`.
static void
apply_runner_order(MatchSession* match, const FieldPositions* fieldPositions, BaseID base, int index, RunnerOrder order)
{
    PlayerInfo* p = &match->players[index];
    const PlayerUnitState state = p->batting.presence.state;

    switch (order) {
    case RUNNER_ORDER_STAY:
        match->runner_commitments.armed[base] = 0;
        break;
    case RUNNER_ORDER_WITH_PITCH:
        if (state == PLAYER_STATE_ON_BASE || state == PLAYER_STATE_AT_BAT || state == PLAYER_STATE_LEADING) {
            match->runner_commitments.armed[base] = 1;
        }
        break;
    case RUNNER_ORDER_NOW:
        run_to_next_base(match, fieldPositions, index, base);
        break;
    case RUNNER_ORDER_RETURN:
        match->runner_commitments.armed[base] = 0;
        if (state == PLAYER_STATE_LEADING || (state == PLAYER_STATE_ON_BASE && p->path.lead_metres > 0.0f)) {
            // Duck back to base from a lead without erasing the controller-set standing lead.
            retreat_to_base_keeping_lead(match, fieldPositions, index, base);
        } else if (state == PLAYER_STATE_RUNNING || state == PLAYER_STATE_ADVANCING_FREELY) {
            run_to_previous_base(match, fieldPositions, index, base);
        }
        break;
    case RUNNER_ORDER_NONE:
    default:
        break;
    }
}
