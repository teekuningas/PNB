#ifndef TICK_OUTPUTS_H
#define TICK_OUTPUTS_H

#include <stdbool.h>
#include "foundation.h"
#include "intents.h"
#include "player_events.h"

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
} PlayerTickFacts;

// What the tick hands out rather than keeps: the sound to play and the announcement to show, for the
// client; the screen a period's end asks for and how the match ended, for the session. None of it is World
// state, so whether anybody consumed it can never reach a future frame.

// Absence of a controller does not mean every runner from third has resolved: a live runner may
// have lost safety there.
typedef enum { THIRD_NO_CONTROLLER, THIRD_CONTROLLER_ON_BASE, THIRD_CONTROLLER_OFF_BASE } ThirdBaseControl;

// Facts that a final snapshot cannot recover: route starts and pitch release can be followed by
// arrivals or resets in the same tick. Base control is observed before ADJUDICATE; enforcement
// can start another route after game flow has advanced. No view state or rendering commands.
typedef struct _TickFacts {
    bool pitch_released;
    bool bat_met_ball; // the swing made contact this tick
    bool ball_caught; // a fielder took the ball into his glove this tick
    bool homeward_run_started;
    bool ball_home;
    ThirdBaseControl third_base_control;
    bool world_reset;
    bool enforcement_completed;
    bool homeward_run_started_in_enforcement;
    PlayerTickFacts simulated_players[PLAYERS_IN_TEAM * 2 + JOKER_COUNT];
    PlayerTickFacts enforced_players[PLAYERS_IN_TEAM * 2 + JOKER_COUNT];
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
    EVENT_DECISIVE_RUN = 10
} GameEventType;

// Which screen the program is on; the tick may ask for another (a period or the match ending).
typedef enum { SCREEN_LOADING, SCREEN_MAIN_MENU, SCREEN_GAME } ScreenState;

// Client/session-observed per-player offensive statistics for one match (regulation + super inning,
// excluding home-run contest per official Superpesis rules). Indexed by [team_slot 0..1][roster_idx 0..11].
// Never World state and never read by the simulation engine.
typedef struct _MatchPlayerStats {
    int kunnarit[2][PLAYERS_IN_TEAM + JOKER_COUNT];
    int tavalliset[2][PLAYERS_IN_TEAM + JOKER_COUNT];
    int tuodut[2][PLAYERS_IN_TEAM + JOKER_COUNT];
} MatchPlayerStats;

// How a match ended, written by ENFORCE when it ends and read by the game-over screen.
typedef struct _GameConclusion {
    int winner; // Match slot index (0 or 1)
    int team_ids[2]; // Roster indices into StateInfo.match_rosters (value - 1)
    int period0_runs[2];
    int period1_runs[2];
    int period2_runs[2];
    int period3_runs[2];
    int final_period; // The scoreboard period the match ended in; screens name it through match_phase_of
    int standalone_contest; // 1 when the match started directly as a standalone home-run contest
    MatchPlayerStats player_stats;
} GameConclusion;

#endif /* TICK_OUTPUTS_H */
