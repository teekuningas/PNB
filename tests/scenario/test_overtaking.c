#include "scenario_builder.h"
#include "world.h"
#include "rules_state.h"
#include "base_control.h"
#include "state_validator.h"
#include "test_helpers.h"
#include "all_scenarios.h"
#include <stdio.h>

/**
 * §20 Scenario 1: General overtaking on 2nd base.
 *
 * Slow runner R (slot 1, started 1st) and fast batter B (slot 0, started HOME) both advance on a
 * fair deep hit. B overtakes R and reaches 2nd base FIRST (acquiring 2nd safety). Later, R arrives
 * legally at 2nd base AFTER B. Under §20(1), the last legal arrival (R) holds safety on 2nd and
 * displaces B forward toward 3rd — B must NOT steal 2nd safety back from R.
 */
int test_general_overtaking_on_second_base(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    setup_batter_at_home(ctx, 0);
    place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
    m->players[0].attributes.speed = 10; // fast batter overtakes
    m->players[1].attributes.speed = 0; // slow runner overtaken

    move_pitcher_away(ctx);
    // Keep all fielders far from the dropped ball so no throw interrupts the base race.
    Vector3D farAway = {ARENA_RIGHT_WALL_X - 3.0f, 0.0f, ARENA_BACK_BOARD_Z + 3.0f};
    for (int f = 0; f < TOTAL_PLAYERS; f++) {
        if (!player_is_fielding(m, f)) continue;
        m->players[f].body.location = farAway;
        m->players[f].body.home_location = farAway;
    }

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    state_validator_set_active(1);

    Vector3D dropSpot = {0.0f, 0.0f, -65.0f};
    place_ball_over_location(ctx, dropSpot);

    // Batter starts running HOME -> 1st immediately; runner R starts 1st -> 2nd a bit later so
    // fast batter B clearly overtakes R before 2nd base and arrives at 2nd first.
    trigger_player_run_to_next_base(ctx, 0, BASE_HOME);

    int b_reached_first = 0;
    int r_started = 0;
    int b_held_second_first = 0;
    int r_displaced_b_on_second = 0;
    int b_forced_to_third = 0;

    for (int frame = 0; frame < 1400; frame++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state must remain valid during general overtaking");

        // As soon as B hits 1st, send B immediately to 2nd and start slow R from 1st -> 2nd shortly after.
        if (!b_reached_first && m->players[0].batting.presence.base_id == BASE_FIRST &&
            m->players[0].batting.presence.state == PLAYER_STATE_ON_BASE) {
            b_reached_first = 1;
            trigger_player_run_to_next_base(ctx, 0, BASE_FIRST);
        }
        if (b_reached_first && !r_started && m->players[1].batting.presence.base_id == BASE_FIRST &&
            m->players[1].batting.presence.state == PLAYER_STATE_RUNNING) {
            r_started = 1; // R was already displaced by B arriving at 1st and is running 1st -> 2nd!
        }

        // B (faster) should reach 2nd BEFORE R (slower) and hold 2nd safety.
        if (!b_held_second_first && m->players[0].batting.presence.base_id == BASE_SECOND &&
            r->referee.batting_players[0].current_safety_base == BASE_SECOND &&
            m->players[1].batting.presence.base_id == BASE_FIRST) {
            b_held_second_first = 1;
        }

        // Once R arrives at 2nd AFTER B, R must hold 2nd safety and B must be displaced forward.
        if (b_held_second_first && !r_displaced_b_on_second && m->players[1].batting.presence.base_id == BASE_SECOND &&
            m->players[1].batting.presence.state == PLAYER_STATE_ON_BASE) {
            ASSERT_EQ(
                BASE_SECOND, (int)r->referee.batting_players[1].current_safety_base,
                "§20: overtaken runner R arriving last at 2nd must hold 2nd safety"
            );
            ASSERT_EQ(
                1, get_base_controller(m, &r->referee, BASE_SECOND),
                "§20: get_base_controller(2nd) must return R after R arrives last"
            );
            ASSERT_EQ(
                BASE_NONE, (int)r->referee.batting_players[0].current_safety_base,
                "§20: overtaking batter B must lose 2nd safety when R arrives after them"
            );
            ASSERT_EQ(
                PLAYER_STATE_RUNNING, (int)m->players[0].batting.presence.state,
                "displaced B must be sent running forward toward 3rd"
            );
            r_displaced_b_on_second = 1;
        }

        if (r_displaced_b_on_second && m->players[0].batting.presence.base_id == BASE_THIRD &&
            r->referee.batting_players[0].current_safety_base == BASE_THIRD) {
            b_forced_to_third = 1;
            break;
        }
    }

    int final_r_safety = r->referee.batting_players[1].current_safety_base;
    int final_outs = r->half_inning.outs;
    cleanup_scenario(ctx);

    ASSERT_EQ(1, b_reached_first, "setup: B reached 1st");
    ASSERT_EQ(1, r_started, "setup: R was running 1st -> 2nd");
    ASSERT_EQ(1, b_held_second_first, "setup: fast B overtook R and reached 2nd first");
    ASSERT_EQ(1, r_displaced_b_on_second, "R arrived at 2nd after B and displaced B");
    ASSERT_EQ(1, b_forced_to_third, "displaced B advanced safely to 3rd");
    ASSERT_EQ(BASE_SECOND, final_r_safety, "R still holds 2nd safety at end");
    ASSERT_EQ(0, final_outs, "no outs recorded in clean overtaking");
    return TEST_PASSED;
}

/**
 * §42 Scenario 2: Kunniajuoksu (run of honor) overtaking retires the batter cleanly off 3rd.
 *
 * Batter B (fast, started HOME) overtakes runner R (slow, started 2nd) after a fair hit lands in
 * the outfield. B arrives at 3rd FIRST (scoring 1 run of honor and staying on 3rd). Later, R
 * arrives legally at 3rd AFTER B.
 * Expected (§42): R holds 3rd safety; B retires cleanly to the home side (PLAYER_STATE_SCORED,
 * BASE_NONE, status == ACTIVE, current_safety_base == BASE_NONE) with NO burn, NO panic run toward
 * home, NO second run (runs_in_inning == 1), and BoxScoreObserver would not double-count a regular
 * run from third because B's current_safety_base is BASE_NONE (not BASE_HOME_SCORED).
 */
int test_run_of_honor_overtaking_retires_batter_cleanly(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    setup_batter_at_home(ctx, 0);
    place_runner_at_base(ctx, 1, BASE_SECOND, 0.0f);
    m->players[0].attributes.speed = 10; // fast batter overtakes
    m->players[1].attributes.speed = 0; // slow runner on 2nd

    move_pitcher_away(ctx);
    Vector3D farAway = {ARENA_RIGHT_WALL_X - 3.0f, 0.0f, ARENA_BACK_BOARD_Z + 3.0f};
    for (int f = 0; f < TOTAL_PLAYERS; f++) {
        if (!player_is_fielding(m, f)) continue;
        m->players[f].body.location = farAway;
        m->players[f].body.home_location = farAway;
    }

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    state_validator_set_active(1);

    // Drop batted ball fair in the outfield so it lands well before B reaches 3rd.
    Vector3D dropSpot = {0.0f, 0.0f, -65.0f};
    place_ball_over_location(ctx, dropSpot);
    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;

    trigger_player_run_to_next_base(ctx, 0, BASE_HOME);

    int b_scored_honor = 0;
    int r_arrived_third = 0;
    int b_panic_ran_from_third = 0;

    for (int frame = 0; frame < 1600; frame++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state must remain valid during §42 overtaking");

        // Keep B running through 1st and 2nd toward 3rd.
        if (m->players[0].batting.presence.base_id == BASE_FIRST &&
            m->players[0].batting.presence.state == PLAYER_STATE_ON_BASE) {
            trigger_player_run_to_next_base(ctx, 0, BASE_FIRST);
        } else if (m->players[0].batting.presence.base_id == BASE_SECOND &&
                   m->players[0].batting.presence.state == PLAYER_STATE_ON_BASE) {
            // B just arrived at 2nd (displacing R into running 2nd -> 3rd); send B right after R!
            trigger_player_run_to_next_base(ctx, 0, BASE_SECOND);
        }

        // B (faster) reaches 3rd BEFORE R (slower) and scores the run of honor.
        if (!b_scored_honor && r->referee.batting_players[0].run_of_honor_scored == 1) {
            b_scored_honor = 1;
            ASSERT_EQ(1, r->half_inning.runs_in_inning, "B scores 1 run of honor at 3rd");
            ASSERT_EQ(BASE_THIRD, (int)r->referee.batting_players[0].current_safety_base, "B holds 3rd initially");
            ASSERT_EQ(0, r->referee.batting_players[0].has_scored, "B stays on 3rd before R arrives");
            ASSERT_EQ(BASE_SECOND, (int)m->players[1].batting.presence.base_id, "R is still en route from 2nd to 3rd");
        }

        // B must NEVER panic-run off 3rd toward home.
        if (b_scored_honor && m->players[0].batting.presence.base_id == BASE_THIRD &&
            m->players[0].batting.presence.state == PLAYER_STATE_RUNNING) {
            b_panic_ran_from_third = 1;
        }

        if (b_scored_honor && !r_arrived_third && m->players[1].batting.presence.base_id == BASE_THIRD &&
            m->players[1].batting.presence.state == PLAYER_STATE_ON_BASE) {
            r_arrived_third = 1;
            // Let a few frames settle so exit walk is visibly underway and no extra run/out arrives.
            simulate_frames(ctx, 20);
            ASSERT_EQ(1, state_validator_check(ctx->state), "state remains valid after §42 retirement");
            break;
        }
    }

    int runs = r->half_inning.runs_in_inning;
    int outs = r->half_inning.outs;
    int r_safety = r->referee.batting_players[1].current_safety_base;
    int r_state = m->players[1].batting.presence.state;
    int b_safety = r->referee.batting_players[0].current_safety_base;
    int b_status = r->referee.batting_players[0].status;
    int b_has_scored = r->referee.batting_players[0].has_scored;
    int b_state = m->players[0].batting.presence.state;
    int b_base = m->players[0].batting.presence.base_id;
    int third_ctrl = get_base_controller(m, &r->referee, BASE_THIRD);
    cleanup_scenario(ctx);

    ASSERT_EQ(1, b_scored_honor, "setup: fast B overtook R and scored run of honor first");
    ASSERT_EQ(1, r_arrived_third, "setup: overtaken R arrived legally at 3rd after B");
    ASSERT_EQ(0, b_panic_ran_from_third, "§42: B must NOT panic-run toward home");
    ASSERT_EQ(1, runs, "§42: exactly 1 run scored (no double run)");
    ASSERT_EQ(0, outs, "§42: batter must NOT burn");
    ASSERT_EQ(BASE_THIRD, r_safety, "§42: overtaken runner R holds 3rd safety");
    ASSERT_EQ(PLAYER_STATE_ON_BASE, r_state, "overtaken runner R stays ON_BASE at 3rd");
    ASSERT_EQ(1, third_ctrl, "get_base_controller(BASE_THIRD) returns overtaken runner R");
    ASSERT_EQ(1, b_has_scored, "§42: retired batter has has_scored set");
    ASSERT_EQ(PLAYER_STATUS_ACTIVE, b_status, "§42: retired batter stays ACTIVE (neither OUT nor WOUNDED)");
    ASSERT_EQ(
        BASE_NONE, b_safety, "§42: retired batter holds BASE_NONE (distinguishing from BASE_HOME_SCORED regular run)"
    );
    ASSERT_EQ(PLAYER_STATE_SCORED, b_state, "§42: retired batter transitions to PLAYER_STATE_SCORED exit walk");
    ASSERT_EQ(BASE_NONE, b_base, "§42: retired batter leaves the base paths");
    return TEST_PASSED;
}

/**
 * §42 Scenario 3: Pending run of honor (ball still in flight) displaced on 3rd, then ball lands fair.
 *
 * While a very high fair ball is still in flight, fast batter B overtakes slow runner R and reaches
 * 3rd (has_pending_run_of_honor = 1). R then arrives at 3rd while the ball is STILL in flight:
 * B loses 3rd safety but must wait calmly without panic-running or burning. When the ball lands
 * fair, resolve_pending_runs awards 1 run of honor AND retires B cleanly via has_scored = 1.
 */
int test_run_of_honor_overtaking_pending_retires_on_fair_landing(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    setup_batter_at_home(ctx, 0);
    place_runner_at_base(ctx, 1, BASE_SECOND, 0.0f);
    m->players[0].attributes.speed = 10;
    m->players[1].attributes.speed = 0;

    move_pitcher_away(ctx);
    Vector3D farAway = {ARENA_RIGHT_WALL_X - 3.0f, 0.0f, ARENA_BACK_BOARD_Z + 3.0f};
    for (int f = 0; f < TOTAL_PLAYERS; f++) {
        if (!player_is_fielding(m, f)) continue;
        m->players[f].body.location = farAway;
        m->players[f].body.home_location = farAway;
    }

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    state_validator_set_active(1);

    // Very high fair fly ball (1000 frames in air) landing safely in deep center field (no fielder nearby).
    Vector3D landingSpot = {0.0f, 0.0f, -65.0f};
    hold_fielders_still(ctx, 2000);
    hit_fly_ball_to_location_with_time(ctx, ctx->state->field_positions->pitch_plate, landingSpot, 1000.0f);
    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;

    trigger_player_run_to_next_base(ctx, 0, BASE_HOME);

    int b_pending_set = 0;
    int r_displaced_while_in_air = 0;
    int b_panic_ran = 0;
    int ball_landed_and_resolved = 0;

    for (int frame = 0; frame < 1500; frame++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state must remain valid during pending §42 overtaking");

        if (m->players[0].batting.presence.base_id == BASE_FIRST &&
            m->players[0].batting.presence.state == PLAYER_STATE_ON_BASE) {
            trigger_player_run_to_next_base(ctx, 0, BASE_FIRST);
        } else if (m->players[0].batting.presence.base_id == BASE_SECOND &&
                   m->players[0].batting.presence.state == PLAYER_STATE_ON_BASE) {
            trigger_player_run_to_next_base(ctx, 0, BASE_SECOND);
        }

        if (!b_pending_set && r->referee.batting_players[0].has_pending_run_of_honor == 1) {
            b_pending_set = 1;
            ASSERT_EQ(
                0, r->between_pitch.has_ball_hit_ground, "setup: ball must still be in flight when B reaches 3rd"
            );
            ASSERT_EQ(0, r->half_inning.runs_in_inning, "pending run of honor not yet awarded");
        }

        if (b_pending_set && !r_displaced_while_in_air && m->players[1].batting.presence.base_id == BASE_THIRD &&
            m->players[1].batting.presence.state == PLAYER_STATE_ON_BASE) {
            r_displaced_while_in_air = 1;
            ASSERT_EQ(
                0, r->between_pitch.has_ball_hit_ground, "setup: ball must still be in flight when R reaches 3rd"
            );
            ASSERT_EQ(BASE_THIRD, (int)r->referee.batting_players[1].current_safety_base, "R holds 3rd while in air");
            ASSERT_EQ(BASE_NONE, (int)r->referee.batting_players[0].current_safety_base, "B displaced off 3rd");
            ASSERT_EQ(0, r->referee.batting_players[0].has_scored, "B must not retire before ball lands fair");
        }

        // While waiting for ball to land, B must NOT panic-run toward home.
        if (b_pending_set && m->players[0].batting.presence.base_id == BASE_THIRD &&
            m->players[0].batting.presence.state == PLAYER_STATE_RUNNING) {
            b_panic_ran = 1;
        }

        if (r_displaced_while_in_air && r->between_pitch.has_ball_hit_ground == 1) {
            ball_landed_and_resolved = 1;
            simulate_frames(ctx, 10);
            ASSERT_EQ(1, state_validator_check(ctx->state), "state remains valid after pending §42 resolves");
            break;
        }
    }

    int runs = r->half_inning.runs_in_inning;
    int outs = r->half_inning.outs;
    int b_honor = r->referee.batting_players[0].run_of_honor_scored;
    int b_pending = r->referee.batting_players[0].has_pending_run_of_honor;
    int b_scored = r->referee.batting_players[0].has_scored;
    int b_state = m->players[0].batting.presence.state;
    int b_safety = r->referee.batting_players[0].current_safety_base;
    int r_safety = r->referee.batting_players[1].current_safety_base;
    cleanup_scenario(ctx);

    ASSERT_EQ(1, b_pending_set, "setup: B earned pending run of honor in flight");
    ASSERT_EQ(1, r_displaced_while_in_air, "setup: R arrived at 3rd while ball still in flight");
    ASSERT_EQ(0, b_panic_ran, "displaced pending run-of-honor batter must never panic-run");
    ASSERT_EQ(1, ball_landed_and_resolved, "ball landed fair");
    ASSERT_EQ(1, runs, "resolve_pending_runs awards 1 run of honor");
    ASSERT_EQ(0, outs, "zero outs recorded");
    ASSERT_EQ(1, b_honor, "run_of_honor_scored set on fair landing");
    ASSERT_EQ(0, b_pending, "has_pending_run_of_honor cleared");
    ASSERT_EQ(1, b_scored, "resolve_pending_runs retires displaced batter via has_scored");
    ASSERT_EQ(PLAYER_STATE_SCORED, b_state, "retired batter enters PLAYER_STATE_SCORED");
    ASSERT_EQ(BASE_NONE, b_safety, "retired batter has BASE_NONE safety");
    ASSERT_EQ(BASE_THIRD, r_safety, "overtaken runner R keeps 3rd safety");
    return TEST_PASSED;
}

/**
 * §42 / §20 Scenario 4: A runner who scored a run of honor on an EARLIER pitch and stayed on 3rd
 * is NOT retired when displaced on a LATER pitch — they are displaced normally (§20(1) panic run
 * toward home) because their base_at_pitch_start on the new pitch is BASE_THIRD, not BASE_HOME.
 */
int test_earlier_pitch_run_of_honor_runner_displaced_normally(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    // Setup Pitch 2 directly after Pitch 1's run of honor: Player 0 is on 3rd with
    // run_of_honor_scored == 1 left over from Pitch 1, Player 1 is on 2nd, Batter 2 is at Home.
    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    place_runner_at_base(ctx, 1, BASE_SECOND, 0.0f);
    setup_batter_at_home(ctx, 2);

    move_pitcher_away(ctx);
    Vector3D farAway = {ARENA_RIGHT_WALL_X - 3.0f, 0.0f, ARENA_BACK_BOARD_Z + 3.0f};
    for (int f = 0; f < TOTAL_PLAYERS; f++) {
        if (!player_is_fielding(m, f)) continue;
        m->players[f].body.location = farAway;
        m->players[f].body.home_location = farAway;
    }

    initialize_referee_from_physical_state(ctx);
    r->referee.batting_players[0].run_of_honor_scored = 1; // from Pitch 1
    snapshot_pitch_start_state(ctx); // Pitch 2 snaps Player 0's base_at_pitch_start = BASE_THIRD!
    state_validator_set_active(1);

    ASSERT_EQ(
        BASE_THIRD, (int)r->referee.batting_players[0].base_at_pitch_start,
        "setup: Pitch 2 snapshots Player 0's base_at_pitch_start as BASE_THIRD"
    );

    Vector3D dropSpot = {0.0f, 0.0f, -65.0f};
    place_ball_over_location(ctx, dropSpot);
    trigger_player_run_to_next_base(ctx, 1, BASE_SECOND); // Player 1 runs 2nd -> 3rd

    int displaced_into_panic_run = 0;
    int scored_regular_run = 0;

    for (int frame = 0; frame < 900; frame++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state remains valid during Pitch 2 displacement");

        if (!displaced_into_panic_run && m->players[1].batting.presence.base_id == BASE_THIRD &&
            m->players[1].batting.presence.state == PLAYER_STATE_ON_BASE) {
            ASSERT_EQ(BASE_THIRD, (int)r->referee.batting_players[1].current_safety_base, "Player 1 takes 3rd safety");
            ASSERT_EQ(
                0, r->referee.batting_players[0].has_scored,
                "earlier-pitch run-of-honor runner must NOT be retired via §42"
            );
            ASSERT_EQ(
                PLAYER_STATE_RUNNING, (int)m->players[0].batting.presence.state,
                "earlier-pitch run-of-honor runner must be displaced into a normal §20(1) run home"
            );
            ASSERT_EQ(1, m->players[0].path.going_forward, "displaced runner is running forward toward home");
            displaced_into_panic_run = 1;
        }

        if (displaced_into_panic_run && r->referee.batting_players[0].has_scored == 1) {
            scored_regular_run = 1;
            break;
        }
    }

    int runs = r->half_inning.runs_in_inning;
    int safety0 = r->referee.batting_players[0].current_safety_base;
    int outs = r->half_inning.outs;
    cleanup_scenario(ctx);

    ASSERT_EQ(1, displaced_into_panic_run, "Player 0 was displaced into a normal run home");
    ASSERT_EQ(1, scored_regular_run, "Player 0 reached home and scored a regular run (tuplajuoksu)");
    ASSERT_EQ(1, runs, "1 regular run awarded on Pitch 2");
    ASSERT_EQ(
        BASE_HOME_SCORED, safety0,
        "regular run from 3rd sets current_safety_base == BASE_HOME_SCORED (counted by BoxScoreObserver)"
    );
    ASSERT_EQ(0, outs, "zero outs recorded");
    return TEST_PASSED;
}
