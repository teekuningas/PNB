#ifndef AI_MEMORY_H
#define AI_MEMORY_H

// The AI controllers' private memory — AIControllerState, holding one independent AIMind per team.
// The mirror of the human's ClientInputState: outside the World, never on the wire, in no snapshot,
// and invisible to the engine, which includes neither this header nor any that includes it.

#include "foundation.h"

#define AI_DEFAULT_IMAGINATION 18

// The three dials that shape a mind's strength while keeping physical execution identical:
//   - sight_error:  fractional race-reading error drawn once per play and kept (0.0f = exact).
//   - imagination:  candidate hits pictured before choosing (defaults to AI_DEFAULT_IMAGINATION).
//   - memory_decay: decay rate for the captain's opponent memory across a match.
typedef struct _AIMindDials {
    float sight_error;
    int imagination;
    float memory_decay;
} AIMindDials;

static inline AIMindDials ai_default_dials(void)
{
    return (AIMindDials){
        .sight_error = 0.0f,
        .imagination = AI_DEFAULT_IMAGINATION,
        .memory_decay = 0.0f,
    };
}

// The batting controller's plan for the pitch under way: what it decided to swing, and whether it
// has judged the pitch väärä. One struct because it is one lifetime — made during the windup,
// used through the flight, and wiped whole the first tick the controller sees no pitch being
// delivered. `wrong_pitch` is judged while the ball is up and outlives the flight.
typedef struct _AISwingPlan {
    int decided; // the values below are this pitch's swing; nothing else here means anything until then
    float power;
    float loft; // how steeply the hit is to rise; the bat's elevation follows from it once the ball is falling
    float angle;
    int with_the_pitch; // the base runners leave as the pitch does
    int pitch_judged; // 1 once the airborne pitch trajectory has been evaluated
    int wrong_pitch; // judged väärä from the ball in the air — the swing is withdrawn, the runners called back
} AISwingPlan;

// One team's private AI memory. ai_update hands each AI team only its own AIMind, so neither side
// can read or perturb the other's random stream, swing plan, settle timer, sight error, or dials.
typedef struct _AIMind {
    unsigned int rng_seed;
    AIMindDials dials;

    // Frames the batter has stood ready with the ball in the pitcher's hand, -1 while he is not —
    // the pause before the AI pitches, so a human batter can settle and the fielders get home.
    int batter_ready_timer;

    // Per-play sight perception: a scalar near 1.0f applied to ball-vs-runner arrival races.
    // Drawn once when a play begins and kept until the play settles, so the mind never flickers.
    int sight_drawn;
    float sight_scale;

    AISwingPlan swing;
} AIMind;

// Controller-private memory for both teams' AI controllers, living outside MatchSession and lasting
// the match (init_ai_controller, at match setup). Neither stream touches the engine's RNG, so a
// replay or networked peer running different controllers never shifts the engine's sequence.
typedef struct _AIControllerState {
    AIMind minds[2];
} AIControllerState;

#endif /* AI_MEMORY_H */
