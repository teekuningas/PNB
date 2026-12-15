#include "test_helpers.h"
#include "all_unit.h"
#include "rules_situation.h"
#include <string.h>

static void set_runner(MatchSession* match, int slot, BaseID base, PlayerUnitState state)
{
    const int pid = team_player_id(match->batting_team, slot);
    match->players[pid].batting.presence.base_id = base;
    match->players[pid].batting.presence.state = state;
}

int test_rules_situation_ajolahto_and_scoring_threat(void)
{
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    match.batting_team = 0;

    ASSERT_TRUE(!has_scoring_threat(&match), "empty bases have no scoring threat");
    ASSERT_TRUE(!is_ajolahto(&match), "empty bases are not ajolähtö");

    // Place runners on 1st and 2nd — still no scoring threat or ajolähtö.
    set_runner(&match, 0, BASE_FIRST, PLAYER_STATE_ON_BASE);
    set_runner(&match, 1, BASE_SECOND, PLAYER_STATE_LEADING);
    ASSERT_TRUE(!has_scoring_threat(&match), "runners on 1st and 2nd only do not threaten 3rd");
    ASSERT_TRUE(!is_ajolahto(&match), "1st and 2nd without 3rd is not ajolähtö");

    // Out/wounded/idle player at 3rd does NOT count as an active runner.
    set_runner(&match, 2, BASE_THIRD, PLAYER_STATE_OUT);
    ASSERT_TRUE(!has_scoring_threat(&match), "an out player at 3rd is not a scoring threat");
    ASSERT_TRUE(!is_ajolahto(&match), "an out player at 3rd does not complete ajolähtö");

    // Active runner at 3rd completes both scoring threat and §40 ajolähtö.
    set_runner(&match, 2, BASE_THIRD, PLAYER_STATE_ON_BASE);
    ASSERT_TRUE(has_scoring_threat(&match), "active runner on 3rd creates scoring threat");
    ASSERT_TRUE(is_ajolahto(&match), "active runners on 1st, 2nd, and 3rd form §40 ajolähtö");

    // Works identically when Team 1 is batting (permanent IDs 12..23).
    memset(&match, 0, sizeof(match));
    match.batting_team = 1;
    set_runner(&match, 3, BASE_FIRST, PLAYER_STATE_RUNNING);
    set_runner(&match, 4, BASE_SECOND, PLAYER_STATE_ADVANCING_FREELY);
    set_runner(&match, 5, BASE_THIRD, PLAYER_STATE_LEADING);
    ASSERT_TRUE(has_scoring_threat(&match), "team 1 runner on 3rd creates scoring threat");
    ASSERT_TRUE(is_ajolahto(&match), "team 1 bases loaded forms §40 ajolähtö");

    return TEST_PASSED;
}

int test_rules_situation_decisive_moment_and_pitch_hush(void)
{
    GameRulesState rules;
    memset(&rules, 0, sizeof(rules));
    rules.scoreboard.half_innings_in_period = 4;

    // Period 0, early inning, tied -> not yet decisive.
    rules.scoreboard.period = 0;
    rules.scoreboard.inning = 1;
    rules.scoreboard.teams[0].runs = 2;
    rules.scoreboard.teams[1].runs = 2;
    ASSERT_TRUE(!is_decisive_moment(&rules), "early tied inning is not a decisive moment");

    // Period 0, final half-inning (inning 3), separated by 1 run -> decisive.
    rules.scoreboard.inning = 3;
    rules.scoreboard.teams[0].runs = 3;
    rules.scoreboard.teams[1].runs = 2;
    ASSERT_TRUE(is_decisive_moment(&rules), "final half-inning of Period 1 within 1 run is decisive");

    // Blowout in final half-inning -> not decisive.
    rules.scoreboard.teams[0].runs = 7;
    rules.scoreboard.teams[1].runs = 2;
    ASSERT_TRUE(!is_decisive_moment(&rules), "final half-inning with 5-run gap is not decisive");

    // Period 1 final half-inning (inning 7), tied -> decisive.
    rules.scoreboard.period = 1;
    rules.scoreboard.inning = 7;
    rules.scoreboard.teams[0].runs = 4;
    rules.scoreboard.teams[1].runs = 4;
    ASSERT_TRUE(is_decisive_moment(&rules), "tied final half-inning of Period 2 is decisive");

    // Super inning & home-run contest are always decisive.
    rules.scoreboard.period = 2;
    rules.scoreboard.inning = 8;
    rules.scoreboard.teams[0].runs = 0;
    rules.scoreboard.teams[1].runs = 3;
    ASSERT_TRUE(is_decisive_moment(&rules), "super inning is always decisive");

    rules.scoreboard.period = 4;
    ASSERT_TRUE(is_decisive_moment(&rules), "home-run contest is always decisive");

    // Pitch hush: active during lukkari windup or rising/falling pitch, never during dead-ball returns.
    static MatchSession match;
    memset(&match, 0, sizeof(match));
    ASSERT_TRUE(!is_pitch_hush_active(&match), "idle live play has no pitch hush");

    match.catching_action.kind = CATCHING_ACTION_PITCHING;
    ASSERT_TRUE(is_pitch_hush_active(&match), "pitch windup activates pitch hush");

    match.catching_action.kind = CATCHING_ACTION_NONE;
    match.ball.pitch_in_flight = 1;
    ASSERT_TRUE(is_pitch_hush_active(&match), "pitched ball in flight sustains pitch hush");

    match.return_play.kind = RETURN_FOUL;
    ASSERT_TRUE(!is_pitch_hush_active(&match), "dead-ball return suppresses pitch hush");

    return TEST_PASSED;
}
