#ifndef RUNNER_PATHS_H
#define RUNNER_PATHS_H

#include "field.h"
#include "rules_state.h"
#include "world.h"

// Reference moderate leads beyond the 3 m rim of 1st and 2nd base (used by AI and tests;
// the engine's own default standing lead is 0 m until a controller sets one via INTENT_RUNNER_LEAD).
#define FIRST_BASE_LEAD_METRES 2.2f
#define SECOND_BASE_LEAD_METRES 4.5f

// Runner body-instinct throw reaction (matches FIELDERS_REACTION_TICKS = 0.20 s at 50 Hz).
#define RUNNER_THROW_REACTION_TICKS 10

// A batting player's movement along the bases: on to the next, back to the previous, or a lead off the
// one he holds. Pure movement mechanics; permissions such as §32 are enforced at the INGEST gate.
void run_to_next_base(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base);
void run_to_previous_base(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base);
// Defensive duck-back onto `base` from a lead: sprints back to `base` while preserving `path.lead_metres`
// so the runner automatically resumes his controller-set standing lead once play returns to calm at home.
void retreat_to_base_keeping_lead(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base);
// The moment a runner's standing order waited for has come: whoever holds `base` sets off if he was told to go.
void send_armed_runner(
    MatchSession* match, const RefereeState* referee, const FieldPositions* field_positions, BaseID base
);

// Maximum lead distance beyond the 3 m rim of `base` (0 for bases without leading: home and 3rd).
float runner_max_lead_metres(const FieldPositions* field_positions, BaseID base);

// World point for a runner standing `metres` beyond the 3 m rim of `base` along the path to the next base
// (metres <= 0 returns the base's interior run/stop point).
Vector3D runner_lead_point(const FieldPositions* field_positions, BaseID base, float metres);

// Repeat-safe standing-lead actualizer: set runner `index`'s standing lead on 1st/2nd to `metres` beyond
// the base rim (0 = stand on base) and run promptly to it.
void set_runner_lead(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base, float metres);

// SIMULATE-stage runner body instinct: ducks back onto base whenever the ball leaves home (carried off
// home plate, thrown after 0.20 s without peeking at ball.thrown_to, or batted after 0.20 s), and
// returns to the runner's controller-set standing lead once calm returns at home. Default lead is 0 m.
void update_runner_instinct(MatchSession* match, const FieldPositions* field_positions);

#endif /* RUNNER_PATHS_H */
