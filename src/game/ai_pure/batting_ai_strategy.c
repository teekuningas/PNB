#include "batting_ai_strategy.h"

int should_accept_free_walk(int period, int inning, int pair_index, int pair_count, int batting_runs, int catching_runs)
{
    if (period >= 4 && (inning + 1) % 2 == 0 && pair_index == pair_count - 1 && catching_runs - batting_runs >= 2) {
        return 0;
    }
    return 1;
}
