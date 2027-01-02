#include "scenario_builder.h"
#include "actions_pure/pitching_physics.h"
#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "intent_channel.h"
#include "ingest.h"
#include "engine_tick.h"
#include "actualize.h"
#include "actions/pitching_system.h"
#include "actions/throwing_system.h"
#include "ai/ai_controller.h"
#include "ai/catching_ai.h"
#include <string.h>

/**
 * CONTRACT: the INGEST gate owns the pitch's and the throw's permissions.
 *
 * A power begins a pitch and a target begins a throw, so those two messages carry the whole of each
 * action's permission, asked once against the world at the top of the tick and refused with the rule
 * that refuses them. An aim and a throw's power only contribute, and need an action to contribute to —
 * one already running, or one begun in the same tick. And because a throw, a drop and a pitch claim the
 * same hands, at most one of them happens in a tick, decided by the engine's order and never by the
 * order the messages arrived in.
 *
 * None of these refusals happens in the game's own play — both controllers look before they declare
 * (measured over 42 golden runs: only "batter not ready", "pitcher off the plate" and "throw target too
 * close" ever fire). The gate does not get to trust that, so the states are BUILT here.
 */

#define FIELDER 15

static void tick(ScenarioContext* ctx)
{
    {
        IngestedCommands ingested =
            ingest_intents(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ctx->state->channels);
        actualize(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ingested);
    }
}

static void say(ScenarioContext* ctx, IntentMessage message)
{
    intent_push(&ctx->state->channels.catching, message);
}

static IntentMessage pitch_power(float power)
{
    return (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {.power = power}};
}

static IntentMessage pitch_aim(float direction)
{
    return (IntentMessage){.kind = INTENT_PITCH_AIM, .as.pitch_aim = {.direction = direction}};
}

static IntentMessage throw_target(BaseID base)
{
    return (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {.base = base}};
}

static IntentMessage throw_power(float power)
{
    return (IntentMessage){.kind = INTENT_THROW_POWER, .as.throw_power = {.power = power}};
}

static const IntentMessage DROP = {.kind = INTENT_DROP_BALL};

// A fielder out in the field holding the ball, far enough from every base to throw to any of them.
static void fielder_with_ball(ScenarioContext* ctx)
{
    MatchSession* m = ctx->state->match;
    m->ball.holder = FIELDER;
    m->catching.controlled_fielder = FIELDER;
    m->players[FIELDER].body.location.x = 5.0f;
    m->players[FIELDER].body.location.z = 5.0f;
}

// The World, captured whole, as test_fielder_movement does: MatchSession + GameRulesState is all of it.
typedef struct {
    MatchSession match;
    GameRulesState rules;
} World;

static void capture(const ScenarioContext* ctx, World* w)
{
    memcpy(&w->match, ctx->state->match, sizeof(MatchSession));
    memcpy(&w->rules, ctx->state->rules, sizeof(GameRulesState));
}

static void restore(ScenarioContext* ctx, const World* w)
{
    memcpy(ctx->state->match, &w->match, sizeof(MatchSession));
    memcpy(ctx->state->rules, &w->rules, sizeof(GameRulesState));
}

static int identical(const World* a, const World* b)
{
    return memcmp(&a->match, &b->match, sizeof(MatchSession)) == 0 &&
           memcmp(&a->rules, &b->rules, sizeof(GameRulesState)) == 0;
}

// 1. Every reason a pitch may not begin, each named by its own rule, against a control that may.
int test_pitch_permission_names_each_rule(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_pitcher_ready(ctx);
    MatchSession* m = ctx->state->match;
    RefereeState* ref = &ctx->state->rules->referee;
    World ready;
    capture(ctx, &ready);

    ASSERT_EQ(
        1, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_GRANTED).allowed,
        "control: a ready pitcher with a ready batter and pitch rights may pitch"
    );

    m->catching_action.kind = CATCHING_ACTION_THROWING;
    ASSERT_EQ(
        RULE_CATCHING_ACTION_IN_PROGRESS, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_GRANTED).denied_by,
        "not while a throw gathers"
    );
    restore(ctx, &ready);
    m->catching_action.kind = CATCHING_ACTION_PITCHING;
    ASSERT_EQ(
        RULE_CATCHING_ACTION_IN_PROGRESS, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_GRANTED).denied_by,
        "not while a pitch winds up"
    );
    restore(ctx, &ready);

    ref->foul_state = FOUL_STATE_DETECTED;
    ASSERT_EQ(
        RULE_PITCH_PLAY_STOPPED, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_GRANTED).denied_by,
        "not while a foul reset is pending"
    );
    restore(ctx, &ready);

    ref->end_of_inning_state = END_INNING_STATE_DETECTED;
    ASSERT_EQ(
        RULE_PITCH_PLAY_STOPPED, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_GRANTED).denied_by,
        "not while a half-inning end is pending"
    );
    restore(ctx, &ready);

    ref->next_pair_state = HR_PAIR_STATE_DETECTED;
    ASSERT_EQ(
        RULE_PITCH_PLAY_STOPPED, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_GRANTED).denied_by,
        "not while a contest pair end is pending"
    );
    restore(ctx, &ready);

    ASSERT_EQ(
        RULE_PITCH_BATTER_IS_A_RUNNER, pitch_may_begin(m, ref, 3, PITCH_RIGHTS_GRANTED).denied_by,
        "§18(1): three correct pitches spent"
    );

    m->ball.holder = FIELDER;
    ASSERT_EQ(
        RULE_PITCH_NEEDS_BALL_AT_HOME, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_GRANTED).denied_by,
        "the pitcher must hold the ball"
    );
    restore(ctx, &ready);

    m->ball.pitch_in_flight = 1;
    ASSERT_EQ(
        RULE_PITCH_PREVIOUS_UNRESOLVED, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_GRANTED).denied_by,
        "not before the last pitch is judged"
    );
    restore(ctx, &ready);

    m->at_bat.cycle = BATTING_CYCLE_CLOSED;
    ASSERT_EQ(
        RULE_PITCH_NEEDS_A_READY_BATTER, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_GRANTED).denied_by,
        "nobody to pitch to"
    );
    restore(ctx, &ready);

    m->offers.free_walk = 1;
    ASSERT_EQ(
        RULE_PITCH_NOT_DURING_FREE_WALK_OFFER, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_GRANTED).denied_by,
        "§26: answer the walk first"
    );
    restore(ctx, &ready);

    m->players[12].body.location.x += 5.0f;
    ASSERT_EQ(
        RULE_PITCHER_OFF_THE_PLATE, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_GRANTED).denied_by,
        "the pitcher must be at the plate"
    );
    restore(ctx, &ready);

    ASSERT_EQ(
        RULE_PITCH_NEEDS_PITCH_RIGHTS, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_NEED_HOME).denied_by,
        "§24: pitch rights missing (NEED_HOME)"
    );
    ASSERT_EQ(
        RULE_PITCH_NEEDS_PITCH_RIGHTS, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_NEED_FIELD_BASE).denied_by,
        "§24: pitch rights missing (NEED_FIELD_BASE)"
    );
    ASSERT_EQ(
        RULE_PITCH_NEEDS_PITCH_RIGHTS, pitch_may_begin(m, ref, 0, PITCH_RIGHTS_NEED_RETURN_HOME).denied_by,
        "§24: pitch rights missing (NEED_RETURN_HOME)"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 2. A refused pitch begins nothing, now or later: there is nowhere for it to wait.
int test_a_refused_pitch_begins_nothing(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_pitcher_ready(ctx);
    MatchSession* m = ctx->state->match;
    m->at_bat.cycle = BATTING_CYCLE_CLOSED;

    say(ctx, pitch_power(0.5f));
    say(ctx, pitch_aim(0.0f));
    tick(ctx);
    ASSERT_EQ(CATCHING_ACTION_NONE, (int)m->catching_action.kind, "refused: no batter ready");
    ASSERT_EQ(12, m->ball.holder, "the ball stays in the pitcher's hand");

    m->at_bat.cycle = BATTING_CYCLE_AWAITING_PITCH;
    tick(ctx);
    ASSERT_EQ(
        CATCHING_ACTION_NONE, (int)m->catching_action.kind,
        "once the batter is ready, nothing refused earlier begins by itself"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 3. Every reason a throw may not begin, each named by its own rule, against a control that may.
int test_throw_permission_names_each_rule(void)
{
    ScenarioContext* ctx = create_scenario();
    fielder_with_ball(ctx);
    MatchSession* m = ctx->state->match;
    const FieldPositions* fp = ctx->state->field_positions;

    ASSERT_EQ(1, throw_may_begin(m, fp, BASE_FIRST).allowed, "control: a fielder with the ball may throw to first");

    m->catching_action.kind = CATCHING_ACTION_THROWING;
    m->catching_action.as.throw.powered = 0;
    ASSERT_EQ(1, throw_may_begin(m, fp, BASE_SECOND).allowed, "unpowered gathering throw may re-aim");
    m->catching_action.as.throw.powered = 1;
    ASSERT_EQ(RULE_CATCHING_ACTION_IN_PROGRESS, throw_may_begin(m, fp, BASE_FIRST).denied_by, "not mid-powered-throw");
    m->catching_action.kind = CATCHING_ACTION_PITCHING;
    ASSERT_EQ(RULE_CATCHING_ACTION_IN_PROGRESS, throw_may_begin(m, fp, BASE_FIRST).denied_by, "not mid-pitch");
    m->catching_action = (CatchingAction){0};

    m->ball.holder = -1;
    ASSERT_EQ(RULE_THROW_NEEDS_BALL_IN_HAND, throw_may_begin(m, fp, BASE_FIRST).denied_by, "nothing to throw");
    m->ball.holder = FIELDER;

    m->players[FIELDER].body.location = fp->first_base_post;
    ASSERT_EQ(
        RULE_THROW_TARGET_TOO_CLOSE, throw_may_begin(m, fp, BASE_FIRST).denied_by,
        "a fielder standing on first does not throw to first"
    );
    ASSERT_EQ(1, throw_may_begin(m, fp, BASE_SECOND).allowed, "...but may throw from there to second");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 4. An aim with no windup, and a throw's power with no gather, contribute to nothing — and are not
//    held over for an action that begins later. Each is checked by beginning that action afterwards and
//    finding it bare.
int test_contributions_need_an_action_to_contribute_to(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_pitcher_ready(ctx);
    MatchSession* m = ctx->state->match;

    say(ctx, pitch_aim(0.3f));
    tick(ctx);
    ASSERT_EQ(CATCHING_ACTION_NONE, (int)m->catching_action.kind, "an aim alone begins nothing");
    say(ctx, pitch_power(0.5f));
    tick(ctx);
    ASSERT_EQ(CATCHING_ACTION_PITCHING, (int)m->catching_action.kind, "control: the power begins it");
    ASSERT_EQ(0, m->catching_action.as.pitch.aimed, "the earlier aim was refused, not held");
    cleanup_scenario(ctx);

    ScenarioContext* ctx2 = create_scenario();
    fielder_with_ball(ctx2);
    MatchSession* m2 = ctx2->state->match;
    say(ctx2, throw_power(1.0f));
    tick(ctx2);
    ASSERT_EQ(CATCHING_ACTION_NONE, (int)m2->catching_action.kind, "a power alone begins nothing");
    say(ctx2, throw_target(BASE_FIRST));
    tick(ctx2);
    ASSERT_EQ(CATCHING_ACTION_THROWING, (int)m2->catching_action.kind, "control: the target begins it");
    ASSERT_EQ(0, m2->catching_action.as.throw.powered, "the earlier power was refused, not held");

    // And the cross-wise case, where accepting would not merely be wasted: the record is ONE union, so an
    // aim landing on a gathering throw would be written over the throw's own power, and the throw would
    // fly at the pitch's direction.
    say(ctx2, pitch_aim(0.9f));
    tick(ctx2);
    ASSERT_EQ(0, m2->catching_action.as.throw.powered, "an aim cannot power a gathering throw");
    ASSERT_EQ(FIELDER, m2->ball.holder, "...nor release it");
    cleanup_scenario(ctx2);

    ScenarioContext* ctx3 = create_scenario();
    setup_pitcher_ready(ctx3);
    MatchSession* m3 = ctx3->state->match;
    say(ctx3, pitch_power(0.5f));
    tick(ctx3);
    say(ctx3, throw_power(0.75f));
    tick(ctx3);
    ASSERT_EQ(0, m3->catching_action.as.pitch.aimed, "a throw's power cannot aim a windup");
    cleanup_scenario(ctx3);
    return TEST_PASSED;
}

// Two messages that claim the ball in one tick, delivered in both orders from the same world: the two
// worlds that result must be byte-identical, and are handed back for the caller to say which claim won.
static int both_orders_agree(ScenarioContext* ctx, IntentMessage first, IntentMessage second, World* out)
{
    World start, forward;
    capture(ctx, &start);
    say(ctx, first);
    say(ctx, second);
    tick(ctx);
    capture(ctx, &forward);
    restore(ctx, &start);
    say(ctx, second);
    say(ctx, first);
    tick(ctx);
    capture(ctx, out);
    return identical(&forward, out);
}

// 5. A throw, a drop and a pitch claim the same hands, so at most one happens in a tick — throw, then
//    drop, then pitch, the engine's own order — whichever order they arrived in. The throw-versus-drop
//    case used to depend on that order: a drop judged before the throw was ingested went through, and
//    the ball left a hand that was mid-gather.
int test_one_catching_action_per_tick_whatever_the_order(void)
{
    World after;

    ScenarioContext* ctx = create_scenario();
    setup_pitcher_ready(ctx);
    ctx->state->match->catching.controlled_fielder = 12;
    ASSERT(both_orders_agree(ctx, pitch_power(0.5f), throw_target(BASE_FIRST), &after), "pitch + throw: order-free");
    ASSERT_EQ(CATCHING_ACTION_THROWING, (int)after.match.catching_action.kind, "the throw wins");
    cleanup_scenario(ctx);

    ctx = create_scenario();
    setup_pitcher_ready(ctx);
    ctx->state->match->catching.controlled_fielder = 12;
    ASSERT(both_orders_agree(ctx, pitch_power(0.5f), DROP, &after), "pitch + drop: order-free");
    ASSERT_EQ(-1, after.match.ball.holder, "the drop wins: the ball is on its way down");
    ASSERT_EQ(CATCHING_ACTION_NONE, (int)after.match.catching_action.kind, "and no windup began");
    cleanup_scenario(ctx);

    ctx = create_scenario();
    fielder_with_ball(ctx);
    ASSERT(both_orders_agree(ctx, DROP, throw_target(BASE_FIRST), &after), "drop + throw: order-free");
    ASSERT_EQ(CATCHING_ACTION_THROWING, (int)after.match.catching_action.kind, "the throw wins");
    ASSERT_EQ(FIELDER, after.match.ball.holder, "and the gathering thrower still holds the ball");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Run a catching action to its end from `start`, saying `script` on the first tick and, if `restate` is
// set, saying it again on every later tick too. Returns the world after `frames` ticks.
static void play(
    ScenarioContext* ctx, const World* start, const IntentMessage* script, int n, int copies, int restate, int frames,
    World* out
)
{
    restore(ctx, start);
    for (int f = 0; f < frames; f++) {
        if (f == 0 || restate) {
            for (int c = 0; c < copies; c++) {
                for (int i = 0; i < n; i++) {
                    say(ctx, script[i]);
                }
            }
        }
        tick(ctx);
    }
    capture(ctx, out);
}

// 6. The pitch's and the throw's values are repeat-safe: three copies in one frame are one message, and
//    restating a whole action on every frame of it changes nothing. That is the property rollback and a
//    redundant wire need — "the power is P" means the same thing however often it arrives.
int test_pitch_and_throw_values_are_repeat_safe(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_pitcher_ready(ctx);
    World start, once, tripled, restated;
    capture(ctx, &start);
    const IntentMessage pitch[] = {pitch_power(0.4f), pitch_aim(-0.2f)};
    const int frames = pitch_windup_total_frames(0.4f) + 3;
    play(ctx, &start, pitch, 2, 1, 0, frames, &once);
    ASSERT_EQ(-1, once.match.ball.holder, "control: the pitch was released");
    play(ctx, &start, pitch, 2, 3, 0, frames, &tripled);
    play(ctx, &start, pitch, 2, 1, 1, frames, &restated);
    ASSERT(identical(&once, &tripled), "three copies of a pitch in one frame are one pitch");
    ASSERT(identical(&once, &restated), "restating a pitch on every frame of its windup changes nothing");
    cleanup_scenario(ctx);

    ctx = create_scenario();
    fielder_with_ball(ctx);
    capture(ctx, &start);
    const IntentMessage throw[] = {throw_target(BASE_SECOND), throw_power(0.6f)};
    const int tframes = throw_windup_total_frames(0.6f) + 3;
    play(ctx, &start, throw, 2, 1, 0, tframes, &once);
    ASSERT_EQ(-1, once.match.ball.holder, "control: the throw was released");
    play(ctx, &start, throw, 2, 3, 0, tframes, &tripled);
    play(ctx, &start, throw, 2, 1, 1, tframes, &restated);
    ASSERT(identical(&once, &tripled), "three copies of a throw in one frame are one throw");
    ASSERT(identical(&once, &restated), "restating a throw on every frame of its gather changes nothing");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 7. A stale beginning arriving late — the power or target of an action already under way, as a
//    redundant or reordered wire would deliver it — changes nothing. Under the phased messages this was
//    not so: an old {phase=POWER} landing after {phase=AIMED} un-aimed the pitch, which then went as a
//    leftmost release.
int test_a_late_beginning_changes_nothing(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_pitcher_ready(ctx);
    World mid, clean, late;
    say(ctx, pitch_power(0.4f));
    say(ctx, pitch_aim(0.1f));
    for (int f = 0; f < 10; f++) {
        tick(ctx);
    }
    capture(ctx, &mid);
    const int rest = pitch_windup_total_frames(0.4f);
    for (int f = 0; f < rest; f++) {
        tick(ctx);
    }
    capture(ctx, &clean);
    ASSERT_EQ(-1, clean.match.ball.holder, "control: the aimed pitch was released");

    restore(ctx, &mid);
    say(ctx, pitch_power(0.9f)); // an older, different power, arriving mid-windup
    for (int f = 0; f < rest; f++) {
        tick(ctx);
    }
    capture(ctx, &late);
    ASSERT(identical(&clean, &late), "a late pitch power is refused: the windup runs as declared, aimed");
    cleanup_scenario(ctx);

    ctx = create_scenario();
    fielder_with_ball(ctx);
    say(ctx, throw_target(BASE_SECOND));
    tick(ctx);
    say(ctx, throw_power(0.5f));
    tick(ctx);
    capture(ctx, &mid);
    for (int f = 0; f < 60; f++) {
        tick(ctx);
    }
    capture(ctx, &clean);
    ASSERT_EQ(-1, clean.match.ball.holder, "control: the throw was released");

    restore(ctx, &mid);
    say(ctx, throw_target(BASE_THIRD)); // a late target arriving after power is committed
    for (int f = 0; f < 60; f++) {
        tick(ctx);
    }
    capture(ctx, &late);
    ASSERT(identical(&clean, &late), "a late throw target is refused once power is committed");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_invalid_intent_kind_on_catching_channel_is_malformed(void)
{
    ScenarioContext* ctx = create_scenario();
    initialize_referee_from_physical_state(ctx);

    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = (IntentKind)999});
    ingest_intents(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ctx->state->channels);
    ASSERT_EQ(
        1, ctx->state->channels.catching.malformed,
        "out-of-range IntentKind on catching channel must be flagged malformed"
    );

    ctx->state->channels.catching.malformed = 0;
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = (IntentKind)-1});
    ingest_intents(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ctx->state->channels);
    ASSERT_EQ(
        1, ctx->state->channels.catching.malformed, "negative IntentKind on catching channel must be flagged malformed"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_catching_ai_handles_missing_pitcher_and_resets_timer_on_pickoff(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    AIControllerState ai;
    init_ai_controller(&ai, 0x12345u);

    const AICatchingPlan plan = {.formation = FORMATION_AUTO, .pitch_power = 0.2f, .pickoff_leads = 1};

    // 1. Missing pitcher post (baseman[0] == -1) with loose ball (-1) must not read players[-1].
    setup_pitcher_ready(ctx);
    int real_pitcher = m->fielding_posts.baseman[0];
    m->fielding_posts.baseman[0] = -1;
    m->ball.holder = -1;
    IntentChannel ch = {0};
    update_catching_ai(m, r, ctx->state->field_positions, &plan, &ai.minds[1], &ch);
    ASSERT_EQ(-1, ai.minds[1].batter_ready_timer, "missing pitcher post never starts batter_ready_timer");

    // 2. Restore pitcher with ball: timer counts up, then a pickoff throw (ball leaves hand) resets it
    // so the return throw cannot quick-pitch on arrival.
    m->fielding_posts.baseman[0] = real_pitcher;
    m->ball.holder = real_pitcher;
    r->half_inning.pitch_rights = PITCH_RIGHTS_GRANTED;
    for (int t = 0; t < 100; t++) {
        ch = (IntentChannel){0};
        update_catching_ai(m, r, ctx->state->field_positions, &plan, &ai.minds[1], &ch);
    }
    ASSERT_EQ(100, ai.minds[1].batter_ready_timer, "settle timer counts up while pitcher holds the ball");

    // Simulate pickoff throw in flight while batter remains ready and pitch rights stay granted.
    m->ball.holder = -1;
    ch = (IntentChannel){0};
    update_catching_ai(m, r, ctx->state->field_positions, &plan, &ai.minds[1], &ch);
    ASSERT_EQ(-1, ai.minds[1].batter_ready_timer, "ball leaving pitcher's hand resets batter_ready_timer");

    // Return throw arrives in pitcher's hand: settle window restarts at 1 (no quick-pitch).
    m->ball.holder = real_pitcher;
    ch = (IntentChannel){0};
    update_catching_ai(m, r, ctx->state->field_positions, &plan, &ai.minds[1], &ch);
    ASSERT_EQ(1, ai.minds[1].batter_ready_timer, "return throw restarts settle window from 1");
    for (int i = 0; i < ch.count; i++) {
        ASSERT(ch.message[i].kind != INTENT_PITCH_POWER, "no quick-pitch on the frame a return throw lands");
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_ai_minds_are_isolated_per_team(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_pitcher_ready(ctx);
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    r->scoreboard.teams[0].control = CONTROL_AI;
    r->scoreboard.teams[1].control = CONTROL_AI;

    AIControllerState ai;
    init_ai_controller(&ai, 0x51C5EEDu);
    ASSERT(ai.minds[0].rng_seed != ai.minds[1].rng_seed, "each team starts with its own independent RNG seed");
    ASSERT_EQ(
        ai_default_dials().thought_ticks, ai.minds[0].dials.thought_ticks, "team 0 starts with default level dials"
    );
    ASSERT_EQ(
        ai_default_dials().thought_ticks, ai.minds[1].dials.thought_ticks, "team 1 starts with default level dials"
    );

    // Running only the catching team (team 1) leaves team 0's mind untouched.
    r->scoreboard.teams[0].control = CONTROL_PLAYER_1;
    const AIMind team0_before = ai.minds[0];
    ai.minds[1].batter_ready_timer = 200; // past AI_PITCH_DELAY so team 1 draws from its RNG to pitch
    IntentChannels channels = {0};
    ai_update(m, r, ctx->state->field_positions, &ai, &channels);
    ASSERT(ai.minds[1].rng_seed != team0_before.rng_seed, "catching mind advances its own RNG stream");
    ASSERT(
        memcmp(&ai.minds[0], &team0_before, sizeof(AIMind)) == 0, "team 0's mind is byte-identical after team 1 acts"
    );

    // Now start a windup with sight_error set only on team 0: team 0 draws sight_scale, team 1 stays exact.
    r->scoreboard.teams[0].control = CONTROL_AI;
    m->players[0].batting.presence.base_id = BASE_HOME;
    m->players[0].batting.presence.state = PLAYER_STATE_AT_BAT;
    m->at_bat.cycle = BATTING_CYCLE_AWAITING_PITCH;
    m->catching_action.kind = CATCHING_ACTION_PITCHING;
    ai.minds[0].dials.sight_error = 0.25f;
    ai.minds[1].dials.sight_error = 0.0f;
    channels = (IntentChannels){0};
    ai_update(m, r, ctx->state->field_positions, &ai, &channels);
    ASSERT_EQ(1, ai.minds[0].sight_drawn, "team 0 draws its per-play sight factor when sight_error > 0");
    ASSERT_EQ(0, ai.minds[1].sight_drawn, "team 1 with exact sight does not draw");
    ASSERT_FLOAT_EQ(1.0f, ai.minds[1].sight_scale, 1e-6f, "team 1 stays at exact sight scale 1.0");
    ASSERT_EQ(1, ai.minds[0].swing.decided, "batting team 0 stores its swing plan on mind 0");
    ASSERT_EQ(0, ai.minds[1].swing.decided, "catching team 1's swing plan stays empty");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_pitch_refused_during_foul_and_end_of_inning_grace_windows(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_pitcher_ready(ctx);
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    r->half_inning.pitch_rights = PITCH_RIGHTS_GRANTED;

    // 1. During FOUL_STATE_DETECTED, pushing a pitch must be refused and must NOT cancel foul_state.
    r->referee.foul_state = FOUL_STATE_DETECTED;
    r->referee.foul_timer = 10;
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {0.5f}});
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_AIM, .as.pitch_aim = {0.0f}});
    simulate_frames(ctx, 1);
    ASSERT_EQ(CATCHING_ACTION_NONE, (int)m->catching_action.kind, "gate refuses pitch during FOUL_STATE_DETECTED");
    ASSERT_EQ(FOUL_STATE_DETECTED, (int)r->referee.foul_state, "refused pitch never cancels active foul reset");

    // 2. During END_INNING_STATE_DETECTED (normal period 0), consolidation closes at_bat.cycle and
    // pushing a pitch must not begin a windup or mutate strikes/balls.
    r->referee.foul_state = FOUL_STATE_NONE;
    r->referee.foul_timer = -1;
    r->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
    r->referee.end_of_inning_timer = 10;
    int strikes_before = r->half_inning.strikes;
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {0.5f}});
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_AIM, .as.pitch_aim = {0.0f}});
    simulate_frames(ctx, 1);
    ASSERT_EQ(
        CATCHING_ACTION_NONE, (int)m->catching_action.kind, "gate refuses pitch during END_INNING_STATE_DETECTED"
    );
    ASSERT_EQ(
        BATTING_CYCLE_CLOSED, (int)m->at_bat.cycle,
        "consolidation closes at_bat.cycle during END_INNING_STATE_DETECTED in normal innings"
    );
    ASSERT_EQ(strikes_before, r->half_inning.strikes, "no ghost strike during END_INNING_STATE_DETECTED");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

static int refusals_contain(const TickRefusals* refusals, RuleId rule, RefusalSide side)
{
    for (int i = 0; i < refusals->count; i++) {
        if (refusals->items[i].rule == rule && refusals->items[i].side == side) return 1;
    }
    return 0;
}

int test_gate_refusals_surface_through_tick_outputs(void)
{
    ScenarioContext* ctx = create_scenario();
    setup_pitcher_ready(ctx);
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    // 1. §24 pitch rights refusal surfaces via engine_tick -> TickOutputs.refusals
    r->half_inning.pitch_rights = PITCH_RIGHTS_NEED_FIELD_BASE;
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {0.5f}});
    TickOutputs out;
    engine_tick(
        m, r, ctx->state->field_positions, ctx->state->match_rosters, &ctx->state->channels,
        ctx->state->game_conclusion, &out
    );
    ASSERT(
        refusals_contain(&out.refusals, RULE_PITCH_NEEDS_PITCH_RIGHTS, REFUSAL_SIDE_CATCHING),
        "§24 pitch-rights refusal surfaces in TickOutputs.refusals"
    );

    // 2. Throw to home while standing at home surfaces RULE_THROW_TARGET_TOO_CLOSE
    r->half_inning.pitch_rights = PITCH_RIGHTS_GRANTED;
    intent_push(
        &ctx->state->channels.catching, (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {BASE_HOME}}
    );
    engine_tick(
        m, r, ctx->state->field_positions, ctx->state->match_rosters, &ctx->state->channels,
        ctx->state->game_conclusion, &out
    );
    ASSERT(
        refusals_contain(&out.refusals, RULE_THROW_TARGET_TOO_CLOSE, REFUSAL_SIDE_CATCHING),
        "throw-target-too-close refusal surfaces in TickOutputs.refusals"
    );

    // 3. §32 batter cannot RUNNER_ORDER_NOW before first pitch -> batting-side refusal
    setup_batter_at_home(ctx, 0);
    initialize_referee_from_physical_state(ctx);
    r->half_inning.batter_may_leave_home = 0;
    intent_push(
        &ctx->state->channels.batting,
        (IntentMessage){.kind = INTENT_RUNNER_ORDER, .as.runner_order = {.base = BASE_HOME, .order = RUNNER_ORDER_NOW}}
    );
    engine_tick(
        m, r, ctx->state->field_positions, ctx->state->match_rosters, &ctx->state->channels,
        ctx->state->game_conclusion, &out
    );
    ASSERT(
        refusals_contain(&out.refusals, RULE_BASE_RUN_BATTER_NEEDS_FIRST_PITCH, REFUSAL_SIDE_BATTING),
        "§32 batter-before-first-pitch refusal surfaces on batting side"
    );

    // 4. Competing catching claims (throw + drop + pitch same tick) surface both losers' RuleIds
    intent_push(
        &ctx->state->channels.catching, (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {BASE_FIRST}}
    );
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_DROP_BALL});
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {0.5f}});
    IngestedCommands ingested = ingest_intents(m, r, ctx->state->field_positions, &ctx->state->channels);
    ASSERT_EQ(1, ingested.throw.target_declared, "throw wins competing catching claims");
    ASSERT_EQ(0, ingested.drop_ball, "drop yields to throw");
    ASSERT_EQ(0, ingested.pitch.power_declared, "pitch yields to throw");
    ASSERT(
        refusals_contain(&ingested.refusals, RULE_DROP_NOT_WHILE_THROWING, REFUSAL_SIDE_CATCHING),
        "losing drop records RULE_DROP_NOT_WHILE_THROWING"
    );
    ASSERT(
        refusals_contain(&ingested.refusals, RULE_ONE_CATCHING_ACTION_PER_TICK, REFUSAL_SIDE_CATCHING),
        "losing pitch records RULE_ONE_CATCHING_ACTION_PER_TICK"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
