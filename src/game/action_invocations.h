#ifndef ACTION_INVOCATIONS_H
#define ACTION_INVOCATIONS_H

#include "field.h"
#include "key_states.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "client_input.h"

// The human half of the CONTROL stage: key states in, declared intent out.
// Reads scoreboard (const) for team assignment, referee (const) for base ownership (to interpret a
// base-run key as advance vs. come-back), half_inning (const) for §12's spent-order clause (the
// batter cursor offers only what the rules allow), and key_states for input.
// Writes each team's intent channel and input (the human's tap windows, charge and meter memory)
// and NOTHING ELSE. The world arrives const, so the compiler holds that: every action a human can
// take is a declared message, and there is nothing left in the world for this stage to set.
//
// What a timing/power bar should SHOW this frame — the whole of it, answered in one place for both
// the batting bar and the catching bar.
//
// The input layer answers it because the bar IS the gesture: which face, target zone, and marks exist
// is a fact about the widget, and nothing outside this file looks inside one. The renderer draws what
// this says procedurally and interprets nothing.
typedef enum {
    METER_FACE_IDLE = 0, // resting track: no active sweep or target zone
    METER_FACE_POWER, // power/height/throw bar: smooth low→high gradient, no yellow target stripe
    METER_FACE_TARGET, // aim/timing descent: truthful target zone centred on target_center ± target_half
} MeterFaceKind;

typedef struct _MeterView {
    MeterFaceKind face;
    int cursor_live; // a marker is moving: the power sweep, throw charge, or timing/aim descent
    float cursor; // [0,1] where it is — meaningless unless cursor_live
    int power_committed; // a power has been declared and this gesture still holds it
    float power; // [0,1] bar position where it was committed — meaningless unless power_committed
    float mark; // optional quiet reference mark on POWER face (e.g. bunt/swing split), <= 0 when none
    float target_center; // [0,1] target centre on TARGET face
    float target_half; // half-width of the strike/contact zone on TARGET face
} MeterView;

MeterView swing_widget_view(const SwingWidget* w);

// The catching side's bar: pitch power/aim or throw charge/committed power, or IDLE at rest.
MeterView catching_widget_view(const ClientInputState* input);

// Does Action 1 without a direction try to pitch? This is a binding, not permission to pitch.
int fielding_primary_pitches(const MatchSession* match, const RefereeState* referee);

void init_client_input(ClientInputState* input);

void action_invocations(
    const MatchSession* match, const FieldPositions* field, ClientInputState* input, const KeyStates* keys,
    const Scoreboard* scoreboard, const RefereeState* referee, const HalfInningState* half_inning,
    IntentChannels* channels
);

#endif /* ACTION_INVOCATIONS_H */
