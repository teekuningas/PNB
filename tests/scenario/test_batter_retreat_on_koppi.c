#include "scenario_builder.h"
#include "world.h"
#include "rules_state.h"
#include "intents.h"
#include "intent_channel.h"
#include "actions/batting_system.h"
#include "actions/pitching_system.h"
#include "rules_pure/player_utils.h"
#include "state_validator.h"
#include "test_helpers.h"
#include "all_scenarios.h"
#include <stdio.h>

// Regression for the playtest deadlock (batter-bug.log): a batter on strike 1 runs partway
// toward 1st on a fly ball, retreats safely back to BASE_HOME before the koppi is caught, and
// must return to PLAYER_STATE_AT_BAT with readiness restored so play resumes instead of landing
// in PLAYER_STATE_ON_BASE@HOME while offers.batter_seat deadlocks against home control.
int test_batter_retreats_to_home_on_koppi(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    setup_batter_at_home(ctx, 0);
    r->half_inning.strikes = 1;

    // Place a fielder at 3rd base to catch the fly ball and move pitcher aside until after the catch.
    int fielderIdx = 15;
    Vector3D fielderLoc = ctx->state->field_positions->third_base;
    m->players[fielderIdx].body.location = fielderLoc;
    m->players[fielderIdx].body.home_location = fielderLoc;
    move_pitcher_away(ctx);

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    r->half_inning.strikes = 1;

    // Batter hits a high fly ball (150 frames in air) and sets off toward 1st.
    hit_fly_ball_to_location_with_time(ctx, ctx->state->field_positions->pitch_plate, fielderLoc, 150.0f);
    trigger_player_run_to_next_base(ctx, 0, BASE_HOME);

    state_validator_set_active(1);
    for (int f = 0; f < 25; f++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state must remain valid while batter runs out");
    }

    // Batter sees the fly ball and retreats safely back to BASE_HOME before the catch.
    trigger_player_run_to_previous_base(ctx, 0, BASE_HOME);

    int catchSeen = 0;
    for (int f = 0; f < 300; f++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state must remain valid through retreat and koppi");
        if (r->between_pitch.catch_has_been_made == 1) {
            catchSeen = 1;
        }
    }

    ASSERT_EQ(1, catchSeen, "setup: fly ball must be caught on the fly (koppi)");
    ASSERT_EQ(BASE_HOME, m->players[0].batting.presence.base_id, "batter remains at BASE_HOME");
    ASSERT_EQ(
        PLAYER_STATE_AT_BAT, m->players[0].batting.presence.state,
        "batter returning safely to home must be AT_BAT, not ON_BASE"
    );
    ASSERT_EQ(0, get_active_batter_index(m), "returned batter is the active batter");
    ASSERT_EQ(0, m->offers.batter_seat, "batter seat offer must not stay open with batter at home");
    ASSERT_EQ(1, batter_stands_ready(&m->at_bat), "returned batter must stand ready for the next pitch");

    // Return the ball to the pitcher at home and confirm the next pitch may legally begin.
    give_ball_to_pitcher(ctx);
    m->players[m->fielding_posts.baseman[0]].fielding.near_home = 1;
    ASSERT_EQ(
        1, pitch_may_begin(m, &r->referee, r->half_inning.strikes, r->half_inning.pitch_rights).allowed,
        "pitcher must be able to deliver the next pitch after a safe home retreat"
    );

    state_validator_set_active(0);
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Second half of the same bug (§27): while a batter on strike 1/2 is off home holding BASE_HOME
// safety and the ball bounces fair, offers.batter_seat must NOT open prematurely (the batter has not
// become permanently a runner yet), and even if an offer were forced open, retreating safely back to
// BASE_HOME restores AT_BAT, closes the offer, and restores pitch readiness.
int test_batter_retreat_closes_stale_seat_offer(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    setup_batter_at_home(ctx, 0);
    move_pitcher_away(ctx);

    // Move all fielders away from the outfield landing point so the ball bounces fair cleanly.
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        if (!player_is_fielding(m, i)) continue;
        m->players[i].body.location = (Vector3D){40.0f, 0.0f, -80.0f};
        m->players[i].body.home_location = (Vector3D){40.0f, 0.0f, -80.0f};
        m->players[i].fielding.near_home = 1;
    }

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    r->half_inning.strikes = 1;

    // Fair ball drops in center field while the batter runs partway toward 1st.
    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    place_ball_over_location(ctx, (Vector3D){0.0f, 0.0f, -35.0f});
    trigger_player_run_to_next_base(ctx, 0, BASE_HOME);

    state_validator_set_active(1);
    int ballLanded = 0;
    for (int f = 0; f < 100 && !ballLanded; f++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state must remain valid while ball bounces");
        ASSERT_EQ(
            0, m->offers.batter_seat,
            "§27: offers.batter_seat must not open while departing batter still holds BASE_HOME safety"
        );
        if (r->between_pitch.has_ball_hit_ground == 1) {
            ballLanded = 1;
        }
    }
    ASSERT_EQ(1, ballLanded, "setup: fair ball must bounce while batter is off home");
    ASSERT_EQ(PLAYER_STATE_RUNNING, m->players[0].batting.presence.state, "setup: batter is still running off home");

    // Also verify resilience: even if a stale offer were open, consolidation closes it and safe
    // retreat back to BASE_HOME restores AT_BAT and readiness.
    m->offers.batter_seat = 1;
    trigger_player_run_to_previous_base(ctx, 0, BASE_HOME);
    for (int f = 0; f < 200 && m->players[0].motion.moving; f++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state must remain valid during retreat");
    }
    // Tick one extra frame so update_batting opens the cycle and consolidation runs after arrival.
    simulate_frames(ctx, 2);
    ASSERT_EQ(1, state_validator_check(ctx->state), "state must remain valid after retreat settles");

    ASSERT_EQ(PLAYER_STATE_AT_BAT, m->players[0].batting.presence.state, "retreat restores PLAYER_STATE_AT_BAT");
    ASSERT_EQ(0, get_active_batter_index(m), "returned batter is active");
    ASSERT_EQ(0, m->offers.batter_seat, "stale offers.batter_seat must close once the batter returns to BASE_HOME");
    ASSERT_EQ(1, batter_stands_ready(&m->at_bat), "returned batter stands ready");

    give_ball_to_pitcher(ctx);
    m->players[m->fielding_posts.baseman[0]].fielding.near_home = 1;
    ASSERT_EQ(
        1, pitch_may_begin(m, &r->referee, r->half_inning.strikes, r->half_inning.pitch_rights).allowed,
        "pitcher may pitch once the batter returns and the stale seat offer closes"
    );

    state_validator_set_active(0);
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// §18(1) / §34: once a batter spends their 3rd strike on a fair hit, BASE_HOME safety is gone —
// repeatedly declaring RUN_BACK while the ball is in the outfield must never turn the batter back
// or restore PLAYER_STATE_AT_BAT; they must finish running forward to 1st base.
int test_strike_three_batter_cannot_retreat_to_at_bat(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    setup_batter_at_home(ctx, 0);
    move_pitcher_away(ctx);
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        if (!player_is_fielding(m, i)) continue;
        m->players[i].body.location = (Vector3D){40.0f, BALL_HEIGHT_WITH_PLAYER, -80.0f};
        m->players[i].body.home_location = m->players[i].body.location;
        m->players[i].fielding.near_home = 1;
    }

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    r->half_inning.strikes = 2;

    // 3rd strike fair hit into center field.
    m->events.ball_hit_by_bat = 1;
    place_ball_over_location(ctx, (Vector3D){0.0f, 0.0f, -40.0f});

    state_validator_set_active(1);
    int arrivedFirst = 0;
    int reenteredAtBat = 0;
    for (int f = 0; f < 400; f++) {
        if (f > 0 && f < 100) {
            intent_push(
                &ctx->state->channels.batting,
                (IntentMessage){.kind = INTENT_BASE_RUN, .as.base_run = {.base = BASE_HOME, .command = RUN_BACK}}
            );
        }
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, state_validator_check(ctx->state), "state must stay valid throughout strike-3 run");
        if (m->players[0].batting.presence.state == PLAYER_STATE_AT_BAT) {
            reenteredAtBat = 1;
        }
        if (m->players[0].batting.presence.base_id == BASE_FIRST &&
            m->players[0].batting.presence.state == PLAYER_STATE_ON_BASE) {
            arrivedFirst = 1;
            break;
        }
    }

    ASSERT_EQ(0, reenteredAtBat, "§18(1)/§34: strike-3 batter must never retreat back to PLAYER_STATE_AT_BAT");
    ASSERT_EQ(1, arrivedFirst, "strike-3 batter must finish running forward to 1st base");

    state_validator_set_active(0);
    cleanup_scenario(ctx);
    return TEST_PASSED;
}
