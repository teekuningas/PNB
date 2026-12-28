#ifndef PITCHING_SYSTEM_H
#define PITCHING_SYSTEM_H

#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"

// Where the pitcher stands while the pitch is delivered (strictly inside HOME_RADIUS = 5 m).
#define PITCHER_MOVE_AWAY_OFFSET (0.10f + DISTANCE_FROM_HOME_LOCATION_THRESHOLD + TARGET_ACHIEVED_THRESHOLD)

// Is a pitch physically on its way — the pitcher winding up, or the ball in the air? Two halves with two
// homes: the windup is the catching action's, the flight is the ball's (`pitch_in_flight`), and this is the
// one place that asks both.
//
// One definition, because callers used to improvise their own and disagree: the batter's window
// (batting_system.c) and the batting controller's plan lifetime (batting_ai.c) once asked the flight alone,
// back when the field that held it also carried a windup state that consolidation wiped on every windup
// after a half-inning's first — which cost the batter the entire power beat on all but the opening pitch.
// That state is gone; the ball's flag answers only the question it always answered truthfully.
int pitch_is_being_delivered(const MatchSession* match);

// May a pitch begin in the world as it stands? The INGEST gate asks it of a declared power; the answer names
// the rule that refuses. One home for the rule, asked once, against the world at the top of the tick.
Permission pitch_may_begin(
    const MatchSession* match, const RefereeState* referee, int correct_pitches_received, PitchRightsState pitch_rights
);

// This tick's pitch values, as the INGEST gate let them through. A per-tick command block, never held:
// what a pitch IS once it has begun lives in the CatchingAction, and these only contribute to it.
typedef struct _PitchValues {
    int power_declared;
    float power;
    int aim_declared;
    float direction;
} PitchValues;

// The pitch actualizer: a power begins the windup, an aim is held until release, and the engine's
// clock decides when the ball leaves — aimed, a real pitch; unaimed, a valesyöttö. Called once per
// frame from actualize.
void update_pitch_actualization(
    MatchSession* match, const RefereeState* referee, const FieldPositions* fieldPositions, const PitchValues* declared
);

#endif
