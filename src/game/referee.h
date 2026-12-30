#ifndef REFEREE_H
#define REFEREE_H

#include "field.h"
#include "tick_outputs.h"
#include "rules_state.h"
#include "world.h"

// §30: ticks a caught fly ball must be held (0.5 s at 50 Hz) before the koppi is confirmed.
#define WOUNDING_CATCH_THRESHOLD 25

/**
 * @brief Initialize referee by scanning the physical world.
 *
 * Called during game setup (from menu, return to game) to establish
 * initial legal tracking by inspecting the physical state of players.
 *
 * This is NOT used for runtime transitions (end of inning, next pair)
 * which are handled via state machines within update_referee().
 *
 * @param game The physical world, scanned for player positions — read, never moved
 * @param scoreboard Which mode is being played (the home-run contest starts differently)
 * @param referee Mutable pointer to the referee state to initialize
 */
void initialize_referee(const MatchSession* game, const Scoreboard* scoreboard, RefereeState* referee);

void referee_reset_for_new_inning(RefereeState* ref, HalfInningState* his, BetweenPitchState* bps);

// Pure read-only preview of what period transition (if any) ending the current half-inning will trigger.
// Shared by advance_scoreboard_for_inning_end and dead-ball return planning (side change vs. break).
PeriodTransitionType
referee_predict_period_transition(const Scoreboard* scoreboard, const GameRecord* record, int* out_winner);

/**
 * @brief Post-consolidation referee finalization.
 *
 * Handles RESETTING→NONE transitions for all three state machines AFTER
 * consolidation has performed physical resets. Scans the newly-reset physical
 * world to establish legal tracking for the next cycle.
 *
 * This runs as a separate pipeline stage after consolidation, making the
 * ownership boundary physically impossible to violate by code placement.
 */
void referee_finalize(const MatchSession* game, RefereeState* refereeState, BetweenPitchState* betweenPitchState);

// What the referee pronounces in one tick: the one line the screen shows, and every verdict its whistle signals.
// Outputs of the tick, never World state: nothing that decides the game may depend on whether anybody showed or
// sounded them.
typedef struct _RefereeCalls {
    GameEventType announcement;
    RefereeVerdicts verdicts;
} RefereeCalls;

/**
 * @brief Updates the legal world from the physical one, once per tick.
 *
 * It sequentially checks rules and updates the state immediately. The physical world comes in as
 * `const MatchSession*` and `const FieldPositions*`, named, so "the referee may read the physical world
 * but never move it" is the compiler's to hold — a `const StateInfo*` would leave its pointer members
 * writable, which is how the draw code once cleared legal state the referee then read back.
 *
 * @param refereeState, halfInningState, betweenPitchState, scoreboard, homeRunContestState, record  the legal
 *        world, which the referee alone writes: all six members of GameRulesState.
 * @param calls An out-parameter of the tick: what the referee pronounced this frame, for the screen and the whistle.
 */
void update_referee(
    const MatchSession* game, const FieldPositions* fieldPositions, RefereeState* refereeState,
    HalfInningState* halfInningState, BetweenPitchState* betweenPitchState, Scoreboard* scoreboard,
    HomeRunContestState* homeRunContestState, GameRecord* record, RefereeCalls* calls
);

#endif // REFEREE_H
