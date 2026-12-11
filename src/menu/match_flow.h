#ifndef MATCH_FLOW_H
#define MATCH_FLOW_H

// Why a match is being set up decides the screens it passes through: a quick match, a home-run contest, a
// season fixture, and the three pauses inside a match (between periods, before a super inning, before a
// contest round). Each flow is one row of a table (match_flow.c). The router (main_menu.c) shows its steps in
// order; these pure functions walk the table, and know which steps someone plays.
//
// A step that serves a team is played by that team's human. When the AI plays the team, the step is applied
// without being shown, going forward, and stepped over, going back.

#include "game_setup.h"
#include "menu_types.h"

#define MATCH_FLOW_MAX_STEPS 5

typedef struct {
    MenuStage screen;
    int team; // the team slot (0 or 1) on a team's screen; -1 on a screen both teams share
} MatchFlowStep;

typedef struct {
    MatchFlowStep steps[MATCH_FLOW_MAX_STEPS];
    int count; // counted by the compiler from `steps`
    int toss; // 1: its hutunkeitto tosses the bat; 0: the opening toss's winner chooses again (§11)
    GameMode game_mode; // how a match this flow starts is played
    GameLaunchType launch; // what the last step starts: a new match, or the rest of the one in progress
    MenuStage leave_to; // a new match's flow only: where Back from its first played step leads
} MatchFlowSpec;

const MatchFlowSpec* match_flow_spec(MatchFlow flow);

// Whether someone plays `step`: a shared screen always; a team's screen when a human controls that team.
int match_flow_step_is_played(MatchFlowStep step, const GameSetup* setup);

// The nearest played step before `step`, or -1 when no step before it is played.
int match_flow_played_before(MatchFlow flow, int step, const GameSetup* setup);

// Whether Back from the first played step leaves the flow: a new match can be backed out of before its first
// pitch; a match under way cannot be unplayed.
int match_flow_can_leave(MatchFlow flow);

// Whether Back from `step` goes somewhere: to a played step before it, or out of the flow.
int match_flow_has_back(MatchFlow flow, int step, const GameSetup* setup);

#endif /* MATCH_FLOW_H */
