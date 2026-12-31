#include "match_flow.h"

#include "player_utils.h"
#include <stddef.h>

#define SHARED -1

// A row's steps, counted by the compiler so the count can never disagree with them.
#define STEPS(...)                                                                                                     \
    .steps = {__VA_ARGS__}, .count = (int)(sizeof((MatchFlowStep[]){__VA_ARGS__}) / sizeof(MatchFlowStep))

// The match setup flows. Read a row left to right: the screens a match passes through before its first pitch
// (or before play resumes), what the last one starts, and, for a new match, where Back from the first of them
// leads. A flow that resumes a match under way names no way out: the match cannot be unplayed.
static const MatchFlowSpec FLOWS[MATCH_FLOW_COUNT] = {
    [MATCH_FLOW_QUICK_MATCH] =
        {
            STEPS(
                {MENU_STAGE_MATCHUP, SHARED}, {MENU_STAGE_SIDE_SELECT, SHARED}, {MENU_STAGE_BATTING_ORDER, 0},
                {MENU_STAGE_BATTING_ORDER, 1}, {MENU_STAGE_HUTUNKEITTO, SHARED}
            ),
            .toss = 1,
            .game_mode = GAME_MODE_NORMAL,
            .launch = GAME_LAUNCH_NEW,
            .leave_to = MENU_STAGE_FRONT,
        },
    [MATCH_FLOW_CONTEST] =
        {
            STEPS(
                {MENU_STAGE_MATCHUP, SHARED}, {MENU_STAGE_SIDE_SELECT, SHARED}, {MENU_STAGE_CONTEST_LINE_UP, 0},
                {MENU_STAGE_CONTEST_LINE_UP, 1}, {MENU_STAGE_HUTUNKEITTO, SHARED}
            ),
            .toss = 1,
            .game_mode = GAME_MODE_HOMERUN_CONTEST,
            .launch = GAME_LAUNCH_NEW,
            .leave_to = MENU_STAGE_FRONT,
        },
    [MATCH_FLOW_SEASON_FIXTURE] =
        {
            STEPS(
                {MENU_STAGE_SIDE_SELECT, SHARED}, {MENU_STAGE_BATTING_ORDER, 0}, {MENU_STAGE_BATTING_ORDER, 1},
                {MENU_STAGE_HUTUNKEITTO, SHARED}
            ),
            .toss = 1,
            .game_mode = GAME_MODE_NORMAL,
            .launch = GAME_LAUNCH_NEW,
            .leave_to = MENU_STAGE_SEASON,
        },
    [MATCH_FLOW_BETWEEN_PERIODS] =
        {
            STEPS({MENU_STAGE_PERIOD_SUMMARY, SHARED}, {MENU_STAGE_BATTING_ORDER, 0}, {MENU_STAGE_BATTING_ORDER, 1}),
            .toss = 0,
            .game_mode = GAME_MODE_NORMAL,
            .launch = GAME_LAUNCH_RETURN_INTER_PERIOD,
        },
    [MATCH_FLOW_SUPER_INNING] =
        {
            STEPS(
                {MENU_STAGE_PERIOD_SUMMARY, SHARED}, {MENU_STAGE_BATTING_ORDER, 0}, {MENU_STAGE_BATTING_ORDER, 1},
                {MENU_STAGE_HUTUNKEITTO, SHARED}
            ),
            .toss = 0,
            .game_mode = GAME_MODE_SUPER_INNING,
            .launch = GAME_LAUNCH_RETURN_SUPER_INNING,
        },
    [MATCH_FLOW_CONTEST_ROUND] = {
        STEPS({MENU_STAGE_PERIOD_SUMMARY, SHARED}, {MENU_STAGE_CONTEST_LINE_UP, 0}, {MENU_STAGE_CONTEST_LINE_UP, 1}),
        .toss = 0,
        .game_mode = GAME_MODE_HOMERUN_CONTEST,
        .launch = GAME_LAUNCH_RETURN_HOMERUN_CONTEST,
    },
};

const MatchFlowSpec* match_flow_spec(MatchFlow flow)
{
    if ((int)flow < 0 || flow >= MATCH_FLOW_COUNT) return &FLOWS[MATCH_FLOW_QUICK_MATCH];
    return &FLOWS[flow];
}

int match_flow_step_is_played(MatchFlowStep step, const GameSetup* setup)
{
    if (setup == NULL) return 1;
    if (step.screen == MENU_STAGE_PERIOD_SUMMARY && team_is_ai(setup->teams[0].control) &&
        team_is_ai(setup->teams[1].control)) {
        return 0;
    }
    if (step.team == SHARED) return 1;
    return !team_is_ai(setup->teams[step.team].control);
}

int match_flow_played_before(MatchFlow flow, int step, const GameSetup* setup)
{
    const MatchFlowSpec* spec = match_flow_spec(flow);
    for (int s = step - 1; s >= 0; s--) {
        if (s < spec->count && match_flow_step_is_played(spec->steps[s], setup)) return s;
    }
    return -1;
}

int match_flow_can_leave(MatchFlow flow)
{
    return match_flow_spec(flow)->launch == GAME_LAUNCH_NEW;
}

int match_flow_has_back(MatchFlow flow, int step, const GameSetup* setup)
{
    return match_flow_played_before(flow, step, setup) >= 0 || match_flow_can_leave(flow);
}
