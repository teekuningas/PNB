#ifndef BATTING_AI_STRATEGY_H
#define BATTING_AI_STRATEGY_H

// §8/§26 free-walk acceptance policy: returns 1 to accept, 0 to decline.
// Always accepts in normal play; in the home-run contest, declines on the bottom-half final pair
// when trailing by 2+ runs because accepting 1 run ends the pair and loses the match.
int should_accept_free_walk(
    int period, int inning, int pair_index, int pair_count, int batting_runs, int catching_runs
);

#endif
