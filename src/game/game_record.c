#include "game_record.h"
#include "player_utils.h"
#include <string.h>

// The phase being played: the last one opened, if the Scoreboard is still in it.
static RecordPhase* phase_in_play(GameRecord* record, const Scoreboard* scoreboard)
{
    if (record->phase_count <= 0) return NULL;
    RecordPhase* phase = &record->phases[record->phase_count - 1];
    return (phase->period == scoreboard->period) ? phase : NULL;
}

// Which of its phase's half-innings is being played, or -1 if the record cannot hold it.
static int half_inning_in_play(const RecordPhase* phase, const Scoreboard* scoreboard)
{
    const int half = scoreboard->inning - phase->first_inning;
    return (half >= 0 && half < GAME_RECORD_MAX_HALF_INNINGS) ? half : -1;
}

void game_record_open_phase(GameRecord* record, const Scoreboard* scoreboard)
{
    if (phase_in_play(record, scoreboard) != NULL || record->phase_count >= GAME_RECORD_MAX_PHASES) return;
    RecordPhase* phase = &record->phases[record->phase_count++];
    *phase = (RecordPhase){
        .period = scoreboard->period,
        .first_inning = scoreboard->inning,
        .first_batting_side = get_batting_team_index(scoreboard),
    };
    for (int side = 0; side < 2; side++) {
        memcpy(phase->batting_order[side], scoreboard->teams[side].batter_order, sizeof(phase->batting_order[side]));
    }
}

void game_record_credit_run(
    GameRecord* record, const Scoreboard* scoreboard, int scorer, RunKind kind, int batted_in_by
)
{
    RecordPhase* phase = phase_in_play(record, scoreboard);
    const int half = (phase != NULL) ? half_inning_in_play(phase, scoreboard) : -1;
    if (half >= 0) phase->runs[half]++;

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
    RecordPhase* phase = phase_in_play(record, scoreboard);
    const int half = (phase != NULL) ? half_inning_in_play(phase, scoreboard) : -1;
    if (half >= 0) phase->half_innings = half + 1;
}

int game_record_phase_runs(const RecordPhase* phase, int side)
{
    int runs = 0;
    for (int half = 0; half < GAME_RECORD_MAX_HALF_INNINGS; half++) {
        if ((phase->first_batting_side + half) % 2 == side) runs += phase->runs[half];
    }
    return runs;
}
