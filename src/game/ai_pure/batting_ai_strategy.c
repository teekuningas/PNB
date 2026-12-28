#include "batting_ai_strategy.h"

#define AI_POWER_THRESHOLD 2
#define AI_SPEED_THRESHOLD 2

int should_change_batter(AIFieldOccupancy fieldStatus, int power, int speed)
{
    if (fieldStatus == AI_FIELD_EMPTY) {
        return (speed > AI_SPEED_THRESHOLD) ? 0 : 1;
    }
    return (power > AI_POWER_THRESHOLD) ? 0 : 1;
}

// Which of the players allowed to bat this controller wants, given the field.
//
// This is the same preference `should_change_batter` has always expressed, said outright instead of
// walked. The old shape asked "am I happy with the one being shown?" and, when the answer was no,
// mutated engine state to be shown the next one — so the deliberation happened IN the world, took a
// frame or two per step for the click-simulation locks, and needed a cycle-detection guard plus a
// band-aid counter to stop it looping forever over a joker slot it kept skipping (bug #5). Choosing
// from a list needs none of that: there is nothing to loop.
//
// The preference order is preserved exactly. The old walk started at the engine's offer and stepped
// through the cycle, stopping at the first candidate it did not want to change away from, and
// falling back to where it started when it had seen them all. So: the first acceptable candidate in
// the caller's order, else the first candidate.
int choose_batter(const BatterCandidate* candidates, int count, AIFieldOccupancy fieldStatus)
{
    if (count <= 0) return -1;
    for (int i = 0; i < count; i++) {
        if (!should_change_batter(fieldStatus, candidates[i].power, candidates[i].speed)) {
            return candidates[i].index;
        }
    }
    return candidates[0].index;
}

int should_accept_free_walk(int period, int inning, int pair_index, int pair_count, int batting_runs, int catching_runs)
{
    if (period >= 4 && (inning + 1) % 2 == 0 && pair_index == pair_count - 1 && catching_runs - batting_runs >= 2) {
        return 0;
    }
    return 1;
}
