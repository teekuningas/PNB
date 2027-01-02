#ifndef RULES_STRIKES_H
#define RULES_STRIKES_H

#include "rules_state.h"

/**
 * Pure function to determine the outcome of a pitch.
 */
PitchResult determine_pitch_result(float ball_x, float plate_width);

// §28: the batter has the right to three correct pitches in his batting turn.
#define CORRECT_PITCHES_PER_BATTING_TURN 3

/**
 * §18(1): has the batter permanently become a runner by spending his three correct pitches?
 */
int batter_has_become_runner_permanently(int correct_pitches_received);

// §8 (Kotiutuskilpailu): wrong-pitch outcomes for the current contest pair.
#define CONTEST_FREE_WALK_WRONG_PITCHES 2
#define CONTEST_TWO_RUNS_WRONG_PITCHES 3

typedef enum {
    CONTEST_WRONG_PITCH_NONE = 0, // < 2 wrong pitches: no free walk, no runs
    CONTEST_WRONG_PITCH_FREE_WALK = 1, // 2 wrong pitches: 3rd-base runner gets free-walk right
    CONTEST_WRONG_PITCH_TWO_RUNS = 2 // 3+ wrong pitches: batting team immediately scores 2 runs
} ContestWrongPitchOutcome;

/**
 * §8 (Kotiutuskilpailu): legal consequence of `wrong_pitches_received` wrong pitches to the pair.
 * 0-1 -> NONE; 2 -> FREE_WALK (optional right for the 3rd-base runner); 3+ -> TWO_RUNS (immediate).
 */
ContestWrongPitchOutcome contest_wrong_pitch_outcome(int wrong_pitches_received);

/**
 * §26 / §39 Tulkinnat: free-walk destination for the batter on an empty field (no runners on 1st–3rd).
 * 1, 2, or 4+ wrong pitches -> BASE_FIRST; exactly 3 wrong pitches -> BASE_SECOND (via 1st), or
 * BASE_HOME_SCORED (immediate run without circling bases) if this batter is the half-inning's last batter.
 */
BaseID empty_field_wrong_pitch_target(int wrong_pitches_received, int is_last_batter);

#endif // RULES_STRIKES_H
