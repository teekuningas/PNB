#include "test_helpers.h"
#include "actions/batting_system.h"
#include "client_input.h"
#include "actions_pure/swing_geometry.h"
#include "fixtures.h"
#include "intent_channel.h"
#include "scripted_harness.h"
#include <stdio.h>
#include "key_states.h"
#include "world.h"
#include "rules_pure/player_utils.h"

/*
 * Scripted-human BASE-RUN behavioral test (the harness's first real customer — the base-running slice
 * is now stable, so it is knighted, per "testing is knighting").
 *
 * It proves the human input→intent mapping the slice introduced (action_invocations.c +
 * actualize.c's base_run): a SINGLE base-run tap = RUN_FORWARD ("arm / lead"), a DOUBLE tap = a
 * RUN_COMMIT ("run now"). The sharp behavioral difference is on the batter: with the ball live (a pitch
 * in the air, half_inning.batter_may_leave_home == 1), a lone tap only ARMS the batter — they keep standing — while a
 * double tap makes them break for first (the steal the user reported as broken before this mapping
 * existed). Driven entirely through the real action_invocations via scripted KeyStates.
 */

#define HUMAN_PAD CONTROL_PLAYER_1 /* batting team (team 0) is the human */

// Tick until the AI fielding side has put a pitch in the air (the ball is live for the batter).
static int tick_until_ball_live(ScriptedGame* g, int budget)
{
    for (int i = 0; i < budget; i++) {
        scripted_tick(g);
        if (scripted_state(g)->rules->half_inning.batter_may_leave_home == 1) return 1;
    }
    return 0;
}

// Boot a human-batting vs AI-fielding game and get a chosen batter standing in with the ball live.
// Returns the active batter index, or -1 on setup failure.
static int setup_live_batter(ScriptedGame* g)
{
    if (!scripted_tick_until_batter_decision(g, 1500)) return -1;
    scripted_tap(g, HUMAN_PAD, KEY_1); // cycle to a concrete batter
    scripted_tap(g, HUMAN_PAD, KEY_2); // accept it
    if (!tick_until_ball_live(g, 4000)) return -1;
    return get_active_batter_index(scripted_match(g));
}

// 1. A single tap only ARMS the batter — with the ball live they do NOT start running.
int test_scripted_single_tap_does_not_run_batter(void)
{
    ScriptedGame* g = scripted_create(0, 1, HUMAN_PAD, CONTROL_AI, 0xB00B5E01u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");

    int bi = setup_live_batter(g);
    ASSERT(bi >= 0, "could not get a live batter (selection / AI pitch never happened)");
    ASSERT_EQ(
        PLAYER_STATE_AT_BAT, (int)scripted_match(g)->players[bi].batting.presence.state, "batter should be AT_BAT"
    );

    scripted_tap(g, HUMAN_PAD, KEY_DOWN); // single tap on the home/first key
    scripted_run(g, 5);

    // Armed, not committed: the batter is still at bat and not going forward.
    int going = scripted_match(g)->players[bi].path.going_forward;
    int state = (int)scripted_match(g)->players[bi].batting.presence.state;
    int failed = scripted_failed(g);
    char reason[SIM_FAIL_REASON_LEN];
    snprintf(reason, sizeof(reason), "%s", scripted_fail_reason(g));
    scripted_destroy(g);

    ASSERT(!failed, reason);
    ASSERT_EQ(0, going, "a single tap must only ARM the batter, never start them running");
    ASSERT_EQ(PLAYER_STATE_AT_BAT, state, "single-tapped batter should remain AT_BAT");
    return TEST_PASSED;
}

// 2. A double tap COMMITS the batter — with the ball live they break for first (the steal).
int test_scripted_double_tap_runs_batter(void)
{
    ScriptedGame* g = scripted_create(0, 1, HUMAN_PAD, CONTROL_AI, 0xB00B5E02u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");

    int bi = setup_live_batter(g);
    ASSERT(bi >= 0, "could not get a live batter (selection / AI pitch never happened)");

    // Double tap within the press window: first release arms, second release commits.
    scripted_tap(g, HUMAN_PAD, KEY_DOWN);
    scripted_tap(g, HUMAN_PAD, KEY_DOWN);
    scripted_run(g, 5);

    // Committed: run_to_next_base(BASE_HOME) set the batter going forward and stopped the at-bat.
    int going = scripted_match(g)->players[bi].path.going_forward;
    int cycle_open = batting_cycle_is_open(&scripted_match(g)->at_bat);
    int failed = scripted_failed(g);
    char reason[SIM_FAIL_REASON_LEN];
    snprintf(reason, sizeof(reason), "%s", scripted_fail_reason(g));
    scripted_destroy(g);

    ASSERT(!failed, reason);
    ASSERT_EQ(1, going, "a double tap must COMMIT the batter to run toward first (the steal)");
    ASSERT_EQ(0, cycle_open, "committing the batter to run must end the at-bat");
    return TEST_PASSED;
}

// 3. §32: a double tap BEFORE the first pitch is refused by the INGEST gate (while single tap still arms).
int test_scripted_double_tap_before_first_pitch_does_not_run_batter(void)
{
    // Both teams human so the pitcher never pitches while we test the pre-pitch window.
    ScriptedGame* g = scripted_create(0, 1, CONTROL_PLAYER_1, CONTROL_PLAYER_2, 0xB00B5E03u);
    ASSERT_NOT_NULL(g, "scripted_create returned NULL");

    ASSERT(scripted_tick_until_batter_decision(g, 1500), "batter decision never opened");
    scripted_tap(g, CONTROL_PLAYER_1, KEY_1);
    scripted_tap(g, CONTROL_PLAYER_1, KEY_2);

    int ready = 0;
    for (int i = 0; i < 600; i++) {
        scripted_tick(g);
        if (batter_stands_ready(&scripted_match(g)->at_bat)) {
            ready = 1;
            break;
        }
    }
    ASSERT(ready, "batter never arrived at the plate");
    int bi = get_active_batter_index(scripted_match(g));
    ASSERT(bi >= 0, "active batter should exist");
    ASSERT_EQ(0, scripted_state(g)->rules->half_inning.batter_may_leave_home, "§32 right must be 0 before first pitch");

    // Double tap KEY_DOWN: first tap arms (RUN_FORWARD, allowed), second tap emits RUN_COMMIT (refused by §32).
    scripted_tap(g, CONTROL_PLAYER_1, KEY_DOWN);
    scripted_tap(g, CONTROL_PLAYER_1, KEY_DOWN);
    scripted_run(g, 10);

    int armed = scripted_match(g)->runner_commitments.armed[BASE_HOME];
    int going = scripted_match(g)->players[bi].path.going_forward;
    int state = (int)scripted_match(g)->players[bi].batting.presence.state;
    int cycle_open = batting_cycle_is_open(&scripted_match(g)->at_bat);
    int failed = scripted_failed(g);
    char reason[SIM_FAIL_REASON_LEN];
    snprintf(reason, sizeof(reason), "%s", scripted_fail_reason(g));
    scripted_destroy(g);

    ASSERT(!failed, reason);
    ASSERT_EQ(1, armed, "first tap of double-tap still arms the batter before first pitch");
    ASSERT_EQ(0, going, "§32 must refuse RUN_COMMIT before first pitch");
    ASSERT_EQ(PLAYER_STATE_AT_BAT, state, "batter must remain AT_BAT before first pitch");
    ASSERT_EQ(1, cycle_open, "batting cycle must stay open when RUN_COMMIT is refused");
    return TEST_PASSED;
}

// 4. Slow second tap on 3rd base (or home) disarms a settled armed runner cleanly, while a fast
//    double-tap still commits RUN_COMMIT immediately.
int test_scripted_slow_second_tap_disarms_settled_runner(void)
{
    GameSetup setup;
    fixture_create_homerun_contest(&setup, 0, 1, CONTROL_PLAYER_1, CONTROL_PLAYER_2);
    ScriptedGame* g = scripted_create_from_setup(&setup, 0xB00B5E04u);
    ASSERT_NOT_NULL(g, "scripted_create_from_setup returned NULL");

    MatchSession* m = scripted_match(g);
    int runner = scripted_state(g)->rules->scoreboard.teams[0].batter_runner_indices[1][0];
    scripted_run(g, 10);

    // First tap on KEY_UP arms 3rd base (no physical lead off 3rd — runner stays settled ON_BASE).
    scripted_tap(g, CONTROL_PLAYER_1, KEY_UP);
    ASSERT_EQ(1, m->runner_commitments.armed[BASE_THIRD], "first KEY_UP tap arms third base");
    ASSERT_EQ((int)PLAYER_STATE_ON_BASE, (int)m->players[runner].batting.presence.state, "runner stays settled on 3rd");

    // Wait past the double-press window, then tap KEY_UP again -> must send RUN_BACK and disarm!
    scripted_run(g, 30);
    ASSERT_EQ(0, scripted_state(g)->client_input->run_press_window[BASE_THIRD], "double-press window expired");
    scripted_tap(g, CONTROL_PLAYER_1, KEY_UP);
    ASSERT_EQ(0, m->runner_commitments.armed[BASE_THIRD], "slow second KEY_UP tap disarms third base");
    ASSERT_EQ(0, m->players[runner].path.going_forward, "disarming must not start a run");

    // Fast double-tap KEY_UP from an armed 3rd-base runner still commits an immediate run home.
    scripted_run(g, 30);
    scripted_tap(g, CONTROL_PLAYER_1, KEY_UP);
    ASSERT_EQ(1, m->runner_commitments.armed[BASE_THIRD], "re-arm third base before double-tap");
    scripted_run(g, 30);
    scripted_tap(g, CONTROL_PLAYER_1, KEY_UP);
    scripted_tap(g, CONTROL_PLAYER_1, KEY_UP);
    scripted_run(g, 4);
    int going = m->players[runner].path.going_forward;
    int failed = scripted_failed(g);
    char reason[SIM_FAIL_REASON_LEN];
    snprintf(reason, sizeof(reason), "%s", scripted_fail_reason(g));
    scripted_destroy(g);

    ASSERT(!failed, reason);
    ASSERT_EQ(1, going, "fast double-tap KEY_UP from armed state still commits run immediately");

    // Also verify arm -> slow disarm toggle for a settled batter at BASE_HOME in normal play.
    ScriptedGame* g2 = scripted_create(0, 1, CONTROL_PLAYER_1, CONTROL_PLAYER_2, 0xB00B5E05u);
    ASSERT_NOT_NULL(g2, "scripted_create returned NULL");
    ASSERT(scripted_tick_until_batter_decision(g2, 1500), "batter decision never opened");
    scripted_tap(g2, CONTROL_PLAYER_1, KEY_2);
    int ready = 0;
    for (int i = 0; i < 600; i++) {
        scripted_tick(g2);
        if (batter_stands_ready(&scripted_match(g2)->at_bat)) {
            ready = 1;
            break;
        }
    }
    ASSERT(ready, "batter never arrived at the plate");
    scripted_tap(g2, CONTROL_PLAYER_1, KEY_DOWN);
    ASSERT_EQ(1, scripted_match(g2)->runner_commitments.armed[BASE_HOME], "first KEY_DOWN tap arms batter at home");
    scripted_run(g2, 30);
    scripted_tap(g2, CONTROL_PLAYER_1, KEY_DOWN);
    ASSERT_EQ(0, scripted_match(g2)->runner_commitments.armed[BASE_HOME], "slow second KEY_DOWN tap disarms home");
    int failed2 = scripted_failed(g2);
    snprintf(reason, sizeof(reason), "%s", scripted_fail_reason(g2));
    scripted_destroy(g2);

    ASSERT(!failed2, reason);
    return TEST_PASSED;
}

// 5. A base runner told once while the pitch is in the air goes on the hit. With no hit his order lapses, on both sides
//    of the seam: he stands through the next pitch, and the next tap is a fresh order, not the taking back of an old
//    one.
int test_scripted_tap_during_the_pitch_waits_for_the_hit(void)
{
    char reason[SIM_FAIL_REASON_LEN];
    for (int swings = 0; swings < 2; swings++) {
        GameSetup setup;
        fixture_create_homerun_contest(&setup, 0, 1, CONTROL_PLAYER_1, CONTROL_AI);
        ScriptedGame* g = scripted_create_from_setup(&setup, 0xB00B5E04u);
        ASSERT_NOT_NULL(g, "scripted_create_from_setup returned NULL");
        MatchSession* m = scripted_match(g);
        StateInfo* st = scripted_state(g);
        const PlayerInfo* runner = &m->players[st->rules->scoreboard.teams[0].batter_runner_indices[1][0]];
        const ClientInputState* mine = st->client_input;

        for (int i = 0; i < 4000 && !m->ball.pitch_in_flight; i++)
            scripted_tick(g);
        ASSERT_EQ(1, m->ball.pitch_in_flight, "the AI pitches");
        scripted_run(g, 10);
        scripted_tap(g, HUMAN_PAD, KEY_UP);
        ASSERT_EQ(1, m->runner_commitments.armed[BASE_THIRD], "a tap during the pitch is an order");
        ASSERT_EQ((int)PLAYER_STATE_ON_BASE, (int)runner->batting.presence.state, "and he waits for his cue");
        if (swings) {
            intent_push(
                &st->channels.batting, (IntentMessage){.kind = INTENT_SWING_POWER, .as.swing_power = {.power = 0.8f}}
            );
            intent_push(
                &st->channels.batting,
                (IntentMessage){.kind = INTENT_SWING_VERTICAL, .as.swing_vertical = {.vertical = SWING_VERTICAL_FOCAL}}
            );
        }
        for (int i = 0; i < 600 && m->ball.pitch_in_flight; i++) {
            ASSERT_EQ(0, runner->path.going_forward, "he stands while the ball is in the air");
            scripted_tick(g);
        }
        ASSERT_EQ(swings, st->tick_facts.bat_met_ball, "setup: the flight ends on the bat, or unhit");
        ASSERT_EQ(swings, runner->path.going_forward, "he goes on the hit, and only on a hit");
        ASSERT_EQ(0, m->runner_commitments.armed[BASE_THIRD], "either way the order is spent");
        if (!swings) {
            scripted_tick(g);
            ASSERT_EQ(-1, mine->run_armed_player[BASE_THIRD], "and the hand that gave it knows");
            for (int i = 0; i < 4000 && !m->ball.pitch_in_flight; i++)
                scripted_tick(g);
            ASSERT_EQ(1, m->ball.pitch_in_flight, "the next pitch comes");
            scripted_run(g, 5);
            ASSERT_EQ((int)PLAYER_STATE_ON_BASE, (int)runner->batting.presence.state, "and does not send him");
            scripted_tap(g, HUMAN_PAD, KEY_UP);
            ASSERT_EQ(1, m->runner_commitments.armed[BASE_THIRD], "a new tap is a new order");
        }
        const int failed = scripted_failed(g);
        snprintf(reason, sizeof(reason), "%s", scripted_fail_reason(g));
        scripted_destroy(g);
        ASSERT(!failed, reason);
    }
    return TEST_PASSED;
}
