#include "rules_strikes.h"
#include "rules_state.h"

PitchResult determine_pitch_result(float ball_x, float plate_width)
{
    if (ball_x < plate_width / 2.0f && ball_x > -plate_width / 2.0f) {
        return PITCH_RESULT_STRIKE;
    } else {
        return PITCH_RESULT_BALL;
    }
}

// §18(1) — "Lyöjä muuttuu lopullisesti etenijäksi, kun hän saa kolme oikeaa syöttöä."
// A pitch is always correct when the batter swings (§23), and a taken pitch that lands on the plate is
// correct too, so this engine's strike count IS the count of correct pitches the batter has received.
// A player who has permanently become a runner is no longer in the batting turn and no longer safe at
// home, so no further pitch may be aimed at him — in every mode.
int batter_has_become_runner_permanently(int correct_pitches_received)
{
    return correct_pitches_received >= CORRECT_PITCHES_PER_BATTING_TURN;
}

// §8 (Kotiutuskilpailu) — "Lukkarin syöttäessä kotiutuskilpailussa kolme väärää syöttöä saa
// sisällä oleva joukkue kaksi juoksua, etenijän ja lyöjän tuomana. Kahdella väärällä etenijä
// saa vapaataivaloikeuden."
// On 2 wrong pitches the batting side may accept (1 run, pair ends) or decline (keep batting,
// e.g. when trailing by 2 on the last pair); on 3 wrong pitches both runner and batter score
// directly with no offer.
ContestWrongPitchOutcome contest_wrong_pitch_outcome(int wrong_pitches_received)
{
    if (wrong_pitches_received >= CONTEST_TWO_RUNS_WRONG_PITCHES) {
        return CONTEST_WRONG_PITCH_TWO_RUNS;
    }
    if (wrong_pitches_received == CONTEST_FREE_WALK_WRONG_PITCHES) {
        return CONTEST_WRONG_PITCH_FREE_WALK;
    }
    return CONTEST_WRONG_PITCH_NONE;
}

// §26 / §39 Tulkinnat — on an empty field, 1st/2nd wrong pitch entitles 1st base, the 3rd entitles
// 2nd base (via 1st) or an immediate run for the last batter, and any 4th+ wrong pitch returns to 1st.
BaseID empty_field_wrong_pitch_target(int wrong_pitches_received, int is_last_batter)
{
    if (wrong_pitches_received < 1) return BASE_NONE;
    if (wrong_pitches_received == 3) {
        return is_last_batter ? BASE_HOME_SCORED : BASE_SECOND;
    }
    return BASE_FIRST;
}
