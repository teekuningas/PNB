#include "game_record.h"
#include "player_utils.h"
#include <assert.h>
#include <string.h>

// The phase being played: the last one opened, if the Scoreboard is still in it.
static int phase_in_play(const GameRecord* record, const Scoreboard* scoreboard)
{
    const int index = record->phase_count - 1;
    if (index < 0) return -1;
    const RecordPhase* phase = &record->phases[index];
    return (phase->period == scoreboard->period && !phase->complete) ? index : -1;
}

// Which of its phase's half-innings is being played, or -1 if the record cannot hold it.
static int half_inning_in_play(const RecordPhase* phase, const Scoreboard* scoreboard)
{
    const int half = scoreboard->inning - phase->first_inning;
    return (half >= 0 && half < GAME_RECORD_MAX_HALF_INNINGS) ? half : -1;
}

void game_record_open_phase(GameRecord* record, const Scoreboard* scoreboard)
{
    if (record->phase_count > 0 && record->phases[record->phase_count - 1].period == scoreboard->period) return;
    int index = record->phase_count;
    if (index == GAME_RECORD_MAX_PHASES) {
        // Only a tied contest round can give way to another round. Keep the line score and the newest round,
        // without pointers in the copyable World or a limit on how long a contest can run.
        index--;
        const RecordPhase* tied = &record->phases[index];
        const int runs = game_record_phase_runs(tied, 0);
        assert(tied->period >= 4 && tied->complete && runs == game_record_phase_runs(tied, 1));
        record->earlier_tied_contest_runs += runs;
    } else {
        record->phase_count++;
    }
    RecordPhase* phase = &record->phases[index];
    *phase = (RecordPhase){
        .period = scoreboard->period,
        .first_inning = scoreboard->inning,
        .first_batting_side = get_batting_team_index(scoreboard),
    };
    for (int side = 0; side < 2; side++) {
        memcpy(phase->batting_order[side], scoreboard->teams[side].batter_order, sizeof(phase->batting_order[side]));
        memcpy(
            phase->fielding_order[side], scoreboard->teams[side].fielding_order, sizeof(phase->fielding_order[side])
        );
    }
}

void game_record_credit_run(
    GameRecord* record, const Scoreboard* scoreboard, int scorer, RunKind kind, int batted_in_by
)
{
    const int index = phase_in_play(record, scoreboard);
    if (index >= 0) {
        RecordPhase* phase = &record->phases[index];
        const int half = half_inning_in_play(phase, scoreboard);
        if (half >= 0) phase->runs[half]++;
    }

    if (scoreboard->period >= 4) return; // the contest's runs count for no player's line
    PlayerLine* scored = &record->lines[player_team(scorer)][player_slot(scorer)];
    scored->tuodut++;
    if (kind == RUN_KIND_KUNNARI) {
        scored->kunnarit++;
    } else if (batted_in_by >= 0) {
        record->lines[player_team(batted_in_by)][player_slot(batted_in_by)].lyodyt++;
    }
}

void game_record_close_half_inning(GameRecord* record, const Scoreboard* scoreboard)
{
    const int index = phase_in_play(record, scoreboard);
    if (index < 0) return;
    RecordPhase* phase = &record->phases[index];
    const int half = half_inning_in_play(phase, scoreboard);
    if (half >= 0) phase->half_innings = half + 1;
}

void game_record_finish_phase(GameRecord* record, const Scoreboard* scoreboard)
{
    const int index = phase_in_play(record, scoreboard);
    if (index >= 0) record->phases[index].complete = 1;
}

int game_record_phase_runs(const RecordPhase* phase, int side)
{
    int runs = 0;
    for (int half = 0; half < GAME_RECORD_MAX_HALF_INNINGS; half++) {
        if ((phase->first_batting_side + half) % 2 == side) runs += phase->runs[half];
    }
    return runs;
}

int game_record_current_runs(const GameRecord* record, const Scoreboard* scoreboard, int side)
{
    const int index = phase_in_play(record, scoreboard);
    return index < 0 ? 0 : game_record_phase_runs(&record->phases[index], side);
}

int game_record_completed_runs(const GameRecord* record, int score_slot, int side)
{
    int runs = score_slot == 3 ? record->earlier_tied_contest_runs : 0;
    for (int i = 0; i < record->phase_count; i++) {
        const RecordPhase* phase = &record->phases[i];
        if (phase->complete && (score_slot == 3 ? phase->period >= 4 : phase->period == score_slot)) {
            runs += game_record_phase_runs(phase, side);
        }
    }
    return runs;
}

RecordPlayerRole game_record_final_role(const GameRecord* record, int side, int slot)
{
    if (record->phase_count == 0) return RECORD_ROLE_UNPLAYED;
    const RecordPhase* phase = &record->phases[record->phase_count - 1];
    if (!phase->complete || phase->half_innings == 0) return RECORD_ROLE_UNPLAYED;
    const int last_batting_side = (phase->first_batting_side + phase->half_innings - 1) % 2;
    for (int place = 0; place < ROSTER_SIZE; place++) {
        if (phase->batting_order[side][place] != slot) continue;
        if (place >= PLAYERS_IN_TEAM) return RECORD_ROLE_JOKER;
        return side == last_batting_side ? RECORD_ROLE_BATTING : RECORD_ROLE_FIELDING;
    }
    return RECORD_ROLE_UNPLAYED;
}
