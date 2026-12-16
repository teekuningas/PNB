#include "match_phase.h"

MatchPhaseKind match_phase_last_played(int final_period, int standalone_contest)
{
    const MatchPhaseKind last = match_phase_of(final_period, 0, 0).kind;
    if (standalone_contest) return MATCH_PHASE_HOMERUN_CONTEST;
    return (last < MATCH_PHASE_SECOND_PERIOD) ? MATCH_PHASE_SECOND_PERIOD : last;
}

MatchPhase match_phase_of(int period, int inning, int half_innings_in_period)
{
    MatchPhase phase = {MATCH_PHASE_FIRST_PERIOD, 1, 0};

    if (period >= 4) {
        phase.kind = MATCH_PHASE_HOMERUN_CONTEST;
        phase.inning = 0;
        phase.contest_round = period - 3;
        return phase;
    }
    if (period == 2) {
        phase.kind = MATCH_PHASE_SUPER_INNING;
        return phase;
    }

    const int innings_in_period = (half_innings_in_period > 0) ? (half_innings_in_period + 1) / 2 : 1;
    const int period_index = (period == 1) ? 1 : 0;
    phase.kind = (period_index == 1) ? MATCH_PHASE_SECOND_PERIOD : MATCH_PHASE_FIRST_PERIOD;

    int inning_in_period = (inning - period_index * half_innings_in_period) / 2 + 1;
    if (inning_in_period < 1) inning_in_period = 1;
    if (inning_in_period > innings_in_period) inning_in_period = innings_in_period;
    phase.inning = inning_in_period;
    return phase;
}
