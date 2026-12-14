#include "scenario_builder.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "intent_channel.h"
#include "ingest.h"
#include "actualize.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/base_control.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "actions/batting_system.h" // the batter arc constants the aim walks across

/**
 * CONTRACT: §27/§12/§7 decide who may take the bat, and the INGEST gate is where they are asked.
 *
 * The batter-selection slice made WHO a value a producer names rather than a cursor the engine kept.
 * That moves the rule from "the engine only ever offers legal players" to "the engine only ever
 * SEATS legal players", which is the stronger claim and the one that survives a client being wrong —
 * a lagging widget, a scripted test, a peer on a wire. These tests build each illegal request and
 * require it to be refused, and build the legal one and require it to be seated.
 *
 * Why here rather than in the state validator: seating a regular ADVANCES the batting order, which
 * clears `regular_order_spent` in the same frame. An end-of-frame assertion would be looking at a state
 * that erases itself at the moment of the violation — which is exactly the trap bug #9's invariant
 * fell into. A refusal at the gate has no such window: it either happened or it did not.
 */

// Put the world in the one window §12 is about: nobody at the plate, a decision open, the batting
// order come round to the designated last batter, and jokers still available. The previous batter
// still OWNS home, which is the window bug #9 lived in — the prompt fires when the plate is empty,
// but home safety outlives the plate by some frames.
static void setup_order_spent_with_jokers(ScenarioContext* ctx, int* inTurnRegular)
{
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    Scoreboard* sb = &r->scoreboard;
    HalfInningState* his = &r->half_inning;

    initialize_referee_from_physical_state(ctx);

    // Empty the plate but leave home owned: a batter who has set off and not arrived anywhere.
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        m->players[i].batting.presence.state = PLAYER_STATE_IDLE;
        m->players[i].batting.presence.base_id = BASE_NONE;
        r->referee.batting_players[i].current_safety_base = BASE_NONE;
    }
    const int battingTeamIndex = get_batting_team_index(sb);
    const int runner = sb->teams[battingTeamIndex].batter_order[0];
    m->players[runner].batting.presence.base_id = BASE_HOME;
    m->players[runner].batting.presence.state = PLAYER_STATE_RUNNING;
    r->referee.batting_players[runner].current_safety_base = BASE_HOME;
    r->referee.batting_players[runner].base_at_pitch_start = BASE_HOME;
    r->referee.batting_players[runner].status = PLAYER_STATUS_ACTIVE;

    *inTurnRegular = sb->teams[battingTeamIndex].batter_order[sb->teams[battingTeamIndex].batter_order_index];

    his->last_batter.regular_order_spent = 1;
    his->jokers_left = JOKER_COUNT;
    for (int i = 0; i < JOKER_COUNT; i++) {
        m->players[scenario_joker(ctx, i)].batting.joker = JOKER_AVAILABLE;
    }
    m->offers.batter_seat = 1;
}

static void declare_seat(ScenarioContext* ctx, int index)
{
    intent_push(
        &ctx->state->channels.batting,
        (IntentMessage){.kind = INTENT_SELECT_BATTER, .as.select_batter = {.index = index}}
    );
}

static void tick_ingest(ScenarioContext* ctx)
{
    {
        IngestedCommands ingested =
            ingest_intents(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ctx->state->channels);
        actualize(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ingested);
    }
}

/**
 * 1. §12 — once the regular order is spent, naming a regular is refused, and the candidate list a
 *    client would show contains only jokers.
 *
 * This is bug #7/#9's shape stated as a refusal instead of as an offer. The rulebook does not treat
 * it as a nuance: its own worked example under §12 voids the actions and whistles the side change,
 * because coming to bat is what spends the team's right to a joker.
 */
int test_seat_refuses_regular_when_order_spent(void)
{
    ScenarioContext* ctx = create_scenario();
    int inTurnRegular;
    setup_order_spent_with_jokers(ctx, &inTurnRegular);
    MatchSession* m = ctx->state->match;

    // The client's view of the same rule: only jokers on offer.
    int candidates[BATTER_CANDIDATE_MAX];
    int count = list_batter_candidates(m, &ctx->state->rules->scoreboard, &ctx->state->rules->half_inning, candidates);
    ASSERT(count > 0, "jokers remain, so somebody may still bat");
    for (int i = 0; i < count; i++) {
        ASSERT_NE(
            (int)JOKER_REGULAR, (int)m->players[candidates[i]].batting.joker,
            "with the order spent, no regular may appear in the candidate list"
        );
    }

    // The engine's view: the request is refused however it was arrived at.
    declare_seat(ctx, inTurnRegular);
    tick_ingest(ctx);

    ASSERT_EQ(-1, get_active_batter_index(m), "a regular must not be seated once §12 has spent the order");
    ASSERT_EQ(1, m->offers.batter_seat, "and the decision must still be open, not silently consumed");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/**
 * 2. §7 — a joker already used this half-inning is refused.
 *
 * "Joukkue voi käyttää jokaisessa sisävuorossa kolmea eri jokeripelaajaa, kerran kutakin." Seating a
 * spent joker would also desynchronise the two places that hold this resource: the per-player status
 * has nothing left to change, but the referee decrements jokers_left on every entry that is not a
 * regular. The state validator holds that pair; this holds the door it comes through.
 */
int test_seat_refuses_a_spent_joker(void)
{
    ScenarioContext* ctx = create_scenario();
    int inTurnRegular;
    setup_order_spent_with_jokers(ctx, &inTurnRegular);
    MatchSession* m = ctx->state->match;

    const int spentJoker = scenario_joker(ctx, 0);
    m->players[spentJoker].batting.joker = JOKER_USED;
    ctx->state->rules->half_inning.jokers_left = JOKER_COUNT - 1;

    declare_seat(ctx, spentJoker);
    tick_ingest(ctx);

    ASSERT_EQ(-1, get_active_batter_index(m), "a joker may bat once per half-inning, and this one has");
    ASSERT_EQ(
        (int)JOKER_USED, (int)m->players[spentJoker].batting.joker, "and his status must be left exactly as it was"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/**
 * 3. §27 — a regular whose turn it is not is refused, even with the order still live.
 *
 * "Pöytäkirjaan merkittyä lyöntijärjestystä on noudatettava koko ottelun ajan." The order is a cycle
 * followed for the whole match, so "not in turn" is never "has had their turn" — it is somebody
 * else's. Nothing in the old engine could express this request at all: the cursor only ever visited
 * the in-turn regular and the jokers, so the rule was held by the shape of a walk rather than stated.
 * Naming a player makes it expressible, which is why it now has to be refused.
 */
int test_seat_refuses_a_regular_out_of_turn(void)
{
    ScenarioContext* ctx = create_scenario();
    int inTurnRegular;
    setup_order_spent_with_jokers(ctx, &inTurnRegular);
    MatchSession* m = ctx->state->match;
    Scoreboard* sb = &ctx->state->rules->scoreboard;

    ctx->state->rules->half_inning.last_batter.regular_order_spent = 0; // the order is live

    const int battingTeamIndex = get_batting_team_index(sb);
    const int nextIndex = (sb->teams[battingTeamIndex].batter_order_index + 1) % PLAYERS_IN_TEAM;
    const int outOfTurn = sb->teams[battingTeamIndex].batter_order[nextIndex];
    ASSERT_NE(inTurnRegular, outOfTurn, "setup: the two players must actually differ");

    declare_seat(ctx, outOfTurn);
    tick_ingest(ctx);

    ASSERT_EQ(-1, get_active_batter_index(m), "§27: the batting order is not a pool to pick from");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/**
 * 4. The legal request IS seated — and seating waits for the seat rather than refusing.
 *
 * Both halves matter. The first is the positive control every refusal above needs: without it, a gate
 * that denied everything would pass three tests. The second is the split this slice chose — the gate
 * asks the rules question, and the physical claim (the previous batter still owns home) stays with
 * the seating, where it holds whether or not anyone declared anything. The producer restates its
 * choice, so it is seated on the first frame the seat is free without ever knowing why it waited.
 */
int test_seat_waits_for_home_then_seats_the_named_joker(void)
{
    ScenarioContext* ctx = create_scenario();
    int inTurnRegular;
    setup_order_spent_with_jokers(ctx, &inTurnRegular);
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    const int joker = scenario_joker(ctx, 0);

    // Home is still owned by the departing batter: a legal request, an unavailable seat.
    ASSERT_NE(-1, get_base_controller(m, &r->referee, BASE_HOME), "setup: home must still be owned");
    declare_seat(ctx, joker);
    tick_ingest(ctx);
    ASSERT_EQ(-1, get_active_batter_index(m), "nobody may be seated while the previous batter still holds home");
    ASSERT_EQ(1, m->offers.batter_seat, "and the decision stays open");

    // The previous batter is finally established elsewhere; the seat is free.
    const int battingTeamIndex = get_batting_team_index(&r->scoreboard);
    const int runner = r->scoreboard.teams[battingTeamIndex].batter_order[0];
    r->referee.batting_players[runner].current_safety_base = BASE_FIRST;
    m->players[runner].batting.presence.base_id = BASE_FIRST;

    declare_seat(ctx, joker); // the producer is still saying the same thing
    tick_ingest(ctx);

    ASSERT_EQ(joker, get_active_batter_index(m), "the named joker takes the bat on the first frame the seat is free");
    ASSERT_EQ(0, m->offers.batter_seat, "and the decision is closed");
    ASSERT_EQ((int)JOKER_USED, (int)m->players[joker].batting.joker, "§7: the joker is spent by taking the bat");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/**
 * 5. Repeat-safety: the same request delivered three times in one frame seats exactly one batter.
 *
 * ARCHITECTURE's rule for every message — "a complete current value with hold-until-replaced
 * semantics… never anything that means something different when applied twice" — is what makes
 * rollback (which re-delivers the inputs it has) correct by construction, and what lets a producer
 * restate its choice every frame without consequence. A seating is the sharpest possible test of it:
 * it fires a game event, spends a joker and advances the batting order, so a second application
 * would be loudly wrong.
 */
int test_repeated_seat_requests_seat_once(void)
{
    ScenarioContext* ctx = create_scenario();
    int inTurnRegular;
    setup_order_spent_with_jokers(ctx, &inTurnRegular);
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    // Free the seat first: this test is about duplicate messages, not about waiting.
    const int battingTeamIndex = get_batting_team_index(&r->scoreboard);
    const int runner = r->scoreboard.teams[battingTeamIndex].batter_order[0];
    r->referee.batting_players[runner].current_safety_base = BASE_FIRST;
    m->players[runner].batting.presence.base_id = BASE_FIRST;

    const int joker = scenario_joker(ctx, 0);
    declare_seat(ctx, joker);
    declare_seat(ctx, joker);
    declare_seat(ctx, joker);
    tick_ingest(ctx);

    int atBat = 0;
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        if (m->players[i].batting.presence.state == PLAYER_STATE_AT_BAT) atBat++;
    }
    ASSERT_EQ(1, atBat, "three copies of one request must seat exactly one batter");
    ASSERT_EQ(joker, get_active_batter_index(m), "and it must be the one named");
    ASSERT_EQ(0, ctx->state->channels.batting.count, "the channel is drained within the tick");
    ASSERT_EQ(0, ctx->state->channels.batting.overflowed, "and nothing was dropped for want of room");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/**
 * 6. A request with no decision on the table is refused.
 *
 * §27 puts the choice at a moment — the previous batter has become permanently a runner — and not
 * before. Without this, a producer could seat a second batter beside the one already at the plate,
 * which the state validator would then catch as two active batters: a refusal at the door is better
 * than a fatal at the end of the frame.
 */
int test_seat_refuses_when_no_decision_is_open(void)
{
    ScenarioContext* ctx = create_scenario();
    int inTurnRegular;
    setup_order_spent_with_jokers(ctx, &inTurnRegular);
    MatchSession* m = ctx->state->match;

    m->offers.batter_seat = 0;

    declare_seat(ctx, scenario_joker(ctx, 0));
    tick_ingest(ctx);

    ASSERT_EQ(-1, get_active_batter_index(m), "nobody was asked to take the bat, so nobody may");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/* ---- the batter's aim ---------------------------------------------------------------------- *
 *
 * INTENT_SWING_ANGLE is the batting-side mirror of the fielder's destination: a producer says where
 * on the arc it wants to stand, and an engine behaviour walks the body there, identically for every
 * producer. These knight the walk's three properties — it converges, it arrives EXACTLY, and it is
 * idempotent — because all three are what the key-driven version got wrong, and the error is doubled
 * on its way to the launch heading (theta = -arc_angle*2).
 */

// A batter mid-at-bat with the batting phase running, which is when aim is live.
static void setup_batter_aiming(ScenarioContext* ctx)
{
    MatchSession* m = ctx->state->match;
    setup_batter_at_home(ctx, 0);
    initialize_referee_from_physical_state(ctx);
    m->at_bat.cycle = BATTING_CYCLE_AWAITING_PITCH;
    m->at_bat.arc_angle = 0.0f;
    m->at_bat.step_in_speed = 0.0f;
}

static void declare_aim(ScenarioContext* ctx, float angle)
{
    intent_push(
        &ctx->state->channels.batting, (IntentMessage){.kind = INTENT_SWING_ANGLE, .as.swing_angle = {.angle = angle}}
    );
}

// 7. The body walks toward a declared angle, one arc step per frame, and lands ON it.
//
// "Lands on it" is the claim that matters. The old version added a fixed step only while the result
// stayed strictly inside the arc, and the AI drove it by holding a key until the body passed its
// target — so the batter reliably finished up to a full step PAST where the strategy had aimed.
int test_declared_aim_walks_the_batter_and_arrives_exactly(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_batter_aiming(ctx);
    MatchSession* m = ctx->state->match;

    const float target = 5.5f * BATTER_ANGLE_SPEED_CONSTANT; // deliberately not a whole number of steps

    declare_aim(ctx, target);
    tick_ingest(ctx);
    ASSERT(
        m->at_bat.arc_angle > 0.0f && m->at_bat.arc_angle <= BATTER_ANGLE_SPEED_CONSTANT,
        "one frame moves the batter by at most one arc step, toward the aim"
    );

    for (int f = 0; f < 20; f++) {
        declare_aim(ctx, target);
        tick_ingest(ctx);
    }

    ASSERT(
        m->at_bat.arc_angle > target - 0.0001f && m->at_bat.arc_angle < target + 0.0001f,
        "the batter must come to rest exactly on the declared aim, not a step past it"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 8. An aim outside the arc walks to the arc's end and stands there.
//
// Values are trusted and never validated, so the arc's ends are held by the walk rather than refused
// at the gate — they are a fact about the arc, not a rule of pesäpallo. The batting AI depends on
// this: its wounding swing declares an angle far outside the arc, meaning "as far as this batter can
// go". The old version stopped one step short of the end instead, because its guard was a strict
// inequality on the result.
int test_aim_beyond_the_arc_stands_at_its_end(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_batter_aiming(ctx);
    MatchSession* m = ctx->state->match;

    for (int f = 0; f < 200; f++) {
        declare_aim(ctx, -1.5f); // the AI's own "as far as I can go"
        tick_ingest(ctx);
    }

    ASSERT(
        m->at_bat.arc_angle > -BATTER_ANGLE_LIMIT - 0.0001f && m->at_bat.arc_angle < -BATTER_ANGLE_LIMIT + 0.0001f,
        "an unreachable aim must leave the batter exactly at the end of the arc"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 9. Restating the aim a batter is already standing on changes nothing, three copies in one frame
//    included.
//
// The idempotence the whole message shape rests on. Without it a restated aim makes the body
// oscillate about its target, and "declare only when it changes" stops being a lossless compression
// of a per-tick value stream — which is the property rollback's re-delivery of inputs depends on.
int test_restating_the_aim_changes_nothing(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_batter_aiming(ctx);
    MatchSession* m = ctx->state->match;

    const float target = 3.0f * BATTER_ANGLE_SPEED_CONSTANT;
    for (int f = 0; f < 20; f++) {
        declare_aim(ctx, target);
        tick_ingest(ctx);
    }
    const float settled = m->at_bat.arc_angle;

    for (int f = 0; f < 5; f++) {
        declare_aim(ctx, target);
        declare_aim(ctx, target);
        declare_aim(ctx, target);
        tick_ingest(ctx);
        ASSERT(
            m->at_bat.arc_angle == settled,
            "a batter standing on his aim must be left exactly where he is, however often he is told"
        );
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 10. A frame with no aim declared leaves the batter where he stands.
//
// The complement of the three above: nothing about the aim is held in the World, so silence is not
// "carry on walking" — it is "stay". That is what bounds a lost message, and it is the difference
// between an angle and the key edges it replaced, where a lost release left the batter walking.
int test_silence_leaves_the_aim_alone(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_batter_aiming(ctx);
    MatchSession* m = ctx->state->match;

    declare_aim(ctx, BATTER_ANGLE_LIMIT);
    tick_ingest(ctx);
    const float afterOneStep = m->at_bat.arc_angle;
    ASSERT(afterOneStep > 0.0f, "setup: the batter should have taken a step toward the aim");

    for (int f = 0; f < 10; f++) {
        tick_ingest(ctx); // nobody says anything
    }

    ASSERT(
        m->at_bat.arc_angle == afterOneStep,
        "with nothing declared the batter stands still — silence is not a stale instruction"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/**
 * 11. A request naming somebody who is not a player is MALFORMED, not refused.
 *
 * The two look identical from the outside and mean opposite things. A rule refusing an action is
 * ordinary play — the free walk with no offer, the joker already spent — and the game carries on. A
 * message naming a number that is not a player is a broken producer, and carrying on is exactly
 * wrong: on a wire it is the difference between "your team may not do that" and "we are no longer
 * running the same game". So it raises `malformed`, which the state validator fails the frame on,
 * the same as a kindless message or one on the other team's channel.
 *
 * It is checked in the drain rather than in permit() for a second reason as well: everything
 * downstream, the gate's own §27 lookup included, subscripts players with this index.
 */
int test_seat_naming_a_non_player_is_malformed(void)
{
    ScenarioContext* ctx = create_scenario();
    int inTurnRegular;
    setup_order_spent_with_jokers(ctx, &inTurnRegular);
    MatchSession* m = ctx->state->match;

    declare_seat(ctx, PLAYERS_IN_TEAM + JOKER_COUNT); // one past the last batting-side slot
    tick_ingest(ctx);

    ASSERT_EQ(1, ctx->state->channels.batting.malformed, "a message naming a non-player must be flagged, not denied");
    ASSERT_EQ(-1, get_active_batter_index(m), "and nobody may be seated by it");
    ASSERT_EQ(0, ctx->state->channels.batting.count, "the channel is still drained within the tick");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/* ---- §27 batting-order advancement contracts ------------------------------------------------ */

// 12. §27: batter_order_index stays on the in-turn regular while they hold BASE_HOME safety and
//     advances only when they permanently become a runner (§18).
int test_regular_order_advances_on_turn_conclusion_not_entry(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    Scoreboard* sb = &r->scoreboard;
    const int battingTeam = get_batting_team_index(sb);

    initialize_referee_from_physical_state(ctx);
    m->offers.batter_seat = 1;
    const int batter0 = sb->teams[battingTeam].batter_order[0];

    declare_seat(ctx, batter0);
    simulate_frames(ctx, 1);

    ASSERT_EQ(batter0, get_active_batter_index(m), "setup: regular 0 seated");
    ASSERT_EQ(BATTER_TURN_REGULAR, (int)r->half_inning.batter_turn, "regular entry activates BATTER_TURN_REGULAR");
    ASSERT_EQ(
        0, sb->teams[battingTeam].batter_order_index, "§27: batter_order_index must NOT advance on batter_entered"
    );

    // Batter 0 concludes their turn by reaching 1st base (§18(2)).
    m->players[batter0].batting.presence.base_id = BASE_FIRST;
    m->players[batter0].batting.presence.state = PLAYER_STATE_ON_BASE;
    simulate_frames(ctx, 1);

    ASSERT_EQ(
        1, sb->teams[battingTeam].batter_order_index,
        "§27: batter_order_index advances 0 -> 1 once regular 0 becomes permanently a runner"
    );
    ASSERT_EQ(BATTER_TURN_NONE, (int)r->half_inning.batter_turn, "batter_turn clears to NONE on §18 conclusion");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 13. §27 / §36: a 3rd out on a base runner preserves an unresolved regular batter's place for the
//     next inning (including across the 200-tick end-of-inning pause); a simultaneous 3rd out + §18
//     conclusion at home advances to the next regular; a joker at bat leaves the next regular due.
int test_third_out_preserves_unresolved_regular_but_advances_on_simultaneous_conclusion(void)
{
    // Subcase A: Base-runner 3rd out at 3rd base while regular #2 still holds BASE_HOME safety.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        Scoreboard* sb = &r->scoreboard;
        const int battingTeam = get_batting_team_index(sb);
        const int batter2 = sb->teams[battingTeam].batter_order[2];
        const int runner = sb->teams[battingTeam].batter_order[0];

        sb->teams[battingTeam].batter_order_index = 2;
        setup_batter_at_home(ctx, batter2);
        place_runner_at_base(ctx, runner, BASE_SECOND, 0.5f);
        m->players[runner].batting.presence.state = PLAYER_STATE_RUNNING;
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);
        r->half_inning.outs = 2;
        r->half_inning.strikes = 1;
        r->half_inning.batter_turn = BATTER_TURN_REGULAR;

        // 3rd baseman catches the ball on 3rd base -> 3rd out on runner while batter2 is still AT_BAT.
        const int thirdBaseman = m->fielding_posts.baseman[BASE_THIRD];
        m->players[thirdBaseman].body.location = ctx->state->field_positions->third_base;
        m->ball.holder = thirdBaseman;
        m->ball.location = ctx->state->field_positions->third_base;

        simulate_frames(ctx, 1);
        ASSERT_EQ(3, r->half_inning.outs, "setup: runner burned for 3rd out");
        ASSERT_EQ(
            END_INNING_STATE_DETECTED, (int)r->referee.end_of_inning_state,
            "3rd out transitions to END_INNING_STATE_DETECTED"
        );
        ASSERT_EQ(
            2, sb->teams[battingTeam].batter_order_index,
            "§27: unresolved regular #2 stays lyöntivuoroinen when a base runner makes the 3rd out"
        );

        // Even if batter2 jogs to 1st during the 200-tick end-of-inning pause, play_has_ended keeps
        // batter_order_index frozen at 2.
        m->players[batter2].batting.presence.base_id = BASE_FIRST;
        m->players[batter2].batting.presence.state = PLAYER_STATE_ON_BASE;
        simulate_frames(ctx, 5);
        ASSERT_EQ(
            2, sb->teams[battingTeam].batter_order_index,
            "§27: post-inning movement during grace pause must not advance batter_order_index"
        );

        cleanup_scenario(ctx);
    }

    // Subcase B: Simultaneous 3rd out at home while regular #2 is off home (§18(5) + §27 example).
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        Scoreboard* sb = &r->scoreboard;
        const int battingTeam = get_batting_team_index(sb);
        const int batter2 = sb->teams[battingTeam].batter_order[2];
        const int runner = sb->teams[battingTeam].batter_order[0];

        sb->teams[battingTeam].batter_order_index = 2;
        setup_batter_at_home(ctx, batter2);
        place_runner_at_base(ctx, runner, BASE_THIRD, 0.5f);
        m->players[runner].batting.presence.state = PLAYER_STATE_RUNNING;
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);
        r->half_inning.outs = 2;
        r->half_inning.strikes = 1;
        r->half_inning.batter_turn = BATTER_TURN_REGULAR;

        // Batter 2 is off home (RUNNING) when ball arrives at home, simultaneously burning runner
        // from 3rd (3rd out) and stripping batter2's BASE_HOME safety (§18(5)).
        m->players[batter2].batting.presence.state = PLAYER_STATE_RUNNING;
        give_ball_to_pitcher(ctx);

        simulate_frames(ctx, 1);
        ASSERT_EQ(3, r->half_inning.outs, "setup: 3rd out recorded at home");
        ASSERT_EQ(
            3, sb->teams[battingTeam].batter_order_index,
            "§27: simultaneous 3rd out at home + batter off home advances order to #3"
        );

        cleanup_scenario(ctx);
    }

    // Subcase C: 3rd out while a joker is at bat leaves batter_order_index on the next regular (#2).
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        Scoreboard* sb = &r->scoreboard;
        const int battingTeam = get_batting_team_index(sb);
        const int joker = scenario_joker(ctx, 0);
        const int runner = sb->teams[battingTeam].batter_order[0];

        sb->teams[battingTeam].batter_order_index = 2;
        m->players[joker].batting.joker = JOKER_USED;
        setup_batter_at_home(ctx, joker);
        place_runner_at_base(ctx, runner, BASE_SECOND, 0.5f);
        m->players[runner].batting.presence.state = PLAYER_STATE_RUNNING;
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);
        r->half_inning.outs = 2;
        r->half_inning.batter_turn = BATTER_TURN_JOKER;

        const int thirdBaseman = m->fielding_posts.baseman[BASE_THIRD];
        m->players[thirdBaseman].body.location = ctx->state->field_positions->third_base;
        m->ball.holder = thirdBaseman;
        m->ball.location = ctx->state->field_positions->third_base;

        simulate_frames(ctx, 1);
        ASSERT_EQ(3, r->half_inning.outs, "setup: 3rd out while joker bats");
        ASSERT_EQ(
            2, sb->teams[battingTeam].batter_order_index,
            "§27: 3rd out while joker bats leaves the regular following the joker (#2) next up"
        );

        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

// 14. §27 / §35: if a regular batter reaches 1st while a 1st-strike foul fly is still in the air
//     (advancing batter_order_index transiently), the foul reset restores batter_order_index and
//     batter_turn so the batter is not skipped or double-advanced on their real conclusion.
int test_early_foul_reset_restores_batter_order_index_after_premature_first_arrival(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    Scoreboard* sb = &r->scoreboard;
    const int battingTeam = get_batting_team_index(sb);
    const int batter0 = sb->teams[battingTeam].batter_order[0];

    setup_batter_at_home(ctx, batter0);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    ASSERT_EQ(0, sb->teams[battingTeam].batter_order_index, "setup: order at 0");
    ASSERT_EQ(BATTER_TURN_REGULAR, (int)r->half_inning.batter_turn, "setup: BATTER_TURN_REGULAR");

    // 1st-strike hit: batter physically reaches 1st while ball is still airborne (before foul bounce).
    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    r->half_inning.strikes = 1;
    m->players[batter0].batting.presence.base_id = BASE_FIRST;
    m->players[batter0].batting.presence.state = PLAYER_STATE_ON_BASE;
    simulate_frames(ctx, 1);
    ASSERT_EQ(1, sb->teams[battingTeam].batter_order_index, "arrival before foul bounce transiently advanced order");

    // Ball bounces out of bounds -> FOUL_STATE_DETECTED -> expire timer -> FOUL_STATE_RESETTING.
    m->ball.location = (Vector3D){200.0f, 0.0f, 200.0f};
    m->events.ball_hit_ground = 1;
    simulate_frames(ctx, 1);
    ASSERT_EQ(FOUL_STATE_DETECTED, (int)r->referee.foul_state, "setup: foul detected");

    intent_push(&ctx->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    simulate_frames(ctx, 1);

    ASSERT_EQ(FOUL_STATE_NONE, (int)r->referee.foul_state, "foul reset completed");
    ASSERT_EQ(
        0, sb->teams[battingTeam].batter_order_index,
        "§27/§35: 1st-strike foul reset must restore batter_order_index back to 0"
    );
    ASSERT_EQ(
        BATTER_TURN_REGULAR, (int)r->half_inning.batter_turn,
        "§27/§35: 1st-strike foul reset must restore BATTER_TURN_REGULAR"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
