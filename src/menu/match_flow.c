#include "match_flow.h"

#include "player_utils.h"
#include <stddef.h>

#define SHARED -1

// The match setup flows. Read a row left to right: the screens a match passes through before its first pitch
// (or before play resumes), where Back from the first of them leads, and what the last one starts.
static const MatchFlowSpec FLOWS[MATCH_FLOW_COUNT] = {
    [MATCH_FLOW_QUICK_MATCH] =
        {
            .steps =
                {
                    {MENU_STAGE_MATCHUP, SHARED},
                    {MENU_STAGE_SIDE_SELECT, SHARED},
                    {MENU_STAGE_BATTING_ORDER, 0},
                    {MENU_STAGE_BATTING_ORDER, 1},
                    {MENU_STAGE_HUTUNKEITTO, SHARED},
                },
            .count = 5,
            .can_leave = 1,
            .leave_to = MENU_STAGE_FRONT,
            .toss = 1,
            .game_mode = GAME_MODE_NORMAL,
            .launch = GAME_LAUNCH_NEW,
        },
    [MATCH_FLOW_CONTEST] =
        {
            .steps =
                {
                    {MENU_STAGE_MATCHUP, SHARED},
                    {MENU_STAGE_SIDE_SELECT, SHARED},
                    {MENU_STAGE_CONTEST_LINE_UP, 0},
                    {MENU_STAGE_CONTEST_LINE_UP, 1},
                    {MENU_STAGE_HUTUNKEITTO, SHARED},
                },
            .count = 5,
            .can_leave = 1,
            .leave_to = MENU_STAGE_FRONT,
            .toss = 1,
            .game_mode = GAME_MODE_HOMERUN_CONTEST,
            .launch = GAME_LAUNCH_NEW,
        },
    [MATCH_FLOW_SEASON_FIXTURE] =
        {
            .steps =
                {
                    {MENU_STAGE_BATTING_ORDER, 0},
                    {MENU_STAGE_BATTING_ORDER, 1},
                    {MENU_STAGE_HUTUNKEITTO, SHARED},
                },
            .count = 3,
            .can_leave = 1,
            .leave_to = MENU_STAGE_SEASON,
            .toss = 1,
            .game_mode = GAME_MODE_NORMAL,
            .launch = GAME_LAUNCH_NEW,
        },
    [MATCH_FLOW_BETWEEN_PERIODS] =
        {
            .steps =
                {
                    {MENU_STAGE_PERIOD_SUMMARY, SHARED},
                    {MENU_STAGE_BATTING_ORDER, 0},
                    {MENU_STAGE_BATTING_ORDER, 1},
                },
            .count = 3,
            .can_leave = 0,
            .leave_to = MENU_STAGE_FRONT,
            .toss = 0,
            .game_mode = GAME_MODE_NORMAL,
            .launch = GAME_LAUNCH_RETURN_INTER_PERIOD,
        },
    [MATCH_FLOW_SUPER_INNING] =
        {
            .steps =
                {
                    {MENU_STAGE_PERIOD_SUMMARY, SHARED},
                    {MENU_STAGE_BATTING_ORDER, 0},
                    {MENU_STAGE_BATTING_ORDER, 1},
                    {MENU_STAGE_HUTUNKEITTO, SHARED},
                },
            .count = 4,
            .can_leave = 0,
            .leave_to = MENU_STAGE_FRONT,
            .toss = 0,
            .game_mode = GAME_MODE_SUPER_INNING,
            .launch = GAME_LAUNCH_RETURN_SUPER_INNING,
        },
    [MATCH_FLOW_CONTEST_ROUND] = {
        .steps =
            {
                {MENU_STAGE_PERIOD_SUMMARY, SHARED},
                {MENU_STAGE_CONTEST_LINE_UP, 0},
                {MENU_STAGE_CONTEST_LINE_UP, 1},
            },
        .count = 3,
        .can_leave = 0,
        .leave_to = MENU_STAGE_FRONT,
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
    if (step.team == SHARED || setup == NULL) return 1;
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

int match_flow_has_back(MatchFlow flow, int step, const GameSetup* setup)
{
    return match_flow_played_before(flow, step, setup) >= 0 || match_flow_spec(flow)->can_leave;
}
