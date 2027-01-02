#include "scenario_builder.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "intent_channel.h"
#include "ingest.h"
#include "actualize.h"
#include "referee.h"
#include "rules_pure/base_control.h"
#include "game_reset.h"
#include "actions_pure/pitching_physics.h"
#include "runner_paths.h"
#include "ball_flight.h"
#include "ball_catch.h"
#include "tick_outputs.h"
#include <math.h>
#include <string.h>

/**
 * CONTRACT: a base-run command is for the runner holding that base at the top of the tick.
 *
 * The gate asks who holds the base and binds the command to that player; with nobody there it refuses,
 * and the actualizer is never asked to move nobody. The binding is the frame-top reading by
 * construction: holding a base is the referee's safety plus the player's base_id, and nothing between
 * the gate and the base running can change either for a player who already holds one.
 */

static void tick(ScenarioContext* ctx)
{
    {
        IngestedCommands ingested =
            ingest_intents(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ctx->state->channels);
        actualize(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ingested);
    }
}

static void order_command(ScenarioContext* ctx, BaseID base, RunnerOrder order)
{
    intent_push(
        &ctx->state->channels.batting,
        (IntentMessage){.kind = INTENT_RUNNER_ORDER, .as.runner_order = {.base = base, .order = order}}
    );
}

static void lead_command(ScenarioContext* ctx, BaseID base, float metres)
{
    intent_push(
        &ctx->state->channels.batting,
        (IntentMessage){.kind = INTENT_RUNNER_LEAD, .as.runner_lead = {.base = base, .metres = metres}}
    );
}

// The batting side reduced to one settled runner, holding first.
static int one_runner_on_first(ScenarioContext* ctx)
{
    MatchSession* m = ctx->state->match;
    RefereeState* referee = &ctx->state->rules->referee;
    initialize_referee_from_physical_state(ctx);
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        m->players[i].batting.presence.state = PLAYER_STATE_IDLE;
        m->players[i].batting.presence.base_id = BASE_NONE;
        referee->batting_players[i].current_safety_base = BASE_NONE;
    }
    const int runner = 3;
    m->players[runner].batting.presence.base_id = BASE_FIRST;
    m->players[runner].batting.presence.state = PLAYER_STATE_ON_BASE;
    m->players[runner].motion.moving = 0;
    referee->batting_players[runner].current_safety_base = BASE_FIRST;
    referee->batting_players[runner].base_at_pitch_start = BASE_FIRST;
    referee->batting_players[runner].status = PLAYER_STATUS_ACTIVE;
    return runner;
}

int test_a_base_run_needs_a_runner(void)
{
    ScenarioContext* ctx = create_scenario();
    one_runner_on_first(ctx);
    MatchSession* m = ctx->state->match;

    MatchSession before;
    memcpy(&before, m, sizeof(MatchSession));
    order_command(ctx, BASE_SECOND, RUNNER_ORDER_NOW); // nobody holds second
    order_command(ctx, BASE_THIRD, RUNNER_ORDER_RETURN); // ...or third
    tick(ctx);
    MatchSession refused;
    memcpy(&refused, m, sizeof(MatchSession));

    memcpy(m, &before, sizeof(MatchSession));
    tick(ctx);
    ASSERT(memcmp(&refused, m, sizeof(MatchSession)) == 0, "commands for empty bases change nothing at all");

    // Control: the runner who does hold a base is armed by the same command.
    memcpy(m, &before, sizeof(MatchSession));
    order_command(ctx, BASE_FIRST, RUNNER_ORDER_WITH_PITCH);
    tick(ctx);
    ASSERT_EQ(1, m->runner_commitments.armed[BASE_FIRST], "the runner on first is armed to go on the pitch");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// A command for a base that does not exist, or an order/lead outside its domain, is malformed: a
// broken producer, which fails the frame through the state validator rather than being told no.
int test_a_base_run_for_no_base_is_malformed(void)
{
    ScenarioContext* ctx = create_scenario();
    one_runner_on_first(ctx);
    order_command(ctx, (BaseID)BASE_COUNT, RUNNER_ORDER_WITH_PITCH);
    tick(ctx);
    ASSERT_EQ(1, ctx->state->channels.batting.malformed, "a base outside the field is flagged as malformed");
    cleanup_scenario(ctx);

    ctx = create_scenario();
    one_runner_on_first(ctx);
    order_command(ctx, BASE_FIRST, (RunnerOrder)(RUNNER_ORDER_RETURN + 1));
    tick(ctx);
    ASSERT_EQ(1, ctx->state->channels.batting.malformed, "an order outside RunnerOrder is flagged as malformed");
    cleanup_scenario(ctx);

    ctx = create_scenario();
    one_runner_on_first(ctx);
    order_command(ctx, BASE_FIRST, RUNNER_ORDER_NONE);
    tick(ctx);
    ASSERT_EQ(1, ctx->state->channels.batting.malformed, "RUNNER_ORDER_NONE is flagged as malformed");
    cleanup_scenario(ctx);

    ctx = create_scenario();
    one_runner_on_first(ctx);
    lead_command(ctx, BASE_FIRST, NAN);
    tick(ctx);
    ASSERT_EQ(1, ctx->state->channels.batting.malformed, "non-finite lead distance is flagged as malformed");
    cleanup_scenario(ctx);

    ctx = create_scenario();
    one_runner_on_first(ctx);
    lead_command(ctx, (BaseID)BASE_COUNT, 1.0f);
    tick(ctx);
    ASSERT_EQ(1, ctx->state->channels.batting.malformed, "lead on an out-of-range base is flagged as malformed");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// §32: before the turn's first pitch leaves the lukkari's hand, the batter may not commit to leave home
// (refused at the INGEST gate with RULE_BASE_RUN_BATTER_NEEDS_FIRST_PITCH), while arming (WITH_PITCH)
// and disarming (STAY / RETURN) stay allowed. Once batter_may_leave_home == 1, RUNNER_ORDER_NOW succeeds.
int test_batter_cannot_commit_before_first_pitch_but_may_arm(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    setup_batter_at_home(ctx, 0);
    initialize_referee_from_physical_state(ctx);
    r->half_inning.batter_may_leave_home = 0;

    // 1. RUNNER_ORDER_NOW before the first pitch is refused at the gate — World untouched.
    MatchSession before;
    memcpy(&before, m, sizeof(MatchSession));
    order_command(ctx, BASE_HOME, RUNNER_ORDER_NOW);
    IngestedCommands ingested = ingest_intents(m, r, ctx->state->field_positions, &ctx->state->channels);
    ASSERT_EQ(
        RUNNER_ORDER_NONE, (int)ingested.runner_order[BASE_HOME],
        "gate refuses RUNNER_ORDER_NOW from BASE_HOME before first pitch"
    );
    actualize(m, r, ctx->state->field_positions, &ingested);
    ASSERT(memcmp(&before, m, sizeof(MatchSession)) == 0, "refused home commit changes nothing in MatchSession");

    // 2. RUNNER_ORDER_WITH_PITCH while settled at bat still arms the batter without leaving home.
    order_command(ctx, BASE_HOME, RUNNER_ORDER_WITH_PITCH);
    tick(ctx);
    ASSERT_EQ(1, m->runner_commitments.armed[BASE_HOME], "RUNNER_ORDER_WITH_PITCH arms batter before first pitch");
    ASSERT_EQ(PLAYER_STATE_AT_BAT, (int)m->players[0].batting.presence.state, "arming keeps batter AT_BAT");
    ASSERT_EQ(0, m->players[0].path.going_forward, "arming never moves batter off home");

    // 3. RUNNER_ORDER_STAY while settled disarms cleanly.
    order_command(ctx, BASE_HOME, RUNNER_ORDER_STAY);
    tick(ctx);
    ASSERT_EQ(0, m->runner_commitments.armed[BASE_HOME], "RUNNER_ORDER_STAY disarms batter before first pitch");

    // 4. Control: once §32 grants the right, RUNNER_ORDER_NOW passes the gate and sends the batter toward 1st.
    r->half_inning.batter_may_leave_home = 1;
    order_command(ctx, BASE_HOME, RUNNER_ORDER_NOW);
    ingested = ingest_intents(m, r, ctx->state->field_positions, &ctx->state->channels);
    ASSERT_EQ(
        RUNNER_ORDER_NOW, (int)ingested.runner_order[BASE_HOME],
        "gate admits RUNNER_ORDER_NOW once batter_may_leave_home == 1"
    );
    actualize(m, r, ctx->state->field_positions, &ingested);
    ASSERT_EQ(PLAYER_STATE_RUNNING, (int)m->players[0].batting.presence.state, "batter leaves home in RUNNING");
    ASSERT_EQ(1, m->players[0].path.going_forward, "batter runs forward toward first");
    ASSERT_EQ(BATTING_CYCLE_CLOSED, (int)m->at_bat.cycle, "leaving home closes the batting cycle");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Law 3 (frame-top fairness): on the exact tick a pitch is released in ACTUALIZE, batter_may_leave_home
// is still 0 at the top of the tick (INGEST), so RUNNER_ORDER_NOW on that frame is refused. On the next
// tick — once ADJUDICATE has promoted events.pitch_released into batter_may_leave_home == 1 — it passes.
int test_batter_commit_on_pitch_release_tick_is_refused_at_frame_top(void)
{
    RefereeCalls calls;
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    setup_batter_at_home(ctx, 0);
    give_ball_to_pitcher(ctx);
    initialize_referee_from_physical_state(ctx);
    r->half_inning.batter_may_leave_home = 0;

    // Position the pitcher's windup one tick before release.
    const float power = 0.5f;
    m->catching_action = (CatchingAction){
        .kind = CATCHING_ACTION_PITCHING,
        .timer = pitch_windup_total_frames(power) - 1,
        .as.pitch = {.power = power, .aimed = 1, .direction = 0.0f},
    };

    // Frame T: RUNNER_ORDER_NOW arrives on the exact release tick.
    order_command(ctx, BASE_HOME, RUNNER_ORDER_NOW);
    IngestedCommands ingested = ingest_intents(m, r, ctx->state->field_positions, &ctx->state->channels);
    ASSERT_EQ(
        RUNNER_ORDER_NONE, (int)ingested.runner_order[BASE_HOME], "gate reads frame-top batter_may_leave_home == 0"
    );
    actualize(m, r, ctx->state->field_positions, &ingested);
    ASSERT_EQ(1, m->events.pitch_released, "actualize releases the pitch on frame T");
    ASSERT_EQ(PLAYER_STATE_AT_BAT, (int)m->players[0].batting.presence.state, "batter does not break on release frame");

    // ADJUDICATE promotes pitch_released into legal batter_may_leave_home = 1.
    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );
    ASSERT_EQ(1, r->half_inning.batter_may_leave_home, "referee grants §32 right on pitch_released");

    // Frame T+1: RUNNER_ORDER_NOW now passes and sends the batter toward 1st.
    order_command(ctx, BASE_HOME, RUNNER_ORDER_NOW);
    tick(ctx);
    ASSERT_EQ(PLAYER_STATE_RUNNING, (int)m->players[0].batting.presence.state, "batter may commit on frame T+1");
    ASSERT_EQ(1, m->players[0].path.going_forward, "batter runs forward on frame T+1");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Legal lifetime of HalfInningState.batter_may_leave_home:
//   - starts 0; set to 1 by referee on pitch_released
//   - preserved across 1st/2nd-strike foul resets (normal play and contest)
//   - cleared to 0 on 3rd-strike foul burn, on batter_entered, and on inning reset
int test_batter_leave_home_lifecycle_through_referee(void)
{
    RefereeCalls calls;
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    setup_batter_at_home(ctx, 0);
    initialize_referee_from_physical_state(ctx);
    ASSERT_EQ(0, r->half_inning.batter_may_leave_home, "starts 0 before first pitch");

    // Pitch released → 1.
    m->events.pitch_released = 1;
    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );
    m->events.pitch_released = 0;
    ASSERT_EQ(1, r->half_inning.batter_may_leave_home, "pitch_released grants batter_may_leave_home");

    // 1st-strike foul reset leaves batter_may_leave_home == 1 intact even after reset_for_foul_play wipes AtBat.
    r->referee.foul_state = FOUL_STATE_DETECTED;
    r->referee.foul_timer = 1000;
    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );
    ASSERT_EQ(FOUL_STATE_RESETTING, (int)r->referee.foul_state, "foul transitions to RESETTING");
    reset_for_foul_play(m, ctx->state->field_positions, r);
    referee_finalize(m, &r->referee, &r->between_pitch);
    ASSERT_EQ(1, r->half_inning.batter_may_leave_home, "1st-strike foul reset preserves batter_may_leave_home");

    // New batter entering clears batter_may_leave_home to 0.
    m->events.batter_entered = 1;
    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );
    m->events.batter_entered = 0;
    ASSERT_EQ(0, r->half_inning.batter_may_leave_home, "batter_entered clears batter_may_leave_home");

    // 3rd-strike foul burn clears batter_may_leave_home to 0 immediately on detection.
    r->half_inning.strikes = 2;
    m->events.pitch_released = 1;
    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );
    m->events.pitch_released = 0;
    ASSERT_EQ(1, r->half_inning.batter_may_leave_home, "pitch_released grants right before 3rd-strike foul");

    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    r->between_pitch.catch_has_been_made = 0;
    r->between_pitch.has_ball_hit_ground = 0;
    m->ball.location = (Vector3D){200.0f, 0.0f, 200.0f};
    m->events.ball_hit_ground = 1;
    update_referee(
        m, ctx->state->field_positions, &r->referee, &r->half_inning, &r->between_pitch, &r->scoreboard,
        &r->homerun_contest, &r->record, &calls
    );
    m->events.ball_hit_ground = 0;
    ASSERT_EQ(0, r->half_inning.batter_may_leave_home, "3rd-strike foul burn clears batter_may_leave_home");

    // Inning reset clears batter_may_leave_home to 0.
    r->half_inning.batter_may_leave_home = 1;
    referee_reset_for_new_inning(&r->referee, &r->half_inning, &r->between_pitch);
    ASSERT_EQ(0, r->half_inning.batter_may_leave_home, "referee_reset_for_new_inning clears batter_may_leave_home");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// §18(1) / §34: receiving a 3rd strike strips BASE_HOME safety immediately, so:
//   (a) the batter is forced toward 1st base,
//   (b) INTENT_BASE_RUN { BASE_HOME, RUN_BACK } is refused at the INGEST gate, and
//   (c) a ball held at 1st base burns the batter under §33 even while still physically AT_BAT.
int test_strike_three_strips_home_safety_blocks_retreat_and_allows_first_base_burn(void)
{
    // Part A + B: 3rd strike strips BASE_HOME safety, starts run to 1st, and gate refuses RUN_BACK.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        setup_batter_at_home(ctx, 0);
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);
        r->half_inning.strikes = 2;

        // 3rd strike via bat contact while ball is away from any base.
        m->ball.holder = -1;
        m->ball.location = (Vector3D){0.0f, 3.0f, -20.0f};
        m->events.ball_hit_by_bat = 1;
        simulate_frames(ctx, 1);

        ASSERT_EQ(3, r->half_inning.strikes, "setup: 3rd strike recorded");
        ASSERT_EQ(
            BASE_NONE, (int)r->referee.batting_players[0].current_safety_base,
            "§18(1): 3rd strike must strip BASE_HOME safety immediately"
        );
        ASSERT_EQ(
            -1, get_base_controller(m, &r->referee, BASE_HOME),
            "§18(1): stripped strike-3 batter no longer controls BASE_HOME"
        );
        ASSERT_EQ(
            PLAYER_STATE_RUNNING, (int)m->players[0].batting.presence.state,
            "ENFORCE sends strike-3 batter running toward 1st"
        );
        ASSERT_EQ(1, m->players[0].path.going_forward, "strike-3 batter runs forward toward 1st");

        // Attempting RUNNER_ORDER_RETURN to BASE_HOME must be refused at the INGEST gate.
        order_command(ctx, BASE_HOME, RUNNER_ORDER_RETURN);
        IngestedCommands ingested = ingest_intents(m, r, ctx->state->field_positions, &ctx->state->channels);
        ASSERT_EQ(
            RUNNER_ORDER_NONE, (int)ingested.runner_order[BASE_HOME],
            "§18(1)/§34: gate refuses RUNNER_ORDER_RETURN on strike-3 batter"
        );
        actualize(m, r, ctx->state->field_positions, &ingested);
        ASSERT_EQ(1, m->players[0].path.going_forward, "batter continues forward after refused RETURN");

        cleanup_scenario(ctx);
    }

    // Part C: §18(1) note — a ball held at 1st base burns the strike-3 batter even while still AT_BAT.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        setup_batter_at_home(ctx, 0);
        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);

        // Place ball in 1st baseman's hand at 1st base; batter has just lost BASE_HOME safety on strike 3
        // while still physically AT_BAT.
        const int firstBaseman = m->fielding_posts.baseman[BASE_FIRST];
        m->players[firstBaseman].body.location = ctx->state->field_positions->first_base;
        m->ball.holder = firstBaseman;
        m->ball.location = ctx->state->field_positions->first_base;
        r->half_inning.strikes = 3;
        r->referee.batting_players[0].current_safety_base = BASE_NONE;

        simulate_frames(ctx, 1);

        ASSERT_EQ(
            PLAYER_STATUS_OUT, (int)r->referee.batting_players[0].status,
            "§18(1)/§33: ball at 1st burns strike-3 batter even while still AT_BAT"
        );
        ASSERT_EQ(1, r->half_inning.outs, "burn increments outs");

        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

// §34 / §36: a WOUND_PENDING batter who was retreating toward BASE_HOME has lost BASE_HOME safety
// and must be redirected forward toward 1st by ENFORCE rather than returning to AT_BAT.
int test_wound_pending_retreating_batter_is_redirected_forward(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    setup_batter_at_home(ctx, 0);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    // Batter ran partway toward 1st, turned around (going_forward == 0), and was just confirmed
    // WOUND_PENDING (safety stripped to BASE_NONE) by a koppi.
    m->players[0].batting.presence.base_id = BASE_HOME;
    m->players[0].batting.presence.state = PLAYER_STATE_RUNNING;
    m->players[0].path.going_forward = 0;
    m->players[0].body.location = (Vector3D){-5.0f, BALL_HEIGHT_WITH_PLAYER, -5.0f};
    r->referee.batting_players[0].status = PLAYER_STATUS_WOUND_PENDING;
    r->referee.batting_players[0].current_safety_base = BASE_NONE;

    simulate_frames(ctx, 1);

    ASSERT_EQ(
        1, m->players[0].path.going_forward,
        "ENFORCE must redirect a WOUND_PENDING batter retreating toward home forward to 1st"
    );
    ASSERT_NE(
        PLAYER_STATE_AT_BAT, (int)m->players[0].batting.presence.state,
        "WOUND_PENDING batter must never re-enter PLAYER_STATE_AT_BAT"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// A runner told in the flight leads off first or second as at any order. When the pitch comes down unhit the order
// lapses, and he goes back to his base rather than stand off it with nothing to wait for.
int test_an_order_given_in_the_flight_lapses_with_the_pitch(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    setup_batter_at_home(ctx, 0);
    place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
    m->players[1].body.location = ctx->state->field_positions->first_base_run;
    m->players[1].body.previous_location = m->players[1].body.location;
    give_ball_to_pitcher(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    perform_pitch(ctx, 0.0f);
    simulate_frames(ctx, 1);
    ASSERT_EQ(1, m->ball.pitch_in_flight, "setup: the pitch is in the air");

    order_command(ctx, BASE_FIRST, RUNNER_ORDER_WITH_PITCH);
    lead_command(ctx, BASE_FIRST, FIRST_BASE_LEAD_METRES);
    simulate_frames(ctx, 1);
    const PlayerInfo* runner = &m->players[1];
    ASSERT_EQ(1, m->runner_commitments.armed[BASE_FIRST], "the order stands");
    ASSERT(runner->path.lead_metres > 0.0f, "and the declared lead stands");

    int saw_leading = 0;
    for (int i = 0; i < 600 && m->ball.pitch_in_flight; i++) {
        simulate_frames(ctx, 1);
        if (runner->batting.presence.state == PLAYER_STATE_LEADING) saw_leading = 1;
    }
    ASSERT_EQ(1, saw_leading, "he steps past the 3 m arc into LEADING during the pitch");
    ASSERT_EQ(0, m->ball.pitch_in_flight, "the pitch comes down unhit");
    ASSERT_EQ(0, m->runner_commitments.armed[BASE_FIRST], "the order lapses with it");
    ASSERT(runner->path.lead_metres > 0.0f, "standing lead remains independent of the lapsed arm");
    ASSERT_EQ(BASE_FIRST, (int)runner->batting.presence.base_id, "and he still holds 1st base");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Repeat-safety & split place/order contract:
//   - Restating any RunnerOrder or RunnerLead 3x in one frame or across frames produces byte-identical World.
//   - Repeating RUNNER_ORDER_WITH_PITCH while already LEADING never commits a run (unlike old RUN_FORWARD).
//   - INTENT_RUNNER_LEAD is refused on HOME/THIRD with RULE_RUNNER_LEAD_ONLY_FIRST_OR_SECOND.
//   - Same-tick lead + RUNNER_ORDER_NOW lets NOW cleanly supersede the lead.
int test_runner_order_and_lead_are_repeat_safe_and_gated(void)
{
    // 1. Lead gate refusals on BASE_HOME and BASE_THIRD, and on empty 2nd base.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        setup_batter_at_home(ctx, 0);
        place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
        place_runner_at_base(ctx, 3, BASE_THIRD, 0.0f);
        initialize_referee_from_physical_state(ctx);

        lead_command(ctx, BASE_HOME, 1.5f);
        lead_command(ctx, BASE_SECOND, 1.5f);
        IngestedCommands ing = ingest_intents(m, r, ctx->state->field_positions, &ctx->state->channels);
        ASSERT_EQ(0, ing.runner_lead_declared[BASE_HOME], "cannot lead off HOME");
        ASSERT_EQ(0, ing.runner_lead_declared[BASE_SECOND], "cannot lead off empty SECOND");

        int saw_home_only_1st_2nd = 0;
        int saw_needs_runner = 0;
        for (int i = 0; i < ing.refusals.count; i++) {
            if (ing.refusals.items[i].rule == RULE_RUNNER_LEAD_ONLY_FIRST_OR_SECOND) saw_home_only_1st_2nd++;
            if (ing.refusals.items[i].rule == RULE_BASE_RUN_NEEDS_A_RUNNER) saw_needs_runner++;
        }
        ASSERT_EQ(1, saw_home_only_1st_2nd, "HOME records RULE_RUNNER_LEAD_ONLY_FIRST_OR_SECOND");
        ASSERT_EQ(1, saw_needs_runner, "empty SECOND records RULE_BASE_RUN_NEEDS_A_RUNNER");

        lead_command(ctx, BASE_THIRD, 1.5f);
        ing = ingest_intents(m, r, ctx->state->field_positions, &ctx->state->channels);
        ASSERT_EQ(0, ing.runner_lead_declared[BASE_THIRD], "cannot lead off THIRD");
        int saw_third_only_1st_2nd = 0;
        for (int i = 0; i < ing.refusals.count; i++) {
            if (ing.refusals.items[i].rule == RULE_RUNNER_LEAD_ONLY_FIRST_OR_SECOND) saw_third_only_1st_2nd++;
        }
        ASSERT_EQ(1, saw_third_only_1st_2nd, "THIRD records RULE_RUNNER_LEAD_ONLY_FIRST_OR_SECOND");
        cleanup_scenario(ctx);
    }

    // 2. Same-frame 1x vs 3x repeat-safety for every RunnerOrder and RunnerLead value.
    const RunnerOrder orders[] = {RUNNER_ORDER_STAY, RUNNER_ORDER_WITH_PITCH, RUNNER_ORDER_NOW, RUNNER_ORDER_RETURN};
    for (int k = 0; k < 4; k++) {
        ScenarioContext* once = create_scenario();
        ScenarioContext* thrice = create_scenario();
        one_runner_on_first(once);
        one_runner_on_first(thrice);
        once->state->match->players[3].body.location = once->state->field_positions->first_base_run;
        thrice->state->match->players[3].body.location = thrice->state->field_positions->first_base_run;

        order_command(once, BASE_FIRST, orders[k]);
        tick(once);

        for (int rep = 0; rep < 3; rep++)
            order_command(thrice, BASE_FIRST, orders[k]);
        tick(thrice);

        ASSERT(
            memcmp(once->state->match, thrice->state->match, sizeof(MatchSession)) == 0,
            "3x same-frame RunnerOrder equals 1x byte-for-byte"
        );
        cleanup_scenario(once);
        cleanup_scenario(thrice);
    }

    // 3. Repeating WITH_PITCH while physically LEADING must NEVER commit a run; repeating LEAD is a no-op.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        const int runner = one_runner_on_first(ctx);
        m->players[runner].body.location = ctx->state->field_positions->first_base_run;
        m->players[runner].body.previous_location = m->players[runner].body.location;
        setup_pitcher_ready(ctx);

        lead_command(ctx, BASE_FIRST, FIRST_BASE_LEAD_METRES);
        order_command(ctx, BASE_FIRST, RUNNER_ORDER_WITH_PITCH);
        simulate_frames(ctx, 1);
        for (int f = 0; f < 120 && m->players[runner].batting.presence.state != PLAYER_STATE_LEADING; f++) {
            simulate_frames(ctx, 1);
        }
        ASSERT_EQ(PLAYER_STATE_LEADING, (int)m->players[runner].batting.presence.state, "runner stepped into LEADING");

        // Snapshot, then restate WITH_PITCH and the same LEAD 3 times: must NOT commit a run.
        MatchSession before;
        memcpy(&before, m, sizeof(MatchSession));
        for (int rep = 0; rep < 3; rep++) {
            order_command(ctx, BASE_FIRST, RUNNER_ORDER_WITH_PITCH);
            lead_command(ctx, BASE_FIRST, FIRST_BASE_LEAD_METRES);
        }
        tick(ctx);
        ASSERT_EQ(
            PLAYER_STATE_LEADING, (int)m->players[runner].batting.presence.state,
            "restating WITH_PITCH while LEADING must never commit a run"
        );
        ASSERT_EQ(0, m->players[runner].path.going_forward, "restating WITH_PITCH must not start going_forward");
        ASSERT(
            memcmp(&before, m, sizeof(MatchSession)) == 0,
            "restating WITH_PITCH + identical lead while LEADING is a byte-exact no-op"
        );

        // 4. Same-tick LEAD + NOW: NOW wins cleanly and clears lead_metres.
        lead_command(ctx, BASE_FIRST, FIRST_BASE_LEAD_METRES);
        order_command(ctx, BASE_FIRST, RUNNER_ORDER_NOW);
        tick(ctx);
        ASSERT_EQ(PLAYER_STATE_RUNNING, (int)m->players[runner].batting.presence.state, "NOW overrides same-tick lead");
        ASSERT_EQ(1, m->players[runner].path.going_forward, "NOW sends runner forward");
        ASSERT_FLOAT_EQ(0.0f, m->players[runner].path.lead_metres, 1e-6f, "NOW clears lead_metres");

        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

// Helper: execute one complete throw from current ball holder to target_base via catching intents and
// simulate until the receiver catches the ball cleanly.
static int
throw_and_catch_between_bases(ScenarioContext* ctx, BaseID target_base, int* saw_warning, GameEventType* warning_ann)
{
    StateInfo* st = ctx->state;
    MatchSession* m = st->match;
    intent_push(
        &st->channels.catching, (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {.base = target_base}}
    );
    intent_push(&st->channels.catching, (IntentMessage){.kind = INTENT_THROW_POWER, .as.throw_power = {.power = 0.8f}});
    int released = 0;
    for (int f = 0; f < 300; f++) {
        simulate_frames(ctx, 1);
        if (st->tick_facts.verdicts.delay_warning && saw_warning) *saw_warning = 1;
        if (st->announcement == EVENT_DELAY_WARNING && warning_ann) *warning_ann = st->announcement;
        if (m->ball.holder == -1) released = 1;
        if (released && m->ball.holder != -1) return 1;
    }
    return 0;
}

// §22 Heittely (delay of game between pitches):
//   - 1st fruitless throw away from home -> counted, no warning yet, no free walk.
//   - 2nd fruitless throw away from home -> warning (verdicts.delay_warning + EVENT_DELAY_WARNING).
//   - 3rd fruitless throw while warned -> free walk offered to lead runner.
//   - Return throws back to BASE_HOME never count as heittely.
int test_delay_of_game_heittely_warns_then_awards_free_walk(void)
{
    ScenarioContext* ctx = create_scenario();
    StateInfo* st = ctx->state;
    MatchSession* m = st->match;
    GameRulesState* r = st->rules;
    const FieldPositions* fp = st->field_positions;

    setup_batter_at_home(ctx, 0);
    place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
    m->players[1].body.location = fp->first_base_run;
    m->players[1].body.previous_location = fp->first_base_run;
    setup_pitcher_ready(ctx);

    // Seat 1st baseman cleanly on 1st base post so throws home <-> 1st are crisp and fast.
    const int first_man = m->fielding_posts.baseman[BASE_FIRST];
    m->players[first_man].body.location = fp->first_base_post;
    m->players[first_man].body.home_location = fp->first_base_post;

    initialize_referee_from_physical_state(ctx);
    r->half_inning.pitch_rights = PITCH_RIGHTS_GRANTED;

    // Settle the ball at home between pitches (delay_ball_settled_home becomes 1).
    simulate_frames(ctx, 2);
    ASSERT_EQ(1, r->half_inning.delay_ball_settled_home, "setup: ball settled at home between pitches");

    // 1st fruitless pickoff throw home -> 1st, then return 1st -> home.
    int warned = 0;
    GameEventType ann = EVENT_NONE;
    ASSERT_EQ(1, throw_and_catch_between_bases(ctx, BASE_FIRST, &warned, &ann), "1st throw home->1st caught");
    ASSERT_EQ(1, r->half_inning.delay_throw_count, "1st fruitless pickoff increments delay_throw_count to 1");
    ASSERT_EQ(0, warned, "1st fruitless throw does not warn yet");
    ASSERT_EQ(0, r->half_inning.delay_warned, "delay_warned stays 0 after 1st throw");
    ASSERT_EQ(0, m->offers.free_walk, "no free walk after 1st throw");

    ASSERT_EQ(1, throw_and_catch_between_bases(ctx, BASE_HOME, &warned, &ann), "1st return 1st->home caught");
    ASSERT_EQ(1, r->half_inning.delay_throw_count, "return throw to BASE_HOME never increments delay_throw_count");
    ASSERT_EQ(0, warned, "return throw to home does not warn");

    // 2nd fruitless pickoff throw home -> 1st: triggers warning (huomautus), still no free walk.
    ASSERT_EQ(1, throw_and_catch_between_bases(ctx, BASE_FIRST, &warned, &ann), "2nd throw home->1st caught");
    ASSERT_EQ(1, warned, "§22: 2nd fruitless pickoff raises verdicts.delay_warning");
    ASSERT_EQ(EVENT_DELAY_WARNING, (int)ann, "§22: 2nd fruitless pickoff announces EVENT_DELAY_WARNING");
    ASSERT_EQ(1, r->half_inning.delay_warned, "delay_warned becomes 1 on 2nd fruitless throw");
    ASSERT_EQ(0, m->offers.free_walk, "warning alone does not award free walk yet");

    // Return home again — still no walk.
    ASSERT_EQ(1, throw_and_catch_between_bases(ctx, BASE_HOME, NULL, NULL), "2nd return 1st->home caught");
    ASSERT_EQ(0, m->offers.free_walk, "return throw home while warned never awards free walk");

    // 3rd fruitless pickoff throw while warned -> free walk offered to lead runner on 1st!
    ASSERT_EQ(1, throw_and_catch_between_bases(ctx, BASE_FIRST, NULL, NULL), "3rd throw home->1st caught");
    ASSERT_EQ(1, m->offers.free_walk, "§22: 3rd fruitless throw while warned opens free-walk offer");
    ASSERT_EQ(1, m->free_walk.runner, "§22: free walk goes to lead runner on 1st");
    ASSERT_EQ(BASE_FIRST, (int)m->free_walk.from, "§22: free walk advances lead runner from 1st");
    ASSERT_EQ(0, r->half_inning.delay_throw_count, "counter resets after penalty");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// §22 Heittely resets & exemptions:
//   - Pitch release clears counter and warning.
//   - §24 PITCH_RIGHTS_NEED_FIELD_BASE throw is never penalized.
//   - Throwing at an actively RUNNING stealer is never penalized.
int test_delay_of_game_heittely_resets_and_exemptions(void)
{
    // Part A: §24 pitch-rights throw is exempt from heittely.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        const FieldPositions* fp = ctx->state->field_positions;

        setup_batter_at_home(ctx, 0);
        setup_pitcher_ready(ctx);
        const int first_man = m->fielding_posts.baseman[BASE_FIRST];
        m->players[first_man].body.location = fp->first_base_post;
        m->players[first_man].body.home_location = fp->first_base_post;

        initialize_referee_from_physical_state(ctx);
        r->half_inning.pitch_rights = PITCH_RIGHTS_NEED_FIELD_BASE;
        simulate_frames(ctx, 2);

        ASSERT_EQ(1, throw_and_catch_between_bases(ctx, BASE_FIRST, NULL, NULL), "§24 throw to 1st caught");
        ASSERT_EQ(0, r->half_inning.delay_throw_count, "§24 pitch-rights throw must never count as heittely");
        ASSERT_EQ(0, r->half_inning.delay_warned, "§24 throw never warns");
        cleanup_scenario(ctx);
    }

    // Part B: throwing against an actively RUNNING stealer is exempt, and pitch release resets warning.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        const FieldPositions* fp = ctx->state->field_positions;

        setup_batter_at_home(ctx, 0);
        place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
        m->players[1].body.location = fp->first_base_run;
        setup_pitcher_ready(ctx);
        const int second_man = m->fielding_posts.baseman[BASE_SECOND];
        m->players[second_man].body.location = fp->second_base_post;
        m->players[second_man].body.home_location = fp->second_base_post;

        initialize_referee_from_physical_state(ctx);
        r->half_inning.pitch_rights = PITCH_RIGHTS_GRANTED;
        r->half_inning.delay_ball_settled_home = 1;
        r->half_inning.delay_warned = 1;
        r->half_inning.delay_throw_count = 2;

        // Runner steals toward 2nd -> throwing to 2nd is a live play, NOT heittely.
        trigger_player_run_to_next_base(ctx, 1, BASE_FIRST);
        ASSERT_EQ(1, throw_and_catch_between_bases(ctx, BASE_SECOND, NULL, NULL), "throw against stealer caught");
        ASSERT_EQ(0, m->offers.free_walk, "throwing against an actively running stealer never triggers heittely walk");

        // Pitch release clears any standing delay warning and counter.
        r->half_inning.delay_warned = 1;
        r->half_inning.delay_throw_count = 2;
        perform_pitch(ctx, 0.0f);
        simulate_frames(ctx, 1);
        ASSERT_EQ(0, r->half_inning.delay_throw_count, "pitch release clears delay_throw_count");
        ASSERT_EQ(0, r->half_inning.delay_warned, "pitch release clears delay_warned");
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

// Body instinct: calm pre-pitch baseline leads on 1st and 2nd, 0.20 s physical throw-ray retreat
// (never reading ball.thrown_to), safe retreat against even a power-5 pitcher from baseline,
// no spurious retreat on an orthogonal throw, and genuine §20(3) pickoff risk on a greedy dare lead.
int test_runner_instinct_baseline_lead_and_physical_throw_retreat(void)
{
    // Part A: calm at home -> baseline leads on 1st & 2nd; power-5 throw to 1st (with ball.thrown_to
    // cleared to BASE_NONE!) still triggers 0.20 s physical-ray retreat and runner gets back safely.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        const FieldPositions* fp = ctx->state->field_positions;

        setup_batter_at_home(ctx, 0);
        place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
        m->players[1].body.location = fp->first_base_run;
        m->players[1].body.previous_location = fp->first_base_run;
        setup_pitcher_ready(ctx);

        const int pitcher = m->fielding_posts.baseman[BASE_HOME];
        const int first_man = m->fielding_posts.baseman[BASE_FIRST];
        m->players[pitcher].attributes.power = 5; // hardest arm in the league
        m->players[1].attributes.speed = 1; // slowest runner in the league
        m->players[first_man].body.location = fp->first_base_post;
        m->players[first_man].body.home_location = fp->first_base_post;

        initialize_referee_from_physical_state(ctx);
        r->half_inning.pitch_rights = PITCH_RIGHTS_GRANTED;

        // Default standing lead is 0 m: runner stays calmly on 1st until the controller declares a lead.
        simulate_frames(ctx, 30);
        ASSERT_EQ(PLAYER_STATE_ON_BASE, (int)m->players[1].batting.presence.state, "default lead is 0 (on base)");
        ASSERT_FLOAT_EQ(0.0f, m->players[1].path.lead_metres, 1e-6f, "engine never invents a lead distance");

        // Controller sets a safe standing lead (0.75 m) via INTENT_RUNNER_LEAD -> walks out into LEADING.
        lead_command(ctx, BASE_FIRST, 0.75f);
        for (int f = 0; f < 160; f++) {
            simulate_frames(ctx, 1);
            if (m->players[1].batting.presence.state == PLAYER_STATE_LEADING && !m->players[1].motion.moving) break;
        }
        ASSERT_EQ(PLAYER_STATE_LEADING, (int)m->players[1].batting.presence.state, "standing lead enters LEADING");
        ASSERT_FLOAT_EQ(0.75f, m->players[1].path.lead_metres, 1e-4f, "exact controller-set standing lead");

        // Throw home -> 1st, then zero ball.thrown_to on release to prove instinct NEVER peeks at thrown_to.
        intent_push(
            &ctx->state->channels.catching,
            (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {.base = BASE_FIRST}}
        );
        intent_push(
            &ctx->state->channels.catching,
            (IntentMessage){.kind = INTENT_THROW_POWER, .as.throw_power = {.power = 1.0f}}
        );
        int released = 0;
        int reacted_early = 0;
        int caught = 0;
        for (int f = 0; f < 160; f++) {
            simulate_frames(ctx, 1);
            if (m->ball.holder == -1) {
                if (!released) released = 1;
                m->ball.thrown_to = BASE_NONE; // hide declared target completely
                if (m->ball.flight_ticks < RUNNER_THROW_REACTION_TICKS &&
                    m->players[1].batting.presence.state == PLAYER_STATE_RUNNING) {
                    reacted_early = 1;
                }
            } else if (released) {
                caught = 1;
                break;
            }
        }
        ASSERT_EQ(1, caught, "power-5 pickoff throw caught at 1st");
        ASSERT_EQ(0, reacted_early, "body instinct respects full 0.20 s reaction window before retreating");
        ASSERT_EQ(
            BASE_FIRST, (int)r->referee.batting_players[1].current_safety_base,
            "modest 0.75 m standing lead beats even a power-5 pickoff back to 1st safely"
        );
        ASSERT_EQ(PLAYER_STATE_ON_BASE, (int)m->players[1].batting.presence.state, "runner touched 1st safely");
        ASSERT_FLOAT_EQ(0.75f, m->players[1].path.lead_metres, 1e-4f, "retreat preserves standing lead");

        // Return ball calmly to the lukkari at home -> instinct automatically resumes the 0.75 m lead.
        give_ball_to_pitcher(ctx);
        for (int f = 0; f < 160; f++) {
            simulate_frames(ctx, 1);
            if (m->players[1].batting.presence.state == PLAYER_STATE_LEADING && !m->players[1].motion.moving) break;
        }
        ASSERT_EQ(
            PLAYER_STATE_LEADING, (int)m->players[1].batting.presence.state,
            "runner automatically resumes his standing lead when calm returns at home"
        );
        cleanup_scenario(ctx);
    }

    // Part B: any throw leaving home (even home -> 2nd) ducks a leading 1st-base runner back onto 1st
    // after 0.20 s (ball out of home is always a risk), while respecting the full 0.20 s reaction window.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        const FieldPositions* fp = ctx->state->field_positions;

        setup_batter_at_home(ctx, 0);
        place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
        setup_pitcher_ready(ctx);
        const int second_man = m->fielding_posts.baseman[BASE_SECOND];
        m->players[second_man].body.location = fp->second_base_post;
        initialize_referee_from_physical_state(ctx);

        const Vector3D lead_pos = runner_lead_point(fp, BASE_FIRST, 0.75f);
        m->players[1].body.location = lead_pos;
        m->players[1].body.previous_location = lead_pos;
        m->players[1].batting.presence.state = PLAYER_STATE_LEADING;
        m->players[1].path.lead_metres = 0.75f;

        scenario_throw_ball_to_base(ctx, fp->pitcher, BASE_SECOND);
        simulate_frames(ctx, RUNNER_THROW_REACTION_TICKS - 1);
        ASSERT_EQ(
            PLAYER_STATE_LEADING, (int)m->players[1].batting.presence.state,
            "holds lead during the 0.20 s reaction window after a throw leaves home"
        );
        simulate_frames(ctx, 25);
        ASSERT_EQ(
            PLAYER_STATE_ON_BASE, (int)m->players[1].batting.presence.state,
            "ducks back onto 1st whenever the ball is thrown out of home"
        );
        ASSERT_FLOAT_EQ(0.75f, m->players[1].path.lead_metres, 1e-4f, "standing lead preserved for return");
        cleanup_scenario(ctx);
    }

    // Part C: greedy dare lead (3.5 m off 1st) loses to a crisp pickoff when relying only on body instinct.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        const FieldPositions* fp = ctx->state->field_positions;

        setup_batter_at_home(ctx, 0);
        place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
        setup_pitcher_ready(ctx);
        const int first_man = m->fielding_posts.baseman[BASE_FIRST];
        m->players[first_man].body.location = fp->first_base_post;
        initialize_referee_from_physical_state(ctx);

        const Vector3D dare_pos = runner_lead_point(fp, BASE_FIRST, 3.5f);
        m->players[1].body.location = dare_pos;
        m->players[1].body.previous_location = dare_pos;
        m->players[1].batting.presence.state = PLAYER_STATE_LEADING;
        m->players[1].path.lead_metres = 3.5f;

        intent_push(
            &ctx->state->channels.catching,
            (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {.base = BASE_FIRST}}
        );
        intent_push(
            &ctx->state->channels.catching,
            (IntentMessage){.kind = INTENT_THROW_POWER, .as.throw_power = {.power = 1.0f}}
        );
        int safety_lost = 0;
        for (int f = 0; f < 160; f++) {
            simulate_frames(ctx, 1);
            if (r->referee.batting_players[1].current_safety_base == BASE_NONE) {
                safety_lost = 1;
                break;
            }
        }
        ASSERT_EQ(1, safety_lost, "§20(3): greedy 3.5 m dare lead is caught irti by a pickoff without gather retreat");
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

// Physical carrier threat: a pitcher (or any ball-carrier) running toward 1st/2nd carrying the ball
// cannot walk up and strip a leading runner's safety — body instinct retreats as soon as the carrier
// advances > 2 m closer than home or closes on foot.
int test_runner_instinct_retreats_from_charging_ball_carrier(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* fp = ctx->state->field_positions;

    setup_batter_at_home(ctx, 0);
    place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
    setup_pitcher_ready(ctx);
    initialize_referee_from_physical_state(ctx);

    const Vector3D dare_pos = runner_lead_point(fp, BASE_FIRST, 3.5f);
    m->players[1].body.location = dare_pos;
    m->players[1].body.previous_location = dare_pos;
    m->players[1].batting.presence.state = PLAYER_STATE_LEADING;
    m->players[1].path.lead_metres = 3.5f;

    // Pitcher charges straight toward 1st base carrying the ball via INTENT_MOVE_TARGET.
    int safety_ever_lost = 0;
    int runner_back_on_base = 0;
    for (int f = 0; f < 220; f++) {
        intent_push(
            &ctx->state->channels.catching,
            (IntentMessage){.kind = INTENT_MOVE_TARGET, .as.move_target = {.point = fp->first_base_post}}
        );
        simulate_frames(ctx, 1);
        if (r->referee.batting_players[1].current_safety_base == BASE_NONE) safety_ever_lost = 1;
        if (m->players[1].batting.presence.state == PLAYER_STATE_ON_BASE) runner_back_on_base = 1;
    }
    ASSERT_EQ(1, runner_back_on_base, "leading runner retreats onto 1st when ball-carrier charges toward 1st");
    ASSERT_EQ(0, safety_ever_lost, "charging pitcher carrying the ball never strips safety on an alert runner");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Uncommitted leading runner on a batted ball steps back onto his base after 0.20 s (protecting
// beginners from accidental koppi wounds), whereas a runner sent forward keeps sprinting.
int test_runner_instinct_uncommitted_retreat_on_batted_ball(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    const FieldPositions* fp = ctx->state->field_positions;

    setup_batter_at_home(ctx, 0);
    place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
    setup_pitcher_ready(ctx);
    initialize_referee_from_physical_state(ctx);

    const Vector3D lead_pos = runner_lead_point(fp, BASE_FIRST, 0.75f);
    m->players[1].body.location = lead_pos;
    m->players[1].body.previous_location = lead_pos;
    m->players[1].batting.presence.state = PLAYER_STATE_LEADING;
    m->players[1].path.lead_metres = 0.75f;

    // Launch a high fly ball into the outfield (batted_in_flight = 1, reaction_ticks = 10).
    m->ball.location = (Vector3D){0.0f, 1.0f, -2.0f};
    launch_batted_ball(&m->ball, (Vector3D){0.0f, 0.45f, -0.35f}, FIELDERS_REACTION_TICKS);

    simulate_frames(ctx, FIELDERS_REACTION_TICKS);
    ASSERT_EQ(
        PLAYER_STATE_LEADING, (int)m->players[1].batting.presence.state,
        "holds lead during the 0.20 s reaction window so controllers get first turn on tick 11"
    );

    simulate_frames(ctx, 30);
    ASSERT_EQ(
        PLAYER_STATE_ON_BASE, (int)m->players[1].batting.presence.state,
        "uncommitted leading runner steps back onto 1st base after 0.20 s on a batted ball"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
