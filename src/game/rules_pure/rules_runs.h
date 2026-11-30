#ifndef RULES_RUNS_H
#define RULES_RUNS_H

#include "foundation.h"

/**
 * Checks if a regular run is scored (player reaches home safely).
 *
 * §41 does not depend on where the runner started — reaching home unwounded is a run whether they began
 * the play as the batter or on second. (`is_run_of_honor` below DOES take the original base, because §42
 * is defined as the batter's own hit reaching third; the asymmetry between the two signatures is the rule.)
 *
 * @param player_base Current base ID of the player.
 * @param player_is_wounded Whether the player has been wounded (put out) during the play.
 * @return 1 if a regular run is scored, 0 otherwise.
 */
int is_regular_run(BaseID player_base, int player_is_wounded);

/**
 * Checks if a Run of Honor (Kunniajuoksu) is scored (batter reaches 3rd base safely).
 *
 * §42: Batter arrives at 3rd base with their own batted hit = 1 run + stays at 3rd (or leaves 3rd in contest §8).
 * Conditions: Arriving at 3rd, started at home, not wounded, not already scored, ball was hit by bat.
 *
 * @param player_base Current base ID of the player.
 * @param player_original_base The base the player started from before this play.
 * @param player_is_wounded Whether the player has been wounded (put out) during the play.
 * @param has_made_run_on_third_base Whether the runner already scored a run of honor this inning.
 * @param ball_was_hit 1 if the batter made contact with the pitch (BAT_OUTCOME_HIT), 0 otherwise.
 * @return 1 if a run of honor is scored, 0 otherwise.
 */
int is_run_of_honor(
    BaseID player_base, BaseID player_original_base, int player_is_wounded, int has_made_run_on_third_base,
    int ball_was_hit
);

/**
 * Checks if a displaced occupant on a base is THIS pitch's run-of-honor batter (§42).
 *
 * §42: if the batter who scored (or has a pending) run of honor on this pitch overtook an ahead
 * runner who then legally arrives at 3rd after them, the batter may not attempt a double run and
 * does not burn — they retire cleanly to the home side while the overtaken runner holds 3rd.
 * A runner who stayed on 3rd from an EARLIER pitch has player_original_base == BASE_THIRD and is
 * displaced normally under §20(1).
 *
 * @param displaced_base Base where the displacement occurred.
 * @param player_original_base The displaced player's base_at_pitch_start.
 * @param run_of_honor_scored 1 if the displaced player already scored a run of honor.
 * @param has_pending_run_of_honor 1 if the displaced player has a pending run of honor (ball in air).
 * @return 1 if §42 overtaking retirement applies, 0 otherwise.
 */
int is_displaced_run_of_honor_batter(
    BaseID displaced_base, BaseID player_original_base, int run_of_honor_scored, int has_pending_run_of_honor
);

#endif // RULES_RUNS_H