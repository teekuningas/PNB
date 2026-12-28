#ifndef BATTING_AI_STRATEGY_H
#define BATTING_AI_STRATEGY_H

// How crowded the bases are, in the grades the choice of a batter distinguishes.
typedef enum {
    AI_FIELD_EMPTY = 0, // no runners on 1st, 2nd, or 3rd
    AI_FIELD_SCORING = 1, // runner(s) on 2nd and/or 3rd, 1st empty
    AI_FIELD_FIRST_OCCUPIED = 2 // runner on 1st (possibly others as well)
} AIFieldOccupancy;

int should_change_batter(AIFieldOccupancy fieldStatus, int power, int speed);

/* One candidate for the bat, as the batting controller sees it: who, and what they are worth. The
 * caller builds this list from the legal candidates (rules_pure/rules_batting_order.h) — the
 * strategy never decides who is ALLOWED to bat, only which of the allowed it prefers. */
typedef struct {
    int index;
    int power;
    int speed;
} BatterCandidate;

int choose_batter(const BatterCandidate* candidates, int count, AIFieldOccupancy fieldStatus);

/* §8/§26 free-walk acceptance policy: returns 1 to accept, 0 to decline.
 * Always accepts in normal play; in the home-run contest, declines on the bottom-half final pair
 * when trailing by 2+ runs because accepting 1 run ends the pair and loses the match. */
int should_accept_free_walk(
    int period, int inning, int pair_index, int pair_count, int batting_runs, int catching_runs
);

#endif
