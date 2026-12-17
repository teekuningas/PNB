#include "rules_situation.h"

#include <stddef.h>
#include "match_phase.h"
#include "game_record.h"

static bool is_active_runner_state(PlayerUnitState state)
{
    return state == PLAYER_STATE_ON_BASE || state == PLAYER_STATE_LEADING || state == PLAYER_STATE_RUNNING ||
           state == PLAYER_STATE_ADVANCING_FREELY;
}

static bool has_runner_on_base(const MatchSession* match, BaseID base)
{
    if (match == NULL) return false;
    const int begin = team_player_begin(match->batting_team);
    const int end = team_player_end(match->batting_team);
    for (int pid = begin; pid < end; pid++) {
        const BattingPresence p = match->players[pid].batting.presence;
        if (p.base_id == base && is_active_runner_state(p.state)) {
            return true;
        }
    }
    return false;
}

bool has_scoring_threat(const MatchSession* match)
{
    return has_runner_on_base(match, BASE_THIRD);
}

bool is_ajolahto(const MatchSession* match)
{
    return has_runner_on_base(match, BASE_FIRST) && has_runner_on_base(match, BASE_SECOND) &&
           has_runner_on_base(match, BASE_THIRD);
}

bool is_decisive_moment(const GameRulesState* rules)
{
    if (rules == NULL) return false;
    const Scoreboard* sb = &rules->scoreboard;
    const MatchPhase phase = match_phase_of(sb->period, sb->inning, sb->half_innings_in_period);
    if (phase.kind == MATCH_PHASE_SUPER_INNING || phase.kind == MATCH_PHASE_HOMERUN_CONTEST) {
        return true;
    }
    if (sb->half_innings_in_period <= 0) {
        return false;
    }
    const int period_index = (sb->period == 1) ? 1 : 0;
    const int half_in_period = sb->inning - period_index * sb->half_innings_in_period;
    if (half_in_period < sb->half_innings_in_period - 1) {
        return false;
    }
    int diff = game_record_current_runs(&rules->record, sb, 0) - game_record_current_runs(&rules->record, sb, 1);
    if (diff < 0) diff = -diff;
    return diff <= 1;
}

bool is_pitch_hush_active(const MatchSession* match)
{
    if (match == NULL) return false;
    if (match->return_play.kind != RETURN_NONE) return false;
    return match->catching_action.kind == CATCHING_ACTION_PITCHING || match->ball.pitch_in_flight == 1;
}
