#ifndef MATCH_PHASE_H
#define MATCH_PHASE_H

/*
 * §8 Ottelun kulku — which part of the match is being played.
 *
 * A match is two periods (*jaksot*) of `half_innings_in_period / 2` innings (*vuoroparit*) each; a tie
 * goes to one super inning (*supervuoropari*), and a tie after that to the home-run contest
 * (*kotiutuskilpailu*), which continues round by round (*kierros*) while it stays tied.
 *
 * The scoreboard numbers these 0, 1, 2 and 4, 5, ... (3 is never used): an implementation detail
 * nobody outside the referee should have to decode. Every screen that names the phase asks here.
 * Written in plain ints and including nothing, so a screen holding only a copied `period` can ask.
 */

typedef enum {
    MATCH_PHASE_FIRST_PERIOD,
    MATCH_PHASE_SECOND_PERIOD,
    MATCH_PHASE_SUPER_INNING,
    MATCH_PHASE_HOMERUN_CONTEST,
} MatchPhaseKind;

typedef struct {
    MatchPhaseKind kind;
    int inning; // 1-based inning (*vuoropari*) within the period; 1 in the super inning; 0 in the contest
    int contest_round; // 1-based contest round; 0 outside the contest
} MatchPhase;

/** The phase of a match, from the scoreboard's `period`, `inning` and `half_innings_in_period`. Pure. */
MatchPhase match_phase_of(int period, int inning, int half_innings_in_period);

/** The last phase a finished match played, from the `period` it ended in: a match always plays both periods, and
 *  a standalone contest only contest rounds. Pure. */
MatchPhaseKind match_phase_last_played(int final_period, int standalone_contest);

#endif /* MATCH_PHASE_H */
