#ifndef TICK_OUTPUTS_H
#define TICK_OUTPUTS_H

#include <stdbool.h>
#include "foundation.h"
#include "intents.h"
#include "player_events.h"
#include "rules_state.h"

#define TICK_REFUSALS_MAX 8

typedef enum {
    REFUSAL_SIDE_BATTING = 0,
    REFUSAL_SIDE_CATCHING = 1,
} RefusalSide;

typedef struct _TickRefusal {
    RuleId rule;
    RefusalSide side;
} TickRefusal;

// Permission refusals recorded by the INGEST gate during one tick. An output of the tick, never World
// state, so whether the client renders a hint from it can never affect simulation determinism.
typedef struct _TickRefusals {
    TickRefusal items[TICK_REFUSALS_MAX];
    int count;
} TickRefusals;

typedef struct _PlayerTickFacts {
    PlayerActivityEvents activity;
    bool holds_ball;
    bool throw_recovering;
    bool wears_glove;
} PlayerTickFacts;

// What the tick hands out rather than keeps: the sound to play and the announcement to show, for the
// client; the screen a period's end asks for and how the match ended, for the session. None of it is World
// state, so whether anybody consumed it can never reach a future frame.

// A walk onto a fresh half-inning ended this tick, walked or skipped, and play begins: the match's first half-inning,
// or play resuming after a break.
typedef enum { FIELD_ENTRY_NONE = 0, FIELD_ENTRY_MATCH_BEGINS = 1, FIELD_ENTRY_PLAY_RESUMES = 2 } FieldEntry;

// The verdicts the referee reached this tick, by whistle (§48), hand, or banner, each true at most once a
// verdict on the tick it is reached. Every simultaneous verdict is preserved independently so the HUD can
// show them all and the whistle can apply §48's priority without overwriting one ruling with another.
typedef struct _RefereeVerdicts {
    bool reached_base_safely; // ehtiminen: a runner reached a field base and holds it (shown by hand, not whistled)
    bool catch_confirmed; // koppi: a batted ball's catch stands, whether or not it wounded anybody
    bool illegal_hit; // laiton: a batted ball was ruled illegal
    bool burn; // palo: a batter or a runner was burnt
    bool wound; // haava: a runner was wounded by a confirmed catch
    bool run_scored; // juoksu: a regular or run-of-honor run scored
    bool two_runs_scored; // kaksi juoksua: 3-wrong contest walk scored both runner and batter
    bool decisive_run; // ratkaisujuoksu: a walk-off / period-clinching run scored
    bool strike; // suora: unswung pitch landed on the plate
    bool ball; // väärä: unswung pitch missed the plate
    bool delay_warning; // huomautus (§22): warning for pointless between-pitch throws (heittely)
    bool next_pair; // seuraava pari: home-run contest pair concluded
    bool half_inning_over; // vuoronvaihto: the half-inning is over
    bool match_over; // peli päättyy: the half-inning that is over ends the match
} RefereeVerdicts;

// Facts that a final snapshot cannot recover: a pitch's release, the bat meeting the ball and a catch
// can each be followed by a reset in the same tick, and a player's activity by its end. No view state
// or rendering commands.
typedef struct _TickFacts {
    bool pitch_released;
    bool bat_met_ball; // the swing made contact this tick
    bool ball_caught; // a fielder took the ball into his glove this tick
    bool ball_bounced_ground; // a loose ball bounced on the ground this tick
    bool ball_bounced_wall; // a loose ball bounced off a board, kick-wall, or outer stadium obstacle this tick
    bool ball_splashed_lake; // an over-the-fence ball disappeared into the lake this tick
    bool world_reset;
    bool return_completed_smoothly; // world_reset concluded a walked (unskipped) dead-ball return
    FieldEntry field_entered;
    RefereeVerdicts verdicts;
    PlayerTickFacts simulated_players[TOTAL_PLAYERS];
    PlayerTickFacts enforced_players[TOTAL_PLAYERS];
} TickFacts;

typedef enum {
    EVENT_NONE = 0,
    EVENT_OUT = 1,
    EVENT_WOUNDED = 2,
    EVENT_RUN_SCORED = 3,
    EVENT_OUT_OF_BOUNDS = 4,
    EVENT_STRIKE = 5,
    EVENT_BALL = 6,
    EVENT_INNING_ENDING = 7,
    EVENT_NEXT_PAIR = 8,
    EVENT_TWO_RUNS_SCORED = 9,
    EVENT_DECISIVE_RUN = 10,
    EVENT_MATCH_ENDING = 11, // the half-inning that ends also ends the match, and no run decided it
    EVENT_DELAY_WARNING = 12 // §22: warning (huomautus) for repeated fruitless between-pitch throws
} GameEventType;

// Which screen the program is on; the tick may ask for another (a period or the match ending).
typedef enum { SCREEN_LOADING, SCREEN_MAIN_MENU, SCREEN_GAME } ScreenState;

// How a match ended, written by ENFORCE when it ends and read by the game-over screen.
typedef struct _GameConclusion {
    int winner; // Match slot index (0 or 1)
    int team_ids[2]; // Roster indices into StateInfo.match_rosters (value - 1)
    int final_period; // The scoreboard period the match ended in; screens name it through match_phase_of
    int standalone_contest; // 1 when the match started directly as a standalone home-run contest
    GameRecord record; // the game's record as the referee kept it, to its last run
} GameConclusion;

#endif /* TICK_OUTPUTS_H */
