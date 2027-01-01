#ifndef RUNNER_PATHS_H
#define RUNNER_PATHS_H

#include "field.h"
#include "rules_state.h"
#include "world.h"

// Default visible lead distances beyond the 3 m rim of 1st and 2nd base (Plateau 6B makes leads variable).
#define FIRST_BASE_LEAD_METRES 2.2f
#define SECOND_BASE_LEAD_METRES 4.5f

// A batting player's movement along the bases: on to the next, back to the previous, or a lead off the
// one he holds. Pure movement mechanics; permissions such as §32 are enforced at the INGEST gate.
void run_to_next_base(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base);
void run_to_previous_base(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base);
// The moment a runner's standing order waited for has come: whoever holds `base` sets off if he was told to go.
void send_armed_runner(
    MatchSession* match, const RefereeState* referee, const FieldPositions* field_positions, BaseID base
);

// Maximum lead distance beyond the 3 m rim of `base` (0 for bases without leading: home and 3rd).
float runner_max_lead_metres(const FieldPositions* field_positions, BaseID base);

// World point for a runner standing `metres` beyond the 3 m rim of `base` along the path to the next base
// (metres <= 0 returns the base's interior run/stop point).
Vector3D runner_lead_point(const FieldPositions* field_positions, BaseID base, float metres);

// Repeat-safe lead actualizer: walk runner `index` on 1st/2nd to `metres` beyond the base rim (0 = return to base).
void set_runner_lead(MatchSession* match, const FieldPositions* field_positions, int index, BaseID base, float metres);

#endif /* RUNNER_PATHS_H */
