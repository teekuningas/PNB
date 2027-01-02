#include "all_contracts.h"
#include "scenario_builder.h"
#include "state_validator.h"
#include "rules_pure/player_utils.h"
#include "test_helpers.h"
#include <string.h>

// Build a clean resting-state snapshot where every invariant in state_validator.c holds.
static ScenarioContext* make_valid_resting_scenario(void)
{
    ScenarioContext* ctx = create_scenario();
    StateInfo* st = ctx->state;
    MatchSession* m = st->match;
    GameRulesState* r = st->rules;

    // Assign standard 9 regulars + 3 available jokers (slots 9..11) matching half_inning.jokers_left == 3
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        r->scoreboard.teams[0].batter_order[i] = i;
        r->scoreboard.teams[1].batter_order[i] = i;
        m->players[i].batting.joker = (i < PLAYERS_IN_TEAM) ? JOKER_REGULAR : JOKER_AVAILABLE;
    }
    r->half_inning.jokers_left = JOKER_COUNT;
    r->half_inning.pitch_rights = PITCH_RIGHTS_GRANTED;

    setup_batter_at_home(ctx, 0);
    place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
    initialize_referee_from_physical_state(ctx);

    state_validator_init(NULL);
    state_validator_set_active(1);
    return ctx;
}

// CONTRACT: every resting-state invariant in state_validator.c is alive and rejects a crafted
// violation ("an assertion that has never fired is either dormant or dead").
int test_state_validator_rejects_every_resting_invariant_violation(void)
{
    // 0. Baseline valid resting state passes.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        int valid = state_validator_check(ctx->state);
        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(1, valid, "baseline resting state must pass state_validator_check");
    }

    // 1. Invariant 1b: §20 duplicate per-base safety outside wounding evaluation (allowed during wounding eval).
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->rules->referee.batting_players[2].current_safety_base = BASE_FIRST;
        int rejected = state_validator_check(ctx->state);
        ctx->state->rules->referee.wounding_evaluation_active = 1;
        int allowed_during_eval = state_validator_check(ctx->state);
        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, rejected, "duplicate safety on BASE_FIRST must be rejected outside wounding evaluation");
        ASSERT_EQ(1, allowed_during_eval, "shared safety during active wounding evaluation is allowed");
    }

    // 2. Invariant 1b: player never simultaneously has_scored and status == PLAYER_STATUS_OUT.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->rules->referee.batting_players[1].has_scored = 1;
        ctx->state->rules->referee.batting_players[1].status = PLAYER_STATUS_OUT;
        int rejected = state_validator_check(ctx->state);
        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, rejected, "has_scored + PLAYER_STATUS_OUT must be rejected");
    }

    // 3. Invariant 2: batter consistency (AT_BAT off home, ON_BASE at home, multiple AT_BAT).
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->match->players[0].batting.presence.base_id = BASE_FIRST;
        int at_bat_off_home = state_validator_check(ctx->state);
        ctx->state->match->players[0].batting.presence.base_id = BASE_HOME;

        ctx->state->match->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;
        int on_base_at_home = state_validator_check(ctx->state);
        ctx->state->match->players[0].batting.presence.state = PLAYER_STATE_AT_BAT;

        ctx->state->match->players[2].batting.presence = (BattingPresence){PLAYER_STATE_AT_BAT, BASE_HOME};
        int multiple_batters = state_validator_check(ctx->state);

        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, at_bat_off_home, "PLAYER_STATE_AT_BAT off BASE_HOME must be rejected");
        ASSERT_EQ(0, on_base_at_home, "PLAYER_STATE_ON_BASE at BASE_HOME must be rejected");
        ASSERT_EQ(0, multiple_batters, "multiple active batters must be rejected");
    }

    // 4. Invariant 3: §7 more JOKER_AVAILABLE players than half_inning.jokers_left admits.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->rules->half_inning.jokers_left = 2; // 3 jokers are still JOKER_AVAILABLE
        int rejected = state_validator_check(ctx->state);
        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, rejected, "unusedJokers > jokers_left must be rejected");
    }

    // 5. Invariants 4, 4b & 4d: free-walk offer naming nobody, invalid target base, and during pitch windup.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->match->offers.free_walk = 1;
        ctx->state->match->free_walk = (FreeWalkEntitlement){.runner = -1, .from = BASE_HOME, .to = BASE_FIRST};
        int nameless_offer = state_validator_check(ctx->state);

        ctx->state->match->free_walk = (FreeWalkEntitlement){.runner = 1, .from = BASE_FIRST, .to = BASE_FIRST};
        int non_advancing_offer = state_validator_check(ctx->state);

        ctx->state->match->free_walk = (FreeWalkEntitlement){.runner = 1, .from = BASE_FIRST, .to = BASE_SECOND};
        ctx->state->match->catching_action.kind = CATCHING_ACTION_PITCHING;
        int offer_during_windup = state_validator_check(ctx->state);

        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, nameless_offer, "open free-walk offer with runner == -1 must be rejected");
        ASSERT_EQ(0, non_advancing_offer, "open free-walk offer with to <= from must be rejected");
        ASSERT_EQ(0, offer_during_windup, "open free-walk offer during pitch windup must be rejected");
    }

    // 6. Invariant 5: intent channels must be empty, non-overflowed, and well-formed at frame boundary.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->channels.batting.count = 1;
        int leftover_intent = state_validator_check(ctx->state);
        ctx->state->channels.batting.count = 0;

        ctx->state->channels.catching.overflowed = 1;
        int overflowed = state_validator_check(ctx->state);
        ctx->state->channels.catching.overflowed = 0;

        ctx->state->channels.batting.malformed = 1;
        int malformed = state_validator_check(ctx->state);

        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, leftover_intent, "undrained intent channel at boundary must be rejected");
        ASSERT_EQ(0, overflowed, "overflowed intent channel must be rejected");
        ASSERT_EQ(0, malformed, "malformed intent channel must be rejected");
    }

    // 8. Invariant 7: §24 / §8 pitch_rights bounds and homerun contest exemption.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->rules->half_inning.pitch_rights = (PitchRightsState)99;
        int out_of_range = state_validator_check(ctx->state);

        ctx->state->rules->scoreboard.period = 4;
        ctx->state->rules->half_inning.pitch_rights = PITCH_RIGHTS_NEED_HOME;
        int contest_revoked = state_validator_check(ctx->state);

        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, out_of_range, "out-of-range pitch_rights must be rejected");
        ASSERT_EQ(0, contest_revoked, "revoked pitch_rights in homerun contest (§8) must be rejected");
    }

    // 9. Invariant 4c: §8 contest free walk may only belong to the 3rd-base runner.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->rules->scoreboard.period = 4;
        ctx->state->match->offers.free_walk = 1;
        ctx->state->match->free_walk = (FreeWalkEntitlement){.runner = 0, .from = BASE_HOME, .to = BASE_FIRST};
        int rejected = state_validator_check(ctx->state);
        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, rejected, "contest free-walk offer from BASE_HOME (§8) must be rejected");
    }

    // 10. NULL guards on state_validator_check / capture_snapshot / dump.
    {
        state_validator_init(NULL);
        state_validator_set_active(1);
        ASSERT_EQ(0, state_validator_check(NULL), "NULL StateInfo must be rejected");
        StateInfo empty;
        memset(&empty, 0, sizeof(empty));
        ASSERT_EQ(0, state_validator_check(&empty), "StateInfo with NULL match/rules must be rejected");
        state_validator_capture_snapshot(NULL, NULL);
        state_validator_dump(NULL, NULL);
        state_validator_set_active(0);
    }

    // 11. Invariant 8: ball holder & controlled fielder bounds, and held ball cannot be in flight.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->match->ball.holder = 2; // batting-team index, not a fielder
        int bad_holder = state_validator_check(ctx->state);
        ctx->state->match->ball.holder = 12;

        ctx->state->match->catching.controlled_fielder = 99;
        int bad_ctrl = state_validator_check(ctx->state);
        ctx->state->match->catching.controlled_fielder = 12;

        ctx->state->match->ball.pitch_in_flight = 1;
        int held_pitch = state_validator_check(ctx->state);
        ctx->state->match->ball.pitch_in_flight = 0;

        ctx->state->match->ball.thrown_to = BASE_FIRST;
        int held_throw = state_validator_check(ctx->state);
        ctx->state->match->ball.thrown_to = BASE_NONE;

        ctx->state->match->ball.left_arena = 1;
        int held_left = state_validator_check(ctx->state);

        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, bad_holder, "batting-side ball.holder must be rejected");
        ASSERT_EQ(0, bad_ctrl, "out-of-range controlled_fielder must be rejected");
        ASSERT_EQ(0, held_pitch, "held ball with pitch_in_flight must be rejected");
        ASSERT_EQ(0, held_throw, "held ball with thrown_to != BASE_NONE must be rejected");
        ASSERT_EQ(0, held_left, "held ball with left_arena == 1 must be rejected");
    }

    // 11b. Invariant 11: arena perimeter containment for fielders and non-batted / in-arena balls.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->match->ball.holder = -1;
        ctx->state->match->ball.left_arena = 1;
        ctx->state->match->ball.batted_in_flight = 0;
        int non_batted_left = state_validator_check(ctx->state);
        ctx->state->match->ball.left_arena = 0;

        ctx->state->match->ball.location = (Vector3D){0.0f, 1.0f, ARENA_BACK_BOARD_Z - 5.0f};
        int escaped_ball = state_validator_check(ctx->state);
        ctx->state->match->ball.location = (Vector3D){0.0f, 1.0f, -10.0f};

        ctx->state->match->players[12].body.location =
            (Vector3D){ARENA_RIGHT_WALL_X + 2.0f, BALL_HEIGHT_WITH_PLAYER, -10.0f};
        int escaped_fielder = state_validator_check(ctx->state);

        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, non_batted_left, "non-batted ball with left_arena must be rejected");
        ASSERT_EQ(0, escaped_ball, "in-arena loose ball outside perimeter must be rejected");
        ASSERT_EQ(0, escaped_fielder, "fielder outside arena perimeter must be rejected");
    }

    // 12. Invariant 9: catching_action.kind range and possession requirement.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->match->catching_action.kind = (CatchingActionKind)99;
        int bad_kind = state_validator_check(ctx->state);

        ctx->state->match->catching_action.kind = CATCHING_ACTION_THROWING;
        ctx->state->match->ball.holder = -1;
        int action_no_ball = state_validator_check(ctx->state);

        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, bad_kind, "out-of-range catching_action.kind must be rejected");
        ASSERT_EQ(0, action_no_ball, "active catching_action without ball holder must be rejected");
    }

    // 13. Invariant 10: half-inning outs/strikes/balls legal bounds.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->rules->half_inning.outs = 4;
        int bad_outs = state_validator_check(ctx->state);
        ctx->state->rules->half_inning.outs = 0;

        ctx->state->rules->half_inning.strikes = 4;
        int bad_strikes = state_validator_check(ctx->state);
        ctx->state->rules->half_inning.strikes = 0;

        ctx->state->rules->half_inning.balls = -1;
        int bad_balls = state_validator_check(ctx->state);

        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, bad_outs, "outs > 3 in normal play must be rejected");
        ASSERT_EQ(0, bad_strikes, "strikes > 3 must be rejected");
        ASSERT_EQ(0, bad_balls, "negative balls must be rejected");
    }

    // 14. Invariant 0 & 24-player bench-joker boundaries: batting_team parity, unique defensive
    //     posts 0..8, and bench jokers cannot hold the ball or be controlled_fielder.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->screen = SCREEN_GAME;

        ctx->state->match->batting_team = 2;
        int bad_bat_team = state_validator_check(ctx->state);
        ctx->state->match->batting_team = 0;

        ctx->state->rules->scoreboard.inning = 1; // scoreboard says Team 1, world says Team 0
        int mismatch_bat_team = state_validator_check(ctx->state);
        ctx->state->rules->scoreboard.inning = 0;

        ctx->state->match->players[0].fielding.post = 0; // batting player assigned a fielding post
        int batter_with_post = state_validator_check(ctx->state);
        ctx->state->match->players[0].fielding.post = FIELDING_POST_BENCH;

        ctx->state->match->players[13].fielding.post = 0; // duplicate post 0 (missing post 1)
        int dup_post = state_validator_check(ctx->state);
        ctx->state->match->players[13].fielding.post = 1;

        ctx->state->match->ball.holder = 21; // Team 1 bench joker holding ball
        int bench_holder = state_validator_check(ctx->state);
        ctx->state->match->ball.holder = 12;

        ctx->state->match->catching.controlled_fielder = 21; // Team 1 bench joker controlled
        int bench_ctrl = state_validator_check(ctx->state);
        ctx->state->match->catching.controlled_fielder = 12;

        ctx->state->match->players[21].body.location =
            (Vector3D){ARENA_RIGHT_WALL_X + 2.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f};
        int escaped_bench_joker = state_validator_check(ctx->state);

        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, bad_bat_team, "out-of-range batting_team must be rejected");
        ASSERT_EQ(0, mismatch_bat_team, "batting_team mismatch with scoreboard in SCREEN_GAME must be rejected");
        ASSERT_EQ(0, batter_with_post, "batting player with active fielding.post must be rejected");
        ASSERT_EQ(0, dup_post, "duplicate active fielding.post must be rejected");
        ASSERT_EQ(0, bench_holder, "bench joker as ball.holder must be rejected");
        ASSERT_EQ(0, bench_ctrl, "bench joker as controlled_fielder must be rejected");
        ASSERT_EQ(0, escaped_bench_joker, "bench joker outside arena perimeter must be rejected");
    }

    return TEST_PASSED;
}
