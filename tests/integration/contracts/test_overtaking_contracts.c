#include "scenario_builder.h"
#include "field.h"
#include "rules_state.h"
#include "world.h"
#include "referee.h"
#include "game_consolidation.h"
#include "test_helpers.h"
#include "all_contracts.h"

static void adjudicate_one_frame(ScenarioContext* ctx)
{
    RefereeCalls calls;
    StateInfo* st = ctx->state;
    update_referee(
        st->match, st->field_positions, &st->rules->referee, &st->rules->half_inning, &st->rules->between_pitch,
        &st->rules->scoreboard, &st->rules->homerun_contest, &st->rules->record, &calls
    );
    st->match->events = (GameEvents){0};
}

// 1. Same-frame cross-base arrival after overtaking:
//    Overtaking batter (started HOME, held 2nd) arrives at 3rd on the SAME frame that a wounded
//    runner (started FIRST, WOUND_MARKED) arrives at 2nd. Sorting arrivals by destination base
//    descending vacates 2nd before the wounded arrival checks 2nd, avoiding a false tuplahaava.
int test_overtaking_cross_base_same_frame_avoids_false_tuplahaava(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);

    // Batter 0 (started HOME) previously overtook Runner 1 (started FIRST) and held 2nd,
    // and now arrives at 3rd on the exact same tick Runner 1 (WOUND_MARKED) arrives at 2nd.
    r->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
    r->referee.batting_players[0].current_safety_base = BASE_SECOND;
    r->referee.batting_players[0].status = PLAYER_STATUS_ACTIVE;
    m->players[0].batting.presence.base_id = BASE_THIRD;
    m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;

    r->referee.batting_players[1].base_at_pitch_start = BASE_FIRST;
    r->referee.batting_players[1].current_safety_base = BASE_FIRST;
    r->referee.batting_players[1].status = PLAYER_STATUS_WOUND_MARKED;
    m->players[1].batting.presence.base_id = BASE_SECOND;
    m->players[1].batting.presence.state = PLAYER_STATE_ON_BASE;

    r->referee.wounding_evaluation_active = 1;
    r->referee.wounding_evaluation_timer = 1;
    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    r->between_pitch.catch_has_been_made = 1;

    adjudicate_one_frame(ctx);

    ASSERT_EQ(
        BASE_THIRD, (int)r->referee.batting_players[0].current_safety_base,
        "overtaking runner arriving at 3rd acquires 3rd safety"
    );
    ASSERT_EQ(
        PLAYER_STATUS_ACTIVE, (int)r->referee.batting_players[0].status,
        "vacating 2nd on the same tick must NOT falsely mark runner 0 for tuplahaava"
    );
    ASSERT_EQ(
        BASE_SECOND, (int)r->referee.batting_players[1].current_safety_base,
        "wounded runner arriving at vacated 2nd holds 2nd during evaluation"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 2. True same-frame tie at the SAME base resolves deterministically (higher base_at_pitch_start
//    processed first, lower base_at_pitch_start processed last and holds safety).
int test_overtaking_same_frame_tie_resolves_deterministically(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);

    // Player 0 (started HOME) and Player 1 (started FIRST) both newly arrive at 2nd on the same tick.
    r->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
    r->referee.batting_players[0].current_safety_base = BASE_FIRST;
    r->referee.batting_players[0].status = PLAYER_STATUS_ACTIVE;
    m->players[0].batting.presence.base_id = BASE_SECOND;
    m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;

    r->referee.batting_players[1].base_at_pitch_start = BASE_FIRST;
    r->referee.batting_players[1].current_safety_base = BASE_NONE;
    r->referee.batting_players[1].status = PLAYER_STATUS_ACTIVE;
    m->players[1].batting.presence.base_id = BASE_SECOND;
    m->players[1].batting.presence.state = PLAYER_STATE_ON_BASE;

    adjudicate_one_frame(ctx);

    ASSERT_EQ(
        BASE_SECOND, (int)r->referee.batting_players[0].current_safety_base,
        "same-frame tie: lower base_at_pitch_start holds safety"
    );
    ASSERT_EQ(
        BASE_NONE, (int)r->referee.batting_players[1].current_safety_base,
        "same-frame tie: higher base_at_pitch_start is displaced"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 3. §42 displacement when the ball is held at HOME on the exact same tick must NOT burn the
//    displaced run-of-honor batter in update_force_outs — for both confirmed and pending states.
int test_displaced_run_of_honor_not_burnt_when_ball_at_home_same_tick(void)
{
    // Subcase A: confirmed run_of_honor_scored == 1
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        give_ball_to_pitcher(ctx); // ball held at HOME (ballAtBase == 0)
        initialize_referee_from_physical_state(ctx);

        r->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
        r->referee.batting_players[0].current_safety_base = BASE_THIRD;
        r->referee.batting_players[0].run_of_honor_scored = 1;
        r->referee.batting_players[0].status = PLAYER_STATUS_ACTIVE;
        m->players[0].batting.presence.base_id = BASE_THIRD;
        m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;

        // Overtaken runner 1 arrives at 3rd on the same tick ball is at HOME.
        r->referee.batting_players[1].base_at_pitch_start = BASE_SECOND;
        r->referee.batting_players[1].current_safety_base = BASE_SECOND;
        r->referee.batting_players[1].status = PLAYER_STATUS_ACTIVE;
        m->players[1].batting.presence.base_id = BASE_THIRD;
        m->players[1].batting.presence.state = PLAYER_STATE_ON_BASE;

        adjudicate_one_frame(ctx);

        ASSERT_EQ(BASE_THIRD, (int)r->referee.batting_players[1].current_safety_base, "overtaken runner holds 3rd");
        ASSERT_EQ(BASE_NONE, (int)r->referee.batting_players[0].current_safety_base, "batter displaced off 3rd");
        ASSERT_EQ(1, r->referee.batting_players[0].has_scored, "confirmed run-of-honor batter retires via has_scored");
        ASSERT_EQ(
            PLAYER_STATUS_ACTIVE, (int)r->referee.batting_players[0].status,
            "§42 retired batter must NOT be burnt by ball at HOME on the same tick"
        );
        ASSERT_EQ(0, r->half_inning.outs, "no out recorded when §42 batter retires with ball at home");

        cleanup_scenario(ctx);
    }

    // Subcase B: pending run of honor (ball still in flight, not yet grounded)
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        give_ball_to_pitcher(ctx); // ball held at HOME (ballAtBase == 0)
        initialize_referee_from_physical_state(ctx);

        r->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
        r->referee.batting_players[0].current_safety_base = BASE_THIRD;
        r->referee.batting_players[0].has_pending_run_of_honor = 1;
        r->referee.batting_players[0].status = PLAYER_STATUS_ACTIVE;
        m->players[0].batting.presence.base_id = BASE_THIRD;
        m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;

        r->referee.batting_players[1].base_at_pitch_start = BASE_SECOND;
        r->referee.batting_players[1].current_safety_base = BASE_SECOND;
        r->referee.batting_players[1].status = PLAYER_STATUS_ACTIVE;
        m->players[1].batting.presence.base_id = BASE_THIRD;
        m->players[1].batting.presence.state = PLAYER_STATE_ON_BASE;

        adjudicate_one_frame(ctx);

        ASSERT_EQ(BASE_THIRD, (int)r->referee.batting_players[1].current_safety_base, "overtaken runner holds 3rd");
        ASSERT_EQ(BASE_NONE, (int)r->referee.batting_players[0].current_safety_base, "batter displaced off 3rd");
        ASSERT_EQ(0, r->referee.batting_players[0].has_scored, "pending run of honor must not set has_scored early");
        ASSERT_EQ(
            PLAYER_STATUS_ACTIVE, (int)r->referee.batting_players[0].status,
            "displaced pending run-of-honor batter must NOT be burnt at home"
        );
        ASSERT_EQ(0, r->half_inning.outs, "no out recorded for displaced pending run-of-honor batter");

        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

// 4. §30 / §20(1): tactical drop after a WOUND_MARKED runner has already shared an occupied base
//    resolves shared safety cleanly by displacing the prior occupant (WOUND_MARKED_DOUBLE).
int test_tactical_drop_after_tuplahaava_arrival_displaces_prior_occupant(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);

    // Player 1 was prior occupant on 2nd (WOUND_MARKED_DOUBLE); Player 0 arrived (WOUND_MARKED).
    r->referee.batting_players[1].base_at_pitch_start = BASE_SECOND;
    r->referee.batting_players[1].current_safety_base = BASE_SECOND;
    r->referee.batting_players[1].status = PLAYER_STATUS_WOUND_MARKED_DOUBLE;
    m->players[1].batting.presence.base_id = BASE_SECOND;
    m->players[1].batting.presence.state = PLAYER_STATE_ON_BASE;

    r->referee.batting_players[0].base_at_pitch_start = BASE_FIRST;
    r->referee.batting_players[0].current_safety_base = BASE_SECOND;
    r->referee.batting_players[0].status = PLAYER_STATUS_WOUND_MARKED;
    m->players[0].batting.presence.base_id = BASE_SECOND;
    m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;

    r->referee.wounding_evaluation_active = 1;
    r->referee.wounding_evaluation_timer = 5;
    m->ball.hit_ground_to_unwound = 1;

    adjudicate_one_frame(ctx);

    ASSERT_EQ(0, r->referee.wounding_evaluation_active, "tactical drop cancels wounding evaluation");
    ASSERT_EQ(PLAYER_STATUS_ACTIVE, (int)r->referee.batting_players[0].status, "arriving runner becomes ACTIVE");
    ASSERT_EQ(PLAYER_STATUS_ACTIVE, (int)r->referee.batting_players[1].status, "prior occupant becomes ACTIVE");
    ASSERT_EQ(BASE_SECOND, (int)r->referee.batting_players[0].current_safety_base, "arriving runner keeps 2nd safety");
    ASSERT_EQ(
        BASE_NONE, (int)r->referee.batting_players[1].current_safety_base,
        "prior occupant loses 2nd safety so two players never share safety after a drop"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 5. §36: a WOUND_PENDING runner who crossed 2+ bases (started HOME, arrives at 2nd) finalizes
//    as PLAYER_STATUS_WOUNDED instead of remaining stuck in WOUND_PENDING.
int test_wound_pending_finalizes_after_multi_base_advance(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);

    r->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
    r->referee.batting_players[0].current_safety_base = BASE_NONE;
    r->referee.batting_players[0].status = PLAYER_STATUS_WOUND_PENDING;
    m->players[0].batting.presence.base_id = BASE_SECOND;
    m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;

    adjudicate_one_frame(ctx);

    ASSERT_EQ(
        PLAYER_STATUS_WOUNDED, (int)r->referee.batting_players[0].status,
        "WOUND_PENDING runner arriving 2 bases past pitch start must finalize as WOUNDED"
    );
    ASSERT_EQ(BASE_NONE, (int)r->referee.batting_players[0].current_safety_base, "wounded runner holds no safety");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 6. §20: an ACTIVE runner retreating toward a field base (1st/2nd/3rd) where they have lost
//    safety (via §20(1) displacement or §20(3) ball at base) is redirected forward by ENFORCE
//    instead of returning to re-take a base they no longer own.
int test_retreating_runner_who_loses_safety_on_field_base_is_redirected_forward(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    ConsolidationOutput out = {0};

    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);

    // Runner 1 retreating toward 2nd with NO safety on 2nd -> redirected forward (going_forward = 1).
    place_runner_at_base(ctx, 1, BASE_SECOND, 0.3f);
    m->players[1].batting.presence.state = PLAYER_STATE_RUNNING;
    m->players[1].path.going_forward = 0;
    r->referee.batting_players[1].status = PLAYER_STATUS_ACTIVE;
    r->referee.batting_players[1].current_safety_base = BASE_NONE;

    // Control: Runner 2 retreating toward 1st while STILL holding 1st safety -> keeps retreating (0).
    place_runner_at_base(ctx, 2, BASE_FIRST, 0.3f);
    m->players[2].batting.presence.state = PLAYER_STATE_RUNNING;
    m->players[2].path.going_forward = 0;
    r->referee.batting_players[2].status = PLAYER_STATUS_ACTIVE;
    r->referee.batting_players[2].current_safety_base = BASE_FIRST;

    consolidation_update(
        m, ctx->state->field_positions, ctx->state->match_rosters, ctx->state->game_conclusion, r, &out
    );

    ASSERT_EQ(
        1, m->players[1].path.going_forward,
        "retreating runner without safety on 2nd must be redirected forward toward 3rd"
    );
    ASSERT_EQ(
        0, m->players[2].path.going_forward, "control: retreating runner who still holds 1st safety keeps returning"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 7. §42 pending run-of-honor displaced off 3rd while ball is in flight:
//    (a) if the ball lands FOUL, pending run is voided without setting has_scored (foul reset can restore);
//    (b) if the ball is CAUGHT (koppi), both runners wound cleanly with 0 runs, 0 outs, and has_scored == 0.
int test_displaced_pending_run_of_honor_foul_and_koppi_void_cleanly(void)
{
    // Subcase A: Foul landing voids pending run without setting has_scored.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);

        // Batter 0 already displaced off 3rd while awaiting fair/foul verdict; Runner 1 holds 3rd.
        r->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
        r->referee.batting_players[0].current_safety_base = BASE_NONE;
        r->referee.batting_players[0].has_pending_run_of_honor = 1;
        r->referee.batting_players[0].status = PLAYER_STATUS_ACTIVE;
        m->players[0].batting.presence.base_id = BASE_THIRD;
        m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;

        r->referee.batting_players[1].base_at_pitch_start = BASE_SECOND;
        r->referee.batting_players[1].current_safety_base = BASE_THIRD;
        r->referee.batting_players[1].status = PLAYER_STATUS_ACTIVE;
        m->players[1].batting.presence.base_id = BASE_THIRD;
        m->players[1].batting.presence.state = PLAYER_STATE_ON_BASE;

        // First bounce lands out of bounds (foul).
        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        r->between_pitch.has_ball_hit_ground = 0;
        r->between_pitch.catch_has_been_made = 0;
        m->ball.location = (Vector3D){100.0f, 0.0f, -20.0f};
        m->events.ball_hit_ground = 1;

        adjudicate_one_frame(ctx);

        ASSERT_EQ(FOUL_STATE_DETECTED, (int)r->referee.foul_state, "out-of-bounds bounce detects foul");
        ASSERT_EQ(0, r->referee.batting_players[0].has_pending_run_of_honor, "foul voids pending run of honor");
        ASSERT_EQ(0, r->referee.batting_players[0].run_of_honor_scored, "foul does not award run of honor");
        ASSERT_EQ(0, r->referee.batting_players[0].has_scored, "foul must NOT set has_scored on displaced batter");
        ASSERT_EQ(0, r->half_inning.runs_in_inning, "zero runs scored on foul");

        cleanup_scenario(ctx);
    }

    // Subcase B: Koppi catch wounds displaced pending run-of-honor batter without burning or scoring.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);

        r->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
        r->referee.batting_players[0].current_safety_base = BASE_NONE;
        r->referee.batting_players[0].has_pending_run_of_honor = 1;
        r->referee.batting_players[0].status = PLAYER_STATUS_ACTIVE;
        m->players[0].batting.presence.base_id = BASE_THIRD;
        m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;

        r->referee.batting_players[1].base_at_pitch_start = BASE_SECOND;
        r->referee.batting_players[1].current_safety_base = BASE_THIRD;
        r->referee.batting_players[1].status = PLAYER_STATUS_ACTIVE;
        m->players[1].batting.presence.base_id = BASE_THIRD;
        m->players[1].batting.presence.state = PLAYER_STATE_ON_BASE;

        // Fly ball caught by outfielder 16 -> start wounding evaluation, then confirm after timer.
        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        r->between_pitch.has_ball_hit_ground = 0;
        r->between_pitch.catch_has_been_made = 0;
        m->ball.holder = 16;
        m->ball.location = (Vector3D){0.0f, 1.5f, -60.0f};
        m->events.catch_made = 1;

        adjudicate_one_frame(ctx);
        ASSERT_EQ(
            PLAYER_STATUS_WOUND_MARKED, (int)r->referee.batting_players[0].status,
            "koppi marks displaced pending-honor batter WOUND_MARKED"
        );
        ASSERT_EQ(
            PLAYER_STATUS_WOUND_MARKED, (int)r->referee.batting_players[1].status,
            "koppi marks overtaken runner WOUND_MARKED"
        );

        // Advance past the 1-second wounding evaluation window to confirm the catch.
        for (int f = 0; f < 55; f++) {
            adjudicate_one_frame(ctx);
        }

        ASSERT_EQ(PLAYER_STATUS_WOUNDED, (int)r->referee.batting_players[0].status, "batter confirmed WOUNDED");
        ASSERT_EQ(PLAYER_STATUS_WOUNDED, (int)r->referee.batting_players[1].status, "runner confirmed WOUNDED");
        ASSERT_EQ(0, r->referee.batting_players[0].has_pending_run_of_honor, "koppi voids pending run of honor");
        ASSERT_EQ(0, r->referee.batting_players[0].has_scored, "koppi must NOT set has_scored");
        ASSERT_EQ(0, r->half_inning.runs_in_inning, "zero runs scored on koppi");
        ASSERT_EQ(0, r->half_inning.outs, "zero outs recorded on koppi");

        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

/*
 * CONTRACT (§42 + §8):
 *   1. Reaching 3rd from home without hitting the ball (bat_outcome != BAT_OUTCOME_HIT) never
 *      awards a run of honor (§42 "omalla osutulla lyönnillään").
 *   2. In the home-run contest (period >= 4), a confirmed run of honor retires the batter off 3rd
 *      immediately (has_scored = 1, current_safety_base = BASE_NONE) so no tuplajuoksu is possible
 *      (§8 "Tuplajuoksumahdollisuutta kunniajuoksun tehneellä pelaajalla ei ole, vaan hän poistuu
 *      kolmospesältä") — both on direct fair-ground arrival and on pending-fly fair landing.
 */
int test_run_of_honor_requires_batted_hit_and_retires_in_contest(void)
{
    // Subcase A: batter reaches 3rd on a taken pitch (BAT_OUTCOME_NONE) -> NO run of honor.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);

        r->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
        r->referee.batting_players[0].current_safety_base = BASE_THIRD;
        r->between_pitch.bat_outcome = BAT_OUTCOME_NONE;
        r->between_pitch.has_ball_hit_ground = 1;
        m->events.player_arrived_at_base = 1;

        adjudicate_one_frame(ctx);

        ASSERT_EQ(0, r->referee.batting_players[0].run_of_honor_scored, "non-hit must not award run of honor");
        ASSERT_EQ(0, r->half_inning.runs_in_inning, "zero runs scored without a batted hit");
        cleanup_scenario(ctx);
    }

    // Subcase B: home-run contest direct arrival at 3rd on a fair hit -> 1 run + batter retires off 3rd immediately.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        r->scoreboard.period = 4;
        r->scoreboard.pair_count = 5;

        place_runner_at_base(ctx, 1, BASE_THIRD, 0.0f);
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);

        r->referee.batting_players[1].base_at_pitch_start = BASE_HOME;
        r->referee.batting_players[1].current_safety_base = BASE_THIRD;
        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        r->between_pitch.has_ball_hit_ground = 1;
        m->events.player_arrived_at_base = 1;

        adjudicate_one_frame(ctx);

        ASSERT_EQ(1, r->referee.batting_players[1].run_of_honor_scored, "contest batted hit awards run of honor");
        ASSERT_EQ(1, r->half_inning.runs_in_inning, "1 run scored on contest run of honor");
        ASSERT_EQ(
            1, r->referee.batting_players[1].has_scored,
            "§8: contest run-of-honor batter retires immediately (no tuplajuoksu)"
        );
        ASSERT_EQ(
            BASE_NONE, (int)r->referee.batting_players[1].current_safety_base,
            "§8: contest run-of-honor batter leaves 3rd base"
        );
        cleanup_scenario(ctx);
    }

    // Subcase C: home-run contest pending run of honor cashed when fair fly lands -> retires off 3rd immediately.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        r->scoreboard.period = 4;
        r->scoreboard.pair_count = 5;

        place_runner_at_base(ctx, 1, BASE_THIRD, 0.0f);
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);

        r->referee.batting_players[1].base_at_pitch_start = BASE_HOME;
        r->referee.batting_players[1].current_safety_base = BASE_THIRD;
        r->referee.batting_players[1].has_pending_run_of_honor = 1;
        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        r->between_pitch.has_ball_hit_ground = 0;
        m->ball.location = (Vector3D){0.0f, 0.0f, -60.0f};
        m->events.ball_hit_ground = 1;

        adjudicate_one_frame(ctx);

        ASSERT_EQ(
            1, r->referee.batting_players[1].run_of_honor_scored, "pending contest run of honor cashes on landing"
        );
        ASSERT_EQ(1, r->half_inning.runs_in_inning, "1 run scored on fair landing");
        ASSERT_EQ(
            1, r->referee.batting_players[1].has_scored,
            "§8: pending contest run-of-honor batter retires immediately on fair landing"
        );
        ASSERT_EQ(
            BASE_NONE, (int)r->referee.batting_players[1].current_safety_base,
            "§8: pending contest run-of-honor batter leaves 3rd on fair landing"
        );
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

/*
 * CONTRACT (§36 koppi & tuplahaava cases):
 *   A. A strike-3 batter who already lost BASE_HOME safety (§18(1)) while still physically at
 *      BASE_HOME is NOT safe from a fly catch — koppi marks them WOUND_MARKED (and wounds them
 *      once confirmed), while a runner still holding safety on 1st base remains safe unless
 *      joined at 1st by the wounded batter (tuplahaava).
 *   B. A runner displaced off their starting base (§20(1)) who is still physically at that base
 *      is likewise NOT safe from a fly catch.
 */
int test_koppi_wounds_strike_three_batter_still_at_home_and_tuplahaava_cases(void)
{
    // Subcase A: Strike-3 batter still physically AT_BAT (current_safety_base == BASE_NONE) on fly catch.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        setup_batter_at_home(ctx, 0);
        place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);

        r->half_inning.strikes = 3;
        r->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
        r->referee.batting_players[0].current_safety_base = BASE_NONE; // §18(1) safety already stripped
        r->referee.batting_players[0].status = PLAYER_STATUS_ACTIVE;

        r->referee.batting_players[1].base_at_pitch_start = BASE_FIRST;
        r->referee.batting_players[1].current_safety_base = BASE_FIRST; // held 1st safely
        r->referee.batting_players[1].status = PLAYER_STATUS_ACTIVE;

        // Fly ball caught on the fly by outfielder 16.
        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        r->between_pitch.has_ball_hit_ground = 0;
        r->between_pitch.catch_has_been_made = 0;
        m->ball.holder = 16;
        m->ball.location = (Vector3D){0.0f, 1.5f, -55.0f};
        m->events.catch_made = 1;

        adjudicate_one_frame(ctx);

        ASSERT_EQ(
            PLAYER_STATUS_WOUND_MARKED, (int)r->referee.batting_players[0].status,
            "§36/§18(1): strike-3 batter without BASE_HOME safety must be marked WOUND_MARKED on koppi"
        );
        ASSERT_EQ(
            PLAYER_STATUS_ACTIVE, (int)r->referee.batting_players[1].status,
            "§36: runner who never left 1st stays safe on koppi while batter is still at home"
        );

        // ENFORCE sends a strike-3 batter running off home; advance past the evaluation window so
        // they transition to WOUND_PENDING while en route to 1st (1st runner stays safe until arrival).
        m->players[0].batting.presence.state = PLAYER_STATE_RUNNING;
        for (int f = 0; f < 55; f++)
            adjudicate_one_frame(ctx);
        ASSERT_EQ(
            PLAYER_STATUS_WOUND_PENDING, (int)r->referee.batting_players[0].status,
            "§36: strike-3 batter transitions to WOUND_PENDING until arriving at 1st"
        );
        ASSERT_EQ(
            PLAYER_STATUS_ACTIVE, (int)r->referee.batting_players[1].status, "1st runner stays safe before arrival"
        );

        // Now batter reaches 1st base -> tuplahaava wounds BOTH batter and prior occupant on 1st!
        m->players[0].batting.presence.base_id = BASE_FIRST;
        m->players[0].batting.presence.state = PLAYER_STATE_ON_BASE;
        adjudicate_one_frame(ctx);
        ASSERT_EQ(PLAYER_STATUS_WOUNDED, (int)r->referee.batting_players[0].status, "batter finalized WOUNDED at 1st");
        ASSERT_EQ(
            PLAYER_STATUS_WOUNDED, (int)r->referee.batting_players[1].status,
            "§36 tuplahaava: prior occupant on 1st is also wounded when WOUND_PENDING batter arrives"
        );
        cleanup_scenario(ctx);
    }

    // Subcase B: Displaced runner still physically at base_at_pitch_start (current_safety_base == BASE_NONE)
    // is marked WOUND_MARKED on koppi rather than treated as safe.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);

        r->referee.batting_players[1].base_at_pitch_start = BASE_FIRST;
        r->referee.batting_players[1].current_safety_base = BASE_NONE; // lost safety via displacement or §20(3)
        r->referee.batting_players[1].status = PLAYER_STATUS_ACTIVE;

        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        r->between_pitch.has_ball_hit_ground = 0;
        r->between_pitch.catch_has_been_made = 0;
        m->ball.holder = 16;
        m->ball.location = (Vector3D){0.0f, 1.5f, -55.0f};
        m->events.catch_made = 1;

        adjudicate_one_frame(ctx);

        ASSERT_EQ(
            PLAYER_STATUS_WOUND_MARKED, (int)r->referee.batting_players[1].status,
            "§36: runner who lost safety on starting base is NOT safe from koppi"
        );
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}
