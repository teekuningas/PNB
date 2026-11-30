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

    // 5. Invariants 4 & 4b: free-walk offer naming nobody, and free-walk offer during pitch windup.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->match->offers.free_walk = 1;
        ctx->state->match->free_walk.runner = -1;
        int nameless_offer = state_validator_check(ctx->state);

        ctx->state->match->free_walk.runner = 1;
        ctx->state->match->catching_action.kind = CATCHING_ACTION_PITCHING;
        int offer_during_windup = state_validator_check(ctx->state);

        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, nameless_offer, "open free-walk offer with runner == -1 must be rejected");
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

    // 7. Invariant 6: chase_replan must be CHASE_REPLAN_NONE at frame boundary.
    {
        ScenarioContext* ctx = make_valid_resting_scenario();
        ctx->state->match->chase_replan = CHASE_REPLAN;
        int rejected = state_validator_check(ctx->state);
        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, rejected, "pending chase_replan at frame boundary must be rejected");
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
        ctx->state->match->free_walk = (FreeWalkEntitlement){.runner = 0, .from = BASE_HOME};
        int rejected = state_validator_check(ctx->state);
        state_validator_set_active(0);
        cleanup_scenario(ctx);
        ASSERT_EQ(0, rejected, "contest free-walk offer from BASE_HOME (§8) must be rejected");
    }

    return TEST_PASSED;
}
