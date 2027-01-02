#ifndef AI_MEMORY_H
#define AI_MEMORY_H

// The AI controllers' private memory — AIControllerState, holding one independent AIMind per team,
// plus the plain plan structs that separate the captain (pelinjohto) from the hands.
// The mirror of the human's ClientInputState: outside the World, never on the wire, in no snapshot,
// and invisible to the engine, which includes neither this header nor any that includes it.

#include "foundation.h"
#include "world.h"

// Named AI difficulty levels: Easy and Hard are for play (selectable at build time until Slice 7's
// menus), while Master is our Arena evaluator, never offered in the game.
typedef enum {
    AI_LEVEL_EASY = 0,
    AI_LEVEL_HARD = 1,
    AI_LEVEL_MASTER = 2,
} AILevel;

#ifndef PNB_AI_LEVEL
#define PNB_AI_LEVEL AI_LEVEL_HARD
#endif

// Fixed-plan exploit robots: a captain who never changes his mind, handed to the ordinary hands.
// Used by the Arena to verify that no one-trick strategy beats Hard or Master.
typedef enum {
    AI_ROBOT_NONE = 0,
    AI_ROBOT_SPAM_LEFT = 1, // always hits flat and hard down the 3rd-base side
    AI_ROBOT_SPAM_RIGHT = 2, // always hits flat and hard down the 2nd-base side
    AI_ROBOT_ALWAYS_BUNT = 3, // always bunts softly into the front field
    AI_ROBOT_SPAM_DEEP = 4, // always drives deep into the outfield gaps
    AI_ROBOT_ALWAYS_LOW = 5, // always pitches low strikes in FORMATION_AUTO
    AI_ROBOT_ALWAYS_TOLPPA = 6, // always pitches a high tolppa in FORMATION_AUTO
    AI_ROBOT_ALWAYS_EDGES = 7, // always defends in FORMATION_EDGES
    AI_ROBOT_GREEDY_LEAD = 8, // always dares a reckless deep lead off 1st/2nd without reading gathers
    AI_ROBOT_ALWAYS_PICKOFF = 9, // always throws pickoffs at leading runners (tests §22 heittely)
    AI_ROBOT_ALWAYS_WRONG = 10, // always pitches tactical väärä in FORMATION_AUTO
} AIRobotMode;

// The dials that shape a mind's strength while keeping physical execution (the hand) identical:
//   - sight_error:  fractional race-reading error drawn once per play and kept (0.0f = exact).
//   - thought_ticks: ticks between two pictured hits (1 = a new one every tick).
//   - memory_decay: per-hit decay rate for opponent hit-zone memory (0.0f = memory off).
//   - use_tactics:       1 = pre-pitch tactics enabled (counter-shifts, purposeful tolppa/väärä, pickoffs);
//                        0 = basic Easy captain (FORMATION_AUTO, forgiving medium-high pitches).
//   - throw_delay_ticks: calm decision beat in ticks after catching a ball before initiating a throw
//                        (0 = immediate). Pure controller thinking time; never slows a body or throw.
//   - robot:             AI_ROBOT_NONE for a real captain, or a fixed-plan robot override.
typedef struct _AIMindDials {
    float sight_error;
    int thought_ticks;
    float memory_decay;
    int use_tactics;
    int throw_delay_ticks;
    AIRobotMode robot;
} AIMindDials;

static inline AIMindDials ai_dials_for_level(AILevel level)
{
    switch (level) {
    case AI_LEVEL_EASY:
        return (AIMindDials){
            .sight_error = 0.25f,
            .thought_ticks = 15,
            .memory_decay = 0.0f,
            .use_tactics = 0,
            .throw_delay_ticks = 25,
            .robot = AI_ROBOT_NONE,
        };
    case AI_LEVEL_MASTER:
        return (AIMindDials){
            .sight_error = 0.0f,
            .thought_ticks = 1,
            .memory_decay = 0.14f,
            .use_tactics = 1,
            .throw_delay_ticks = 0,
            .robot = AI_ROBOT_NONE,
        };
    case AI_LEVEL_HARD:
    default:
        return (AIMindDials){
            .sight_error = 0.10f,
            .thought_ticks = 3,
            .memory_decay = 0.14f,
            .use_tactics = 1,
            .throw_delay_ticks = 0,
            .robot = AI_ROBOT_NONE,
        };
    }
}

static inline AIMindDials ai_default_dials(void)
{
    return ai_dials_for_level((AILevel)PNB_AI_LEVEL);
}

// A hit as a batter means it, and the best one a mind has thought of so far (ai/hit_picture.h).
typedef struct {
    float heading; // radians from the middle of the field, right is plus
    float loft;
    float power;
} PicturedHit;

typedef struct {
    PicturedHit hit;
    int with_the_pitch; // the base runners leave as the pitch does
    float worth; // the mean of its weighings
    int weighed; // how many times, 0 = nothing thought of yet
} HitIdea;

// Plain plan handed from the catching captain (pelinjohto) to the catching hands.
// The hands read this plan and the World, never the captain's hit memory or robot mode.
typedef struct _AICatchingPlan {
    FieldingFormation formation;
    float pitch_power; // intended toss height [0, 1]
    float pitch_direction; // intended placement: 0.0 = strike centre, ±offset = deliberate väärä
    int pickoff_leads; // 1 = attack leading runners at their own base (§20(3))
    int force_pickoff; // 1 = robot override: throw pickoffs at any leading runner regardless of safety
} AICatchingPlan;

// Plain plan handed from the batting captain (pelinjohto) to the batting hands.
typedef struct _AIBattingPlan {
    int batter_slot; // chosen roster slot 0..11 when batter_seat offer is open (-1 if none)
    int fixed_hit; // 1 = robot override: execute the fixed hit below without imagining alternatives
    PicturedHit hit;
    int fixed_with_pitch;
    float lead_metres[BASE_COUNT]; // desired standing lead on 1st/2nd (0 = stand on base)
    int gather_react_ticks; // ticks into a throw gather before reading the thrower's facing (999 = instinct only)
} AIBattingPlan;

// Per-match decaying counts of where the opponent hits (direction and landing depth).
// Owned and read solely by the captain; faded on every recorded hit so both habits and adaptations show.
typedef struct _AIHitMemory {
    float left;
    float center;
    float right;
    float short_hit;
    float mid_hit;
    float deep_hit;
    int hit_observed; // 1 once the current BAT_OUTCOME_HIT flight has been logged
} AIHitMemory;

// The batting hands' execution plan for the pitch under way: what it decided to swing, and whether it
// has judged the pitch väärä. One struct because it is one lifetime — made during the windup,
// used through the flight, and wiped whole the first tick the controller sees no pitch being
// delivered. `wrong_pitch` is judged while the ball is up and outlives the flight.
typedef struct _AISwingPlan {
    int decided; // the values below are this pitch's swing; nothing else here means anything until then
    float power;
    float loft; // intended hit loft; the bat's elevation follows from it once the ball is falling
    float vertical_tick_error; // hand timing error in ticks on the 52-frame vertical bar (same at every level)
    float heading_error; // the hand's error along the arc, drawn once a pitch
    float angle;
    int with_the_pitch; // the base runners leave as the pitch does
    int pitch_judged; // 1 once the airborne pitch trajectory has been evaluated
    int wrong_pitch; // judged väärä from the ball in the air — the swing is withdrawn, the runners called back
} AISwingPlan;

// One team's private AI memory. ai_update hands each AI team only its own AIMind, so neither side
// can read or perturb the other's random stream, swing plan, hit memory, settle timer, sight error, or dials.
typedef struct _AIMind {
    unsigned int rng_seed;
    AIMindDials dials;

    // Frames the batter has stood ready with the ball in the pitcher's hand, -1 while he is not —
    // the pause before the AI pitches, so a human batter can settle and the fielders get home.
    int batter_ready_timer;

    // Per-play sight perception: a scalar near 1.0f applied to ball-vs-runner arrival races.
    // Drawn anew when a play has settled and kept until the next one has, so the mind never flickers and the batter
    // pictures his hits with the eyes he will run by.
    int sight_used; // a play has begun since it was drawn
    int sight_drawn;
    float sight_scale;
    int tactics_drawn; // 1 once per-play dare_lead & gather_react_ticks were drawn for this settled play
    float dare_lead[BASE_COUNT]; // per-play tactical dare lead on 1st/2nd (drawn once per settled play)
    int gather_react_ticks; // per-play human-like reaction ticks to a pickoff gather facing this runner's base

    // Catching controller's decision pause: who currently holds the ball and for how many ticks,
    // reset whenever possession changes or a catching action starts.
    int ball_holder_id;
    int ball_held_ticks;

    AIHitMemory memory;
    float expected_pitch_power; // decaying average of observed opponent toss power [0, 1]
    float expected_vaara_rate; // batting mind: observed opponent balls==0 wrong-pitch rate with runners
    float expected_leave_rate; // catching mind: observed opponent balls==0 runner leave rate
    int pitch_height_observed; // 1 once the current pitch flight's toss height has been logged
    int leave_observed; // 1 once the current balls==0 pitch's runner break has been logged
    HitIdea idea; // the batter's best hit so far while standing ready before the pitch
    int thought_wait; // ticks until his next thought
    AISwingPlan swing;
} AIMind;

// Controller-private memory for both teams' AI controllers, living outside MatchSession and lasting
// the match (init_ai_controller, at match setup). Neither stream touches the engine's RNG, so a
// replay or networked peer running different controllers never shifts the engine's sequence.
typedef struct _AIControllerState {
    AIMind minds[2];
} AIControllerState;

#endif /* AI_MEMORY_H */
