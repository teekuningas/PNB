#ifndef AI_MEMORY_H
#define AI_MEMORY_H

// The AI controller's private memory — AIControllerState and its per-pitch swing plan. The mirror of the
// human's ClientInputState: outside the World, never on the wire, in no snapshot, and invisible to the
// engine, which includes neither this header nor any that includes it (make guardrails holds that).

#include "foundation.h"

// The batting controller's plan for the pitch under way: what it decided to swing, and whether it
// has judged the pitch väärä. One struct because it is one lifetime — it is made during the windup,
// used through the flight, and wiped whole the first tick the controller sees no pitch being
// delivered. The controller wipes it itself, by observing the world; the engine used to reset the
// judgement at release, which was an engine write into a controller's memory.
//
// `wrong_pitch` is a judgement made while the ball is up, and the decision to withdraw outlives the flight.
typedef struct _AISwingPlan {
    int decided; // the values below are this pitch's swing; nothing else here means anything until then
    float power;
    float loft; // how steeply the hit is to rise; the bat's elevation follows from it once the ball is falling
    float angle;
    int with_the_pitch; // the base runners leave as the pitch does
    int pitch_judged; // 1 once the airborne pitch trajectory has been evaluated (avoids re-simulating every tick)
    int wrong_pitch; // judged väärä from the ball in the air — the swing is withdrawn, the runners called back
} AISwingPlan;

// Controller-private memory for the AI, the mirror of ClientInputState: it lives OUTSIDE
// MatchSession, never crosses the wire, and is in no snapshot — controller memory is controller-private.
// It is ALL of the AI's memory. The controller reads the World const and writes only this and its
// team's channel, and nothing in the engine writes here: a controller invalidates its own memory by
// observing durable world state. Its lifetime is the match (init_ai_controller, at match setup).
//
// Why the controller's randomness cannot live on the engine's stream: a replay from a message log
// runs no AI at all, and a networked peer never runs OUR controllers. Either way the AI's draws
// would advance the engine's stream a different number of times, so the engines re-sequence and
// diverge permanently — lockstep prevents divergence, it never heals it.
typedef struct _AIControllerState {
    unsigned int rng_seed;

    // Frames the batter has stood ready with the ball in the pitcher's hand, -1 while he is not —
    // the pause before the AI pitches, so a human batter can settle and the fielders get home.
    int batter_ready_timer;

    AISwingPlan swing;
} AIControllerState;

#endif /* AI_MEMORY_H */
