#ifndef GAME_RECORD_H
#define GAME_RECORD_H

// Writing the game's record (GameRecord, rules_state.h) as the game is played. The referee is its one writer at
// runtime: it credits every run it awards and closes every half-inning it ends. The from-menu reset recipe opens each
// phase as the teams walk onto the field for it, as it sets up the Scoreboard. Each reads the Scoreboard as it stands
// at that moment, and none ever takes back what was written.

#include "rules_state.h"

// Open the phase the Scoreboard is in, with both sides' batting orders as they stand now. Entering the field again
// within a phase already open changes nothing: a line-up holds for its whole phase.
void game_record_open_phase(GameRecord* record, const Scoreboard* scoreboard);

// Credit one run the referee awarded, in the half-inning being played: to that half-inning's runs, and outside the
// contest to the lines of the player who scored it (`scorer`, a PlayerId) and of the batter whose hit brought it
// (`batted_in_by`, a PlayerId, or -1 when no hit did). A kunnari is its batter's own: K and T are both his.
void game_record_credit_run(
    GameRecord* record, const Scoreboard* scoreboard, int scorer, RunKind kind, int batted_in_by
);

// Close the half-inning being played: it counts among its phase's half-innings from now on.
void game_record_close_half_inning(GameRecord* record, const Scoreboard* scoreboard);

void game_record_finish_phase(GameRecord* record, const Scoreboard* scoreboard);

// The runs one side scored in one phase.
int game_record_phase_runs(const RecordPhase* phase, int side);

int game_record_current_runs(const GameRecord* record, const Scoreboard* scoreboard, int side);

// For the line score, periods 0, 1 and 2 stand alone; slot 3 is the contest as a whole.
int game_record_completed_runs(const GameRecord* record, int score_slot, int side);

typedef enum {
    RECORD_ROLE_UNPLAYED,
    RECORD_ROLE_JOKER,
    RECORD_ROLE_BATTING,
    RECORD_ROLE_FIELDING,
} RecordPlayerRole;

RecordPlayerRole game_record_final_role(const GameRecord* record, int side, int slot);

#endif /* GAME_RECORD_H */
