#include "scenario_builder.h"
#include "ball_flight.h"
#include "simulate.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "intent_channel.h"
#include "ingest.h"
#include "fielding.h"
#include "formations.h"
#include "field_layout.h"
#include "player_motion.h"
#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "vector_math.h"
#include <math.h>
#include <string.h>
#include "game_reset.h"

/**
 * CONTRACT: an order to a fielder is a DESTINATION for one tick, and the engine owns the run.
 *
 * A producer declares INTENT_MOVE_TARGET{point} for as long as it means it. Declared, it replaces the controlled man's
 * instinct; not declared, he does the sensible thing by himself. The engine keeps no order from one tick to the next,
 * so there is nothing to cancel, nothing to go stale over a reset, and a repeat cannot mean anything new.
 */

#define FIELDER_INDEX 15

// A world containing exactly one thing worth watching: a ball-holding fielder standing in the field
// with no pitch and no throw.
static ScenarioContext* fielder_scenario(void)
{
    ScenarioContext* ctx = create_scenario();
    move_pitcher_away(ctx);

    MatchSession* m = ctx->state->match;
    m->catching.controlled_fielder = FIELDER_INDEX;
    m->ball.holder = FIELDER_INDEX;
    m->ball.moving = 0;
    m->players[FIELDER_INDEX].body.location.x = 0.0f;
    m->players[FIELDER_INDEX].body.location.z = 5.0f;
    m->ball.location = (Vector3D){0.0f, BALL_HEIGHT_WITH_PLAYER, 5.0f};

    initialize_referee_from_physical_state(ctx);
    return ctx;
}

static void declare_move_target(ScenarioContext* ctx, float x, float z)
{
    IntentMessage msg = {.kind = INTENT_MOVE_TARGET};
    msg.as.move_target.point.x = x;
    msg.as.move_target.point.z = z;
    intent_push(&ctx->state->channels.catching, msg);
}

// The order taken in and the fielders set on their way, before anything has moved: his velocity as it was given.
static FielderOrder ingest_and_set_off(ScenarioContext* ctx)
{
    const IngestedCommands ingested =
        ingest_intents(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ctx->state->channels);
    move_fielders(ctx->state->match, ctx->state->field_positions, ingested.fielder_order, false, false);
    return ingested.fielder_order;
}

static float speed_xz(const MatchSession* m, int index)
{
    float vx = m->players[index].body.velocity.x;
    float vz = m->players[index].body.velocity.z;
    return sqrtf(vx * vx + vz * vz);
}

// The World, captured whole. MatchSession + GameRulesState is the whole of it by definition (the
// tick equation), and capturing it inside ONE scenario keeps the embedded name pointers identical,
// so a byte comparison means what it says.
typedef struct {
    MatchSession match;
    GameRulesState rules;
} WorldCapture;

static void capture_world(const ScenarioContext* ctx, WorldCapture* w)
{
    memcpy(&w->match, ctx->state->match, sizeof(MatchSession));
    memcpy(&w->rules, ctx->state->rules, sizeof(GameRulesState));
}

static void restore_world(ScenarioContext* ctx, const WorldCapture* w)
{
    memcpy(ctx->state->match, &w->match, sizeof(MatchSession));
    memcpy(ctx->state->rules, &w->rules, sizeof(GameRulesState));
}

static int worlds_identical(const WorldCapture* a, const WorldCapture* b)
{
    return memcmp(&a->match, &b->match, sizeof(MatchSession)) == 0 &&
           memcmp(&a->rules, &b->rules, sizeof(GameRulesState)) == 0;
}

// 1. One message, one tick: the fielder sets off toward the point at once and gains speed up to his own. Sent back the
//    way he came, he turns at once too, and starts from nothing.
int test_move_target_sets_velocity_toward_the_point(void)
{
    ScenarioContext* ctx = fielder_scenario();
    MatchSession* m = ctx->state->match;

    float gained = 0.0f;
    for (int i = 0; i < 80; i++) {
        declare_move_target(ctx, 0.0f, 25.0f); // straight ahead in +z
        simulate_frames(ctx, 1);
        gained = fminf(gained + RUN_ACCELERATION, RUN_SPEED);
        ASSERT_EQ(1, m->players[FIELDER_INDEX].motion.moving, "a declared destination starts the fielder moving");
        ASSERT_FLOAT_EQ(gained, m->players[FIELDER_INDEX].body.velocity.z, 1e-4f, "a little faster every tick");
        ASSERT_FLOAT_EQ(0.0f, m->players[FIELDER_INDEX].body.velocity.x, 1e-5f, "no sideways drift");
    }
    ASSERT_FLOAT_EQ(RUN_SPEED, gained, 1e-6f, "until he is at his own top speed");

    declare_move_target(ctx, 0.0f, -25.0f);
    simulate_frames(ctx, 1);
    ASSERT_FLOAT_EQ(
        -RUN_ACCELERATION, m->players[FIELDER_INDEX].body.velocity.z, 1e-5f, "turned round, he starts anew"
    );
    ASSERT(m->players[FIELDER_INDEX].body.orientation.z < 0.0f, "facing where he runs");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 2. The destination the fielder is already standing on is a no-op — it does not start a walk, and
//    re-sending it does not start one either. This is the oscillation the spike measured.
int test_move_target_at_the_fielder_is_a_no_op(void)
{
    ScenarioContext* ctx = fielder_scenario();
    MatchSession* m = ctx->state->match;
    Vector3D where = m->players[FIELDER_INDEX].body.location;

    for (int i = 0; i < 10; i++) {
        declare_move_target(ctx, where.x, where.z);
        ingest_and_set_off(ctx);
        ASSERT_EQ(0, m->players[FIELDER_INDEX].motion.moving, "a fielder sent where it stands does not set off");
        ASSERT_FLOAT_EQ(0.0f, speed_xz(m, FIELDER_INDEX), 1e-6f, "and has no velocity to integrate");
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 3. The run ends by itself, and a fielder told every tick to be where he is stands still.
int test_move_target_stops_on_arrival(void)
{
    ScenarioContext* ctx = fielder_scenario();
    MatchSession* m = ctx->state->match;

    for (int i = 0; i < 200; i++) {
        declare_move_target(ctx, 0.0f, 10.0f);
        simulate_frames(ctx, 1);
    }
    ASSERT_EQ(0, m->players[FIELDER_INDEX].motion.moving, "the fielder stops when it gets there");
    const Vector3D there = {0.0f, 0.0f, 10.0f};
    const Vector3D settled = m->players[FIELDER_INDEX].body.location;
    ASSERT(vec3_distance_xz(&there, &settled) <= TARGET_ACHIEVED_THRESHOLD, "and it stops AT the point it was sent to");
    for (int i = 0; i < 200; i++) {
        declare_move_target(ctx, 0.0f, 10.0f);
        simulate_frames(ctx, 1);
        ASSERT_EQ(0, m->players[FIELDER_INDEX].motion.moving, "restating a reached destination never restarts a run");
    }
    ASSERT(vec3_distance_xz(&settled, &m->players[FIELDER_INDEX].body.location) < 1e-6f, "and he does not creep");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 4. Repeat safety within a tick: two identical messages in one tick are one message.
//    Same-kind duplicates are last-write-wins by construction (intents.h), which for a value that
//    equals itself means the second one is free.
int test_duplicate_messages_in_one_frame_equal_one(void)
{
    ScenarioContext* ctx = fielder_scenario();

    WorldCapture start, single, doubled;
    capture_world(ctx, &start);

    declare_move_target(ctx, -8.0f, 14.0f);
    simulate_frames(ctx, 30);
    capture_world(ctx, &single);

    restore_world(ctx, &start);
    declare_move_target(ctx, -8.0f, 14.0f);
    declare_move_target(ctx, -8.0f, 14.0f);
    declare_move_target(ctx, -8.0f, 14.0f);
    simulate_frames(ctx, 30);
    capture_world(ctx, &doubled);

    ASSERT(worlds_identical(&single, &doubled), "three copies of one message in one frame are one message");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 5. Without the ball in hand there is nobody to steer, and the gate says so.
int test_move_target_refused_without_a_controlled_fielder(void)
{
    ScenarioContext* ctx = fielder_scenario();
    ctx->state->match->ball.holder = -1;

    declare_move_target(ctx, 0.0f, 25.0f);
    const IngestedCommands ingested =
        ingest_intents(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ctx->state->channels);
    ASSERT_EQ(-1, ingested.fielder_order.fielder, "a refused message orders nobody");
    ASSERT_EQ(1, ingested.refusals.count, "one refusal recorded");
    ASSERT_EQ(RULE_MOVE_NEEDS_BALL_IN_HAND, ingested.refusals.items[0].rule, "names ball-in-hand rule");
    ASSERT_EQ(0, ctx->state->channels.catching.count, "and the gate still drained it: a refusal is not a leak");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 6. No recipe that puts the world back between plays leaves a man still getting his balance from a throw.
int test_reset_recipes_leave_no_throw_recovery(void)
{
    for (int recipe = 0; recipe < 3; recipe++) {
        ScenarioContext* ctx = fielder_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* rules = ctx->state->rules;
        m->players[FIELDER_INDEX].fielding.throw_recovery_ticks = 1;
        if (recipe == 0) reset_for_foul_play(m, ctx->state->field_positions, rules);
        if (recipe == 1) reset_for_new_half_inning(m, ctx->state->field_positions, ctx->state->match_rosters, rules);
        if (recipe == 2) {
            reset_for_next_pair(m, ctx->state->field_positions, &rules->scoreboard, &rules->homerun_contest);
        }
        ASSERT_EQ(0, m->players[FIELDER_INDEX].fielding.throw_recovery_ticks, "a reset cancels throw recovery");
        cleanup_scenario(ctx);
    }
    return TEST_PASSED;
}

// 7. One body, one speed: a fielder runs as fast as the same man would between bases, by his rating alone.
int test_fielder_run_speed_scales_with_attributes(void)
{
    ScenarioContext* ctx = fielder_scenario();
    MatchSession* m = ctx->state->match;
    float speeds[6] = {0};
    for (int rating = 0; rating <= 5; rating++) {
        m->players[FIELDER_INDEX].attributes.speed = rating;
        for (int i = 0; i < 80; i++) {
            declare_move_target(ctx, 0.0f, 40.0f);
            simulate_frames(ctx, 1);
        }
        speeds[rating] = speed_xz(m, FIELDER_INDEX);
        m->players[FIELDER_INDEX].body.location = (Vector3D){0.0f, 0.0f, 0.0f};
        stop_movement(m->players, FIELDER_INDEX);
    }
    ASSERT_FLOAT_EQ(RUN_SPEED, speeds[0], 1e-6f, "an unset rating runs at RUN_SPEED");
    ASSERT_FLOAT_EQ(RUN_SPEED, speeds[3], 1e-6f, "and so does the middle one");
    for (int rating = 2; rating <= 5; rating++) {
        ASSERT_FLOAT_EQ(
            RUN_SPEED_ATTR_STEP, speeds[rating] - speeds[rating - 1], 1e-6f, "every step is worth the same"
        );
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// A throw to first with the first baseman at `x` metres to the side of his base and everybody else far away: who has it
// in his hands after the first tick, and where he is going.
static int whose_throw(float metres_off, Vector3D* going_to, Vector3D* base_post)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    const int first = m->fielding_posts.baseman[BASE_FIRST];
    const int begin = team_player_begin((m->batting_team + 1) % 2);
    const Vector3D post = field_base_guard_point(ctx->state->field_positions, BASE_FIRST);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (player_is_fielding(m, i)) m->players[i].body.location = (Vector3D){0.0f, 0.0f, -90.0f + (float)(i - begin)};
    }
    m->players[first].body.location = (Vector3D){post.x + metres_off, 0.0f, post.z};
    m->ball.location = (Vector3D){post.x + 20.0f, 1.2f, post.z + 5.0f};
    launch_thrown_ball(&m->ball, (Vector3D){-0.60f, 0.06f, -0.15f}, begin, BASE_FIRST);
    m->ball.holder = -1;
    m->catching.controlled_fielder = -1;
    simulate(m, ctx->state->field_positions, NO_FIELDER_ORDER, false, false);
    const int whose = m->catching.controlled_fielder;
    *base_post = post;
    *going_to = (whose == -1) ? post : m->players[whose].body.target_location;
    const int is_first = (whose == first);
    cleanup_scenario(ctx);
    return is_first;
}

// A throw is a ball like any other. Whoever will be on its base in time has the first claim and waits for it there;
// when nobody will, it is for whoever can meet it soonest. Either way the man it is for is the controlled one at once.
int test_a_throw_nobody_waits_for_is_a_loose_ball(void)
{
    Vector3D going_to, post;
    ASSERT(whose_throw(3.0f, &going_to, &post), "a baseman who gets back in time has the throw");
    ASSERT(vec3_distance_xz(&going_to, &post) < 0.01f, "and goes to his base for it");
    ASSERT(whose_throw(9.0f, &going_to, &post), "one who does not is still the soonest to the ball");
    ASSERT(vec3_distance_xz(&going_to, &post) > 1.0f, "and goes to meet it, not to an empty base");
    return TEST_PASSED;
}

int test_formation_intent_is_repeat_safe_and_refused_during_pitch(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    ASSERT_EQ(FORMATION_AUTO, m->fielding_posts.formation, "starts automatic");

    // Declare EDGES twice: repeat-safe value intent.
    for (int rep = 0; rep < 2; rep++) {
        IntentChannels ch = {0};
        intent_push(
            &ch.catching,
            (IntentMessage){.kind = INTENT_SET_FORMATION, .as.set_formation = {.formation = FORMATION_EDGES}}
        );
        IngestedCommands cmd = ingest_intents(m, r, field, &ch);
        ASSERT_EQ(0, ch.catching.malformed, "valid formation is not malformed");
        ASSERT_EQ(0, cmd.refusals.count, "allowed while not pitching");
        ASSERT_EQ(1, cmd.formation_declared, "command ingested");
        ASSERT_EQ(FORMATION_EDGES, cmd.formation, "edges value carried");
        m->fielding_posts.formation = cmd.formation;
    }
    ASSERT_EQ(FORMATION_EDGES, m->fielding_posts.formation, "repeated EDGES stays EDGES");

    // Refused during pitch delivery with RULE_FORMATION_NOT_WHILE_PITCHING.
    m->ball.pitch_in_flight = 1;
    {
        IntentChannels ch = {0};
        intent_push(
            &ch.catching,
            (IntentMessage){.kind = INTENT_SET_FORMATION, .as.set_formation = {.formation = FORMATION_AUTO}}
        );
        IngestedCommands cmd = ingest_intents(m, r, field, &ch);
        ASSERT_EQ(0, cmd.formation_declared, "refused during pitch");
        ASSERT_EQ(1, cmd.refusals.count, "one refusal recorded");
        ASSERT_EQ(RULE_FORMATION_NOT_WHILE_PITCHING, cmd.refusals.items[0].rule, "names pitch refusal rule");
    }
    m->ball.pitch_in_flight = 0;

    // Malformed enum value is flagged on the channel, not silently refused.
    {
        IntentChannels ch = {0};
        intent_push(
            &ch.catching,
            (IntentMessage){.kind = INTENT_SET_FORMATION, .as.set_formation = {.formation = (FieldingFormation)99}}
        );
        IngestedCommands cmd = ingest_intents(m, r, field, &ch);
        ASSERT_EQ(1, ch.catching.malformed, "out-of-range formation is malformed");
        ASSERT_EQ(0, cmd.formation_declared, "malformed formation not applied");
    }

    // Preserved across foul reset, reset to AUTO on side change.
    reset_for_foul_play(m, field, r);
    ASSERT_EQ(FORMATION_EDGES, m->fielding_posts.formation, "formation choice survives a foul reset");
    reset_for_new_half_inning(m, field, ctx->state->match_rosters, r);
    ASSERT_EQ(FORMATION_AUTO, m->fielding_posts.formation, "new half-inning resets formation to automatic");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_men_hold_posts_before_pitch_and_cover_open_bases_on_hit(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    const FieldPositions* field = ctx->state->field_positions;

    // At rest with the ball at home, fielders hold their formation posts rather than standing on bases.
    give_ball_to_pitcher(ctx);
    const int begin = team_player_begin((m->batting_team + 1) % 2);
    move_fielders(m, field, NO_FIELDER_ORDER, false, false);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (!player_is_fielding(m, i) || i == m->fielding_posts.baseman[BASE_HOME]) continue;
        ASSERT_EQ(0, m->players[i].motion.moving, "fielders at their 0-tilanne posts stand still before the pitch");
    }

    // Once a batted ball is in flight (after reaction ticks), open bases are covered immediately by the soonest free
    // men.
    m->ball.location = (Vector3D){0.0f, 1.0f, -5.0f};
    launch_batted_ball(&m->ball, (Vector3D){0.15f, 0.12f, -0.45f}, 0);
    move_fielders(m, field, NO_FIELDER_ORDER, false, false);
    int covered[BASE_COUNT] = {0};
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        if (!player_is_fielding(m, i) || !m->players[i].motion.moving) continue;
        for (int b = BASE_FIRST; b < BASE_COUNT; b++) {
            const Vector3D guard = field_base_guard_point(field, (BaseID)b);
            if (vec3_distance_xz(&m->players[i].body.target_location, &guard) < 1e-4f) covered[b]++;
        }
    }
    ASSERT_EQ(1, covered[BASE_FIRST], "1st base gets a coverer immediately on contact");
    ASSERT_EQ(1, covered[BASE_SECOND], "2nd base gets a coverer immediately on contact");
    ASSERT_EQ(1, covered[BASE_THIRD], "3rd base gets a coverer immediately on contact");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 1st-base throws from home:
//   1. §24 pitch rights needing a field base keep open bases covered even while the lukkari holds the ball at home.
//   2. In 1-tilanne from standstill at his formation post, 1-vahti reaches 1st base in time for a full-power throw
//      from a power-5 lukkari and catches it while guarding 1st base.
//   3. When a throw from home outruns 1-vahti (e.g. from Edges), he catches it cleanly on the run in the air rather
//      than letting it phase through him into foul ground.
int test_first_base_throw_from_home_and_pitch_rights_base_cover(void)
{
    // Part 1: PITCH_RIGHTS_NEED_FIELD_BASE keeps 1st base covered even in takatilanne.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        const FieldPositions* field = ctx->state->field_positions;
        place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
        give_ball_to_pitcher(ctx);
        ctx->state->rules->half_inning.pitch_rights = PITCH_RIGHTS_NEED_FIELD_BASE;
        const int first = m->fielding_posts.baseman[BASE_FIRST];
        m->players[first].body.location = formation_post_location(field, FORMATION_PATTERN_THIRD, 1);

        move_fielders(m, field, NO_FIELDER_ORDER, false, true);
        ASSERT_EQ(1, m->players[first].motion.moving, "1-vahti moves to cover 1st when pitch rights need a base");
        ASSERT(
            vec3_distance_xz(&m->players[first].body.target_location, &field->first_base_post) < 1e-4f,
            "1-vahti targets 1st base guard point"
        );
        cleanup_scenario(ctx);
    }

    // Part 2: In 1-tilanne from standstill, even a slow (speed 1) 1-vahti catches a crisp throw from a power-5
    // lukkari ON 1st base.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        const FieldPositions* field = ctx->state->field_positions;
        place_runner_at_base(ctx, 0, BASE_FIRST, 0.0f);
        give_ball_to_pitcher(ctx);
        const int lukkari = m->fielding_posts.baseman[BASE_HOME];
        const int first = m->fielding_posts.baseman[BASE_FIRST];
        m->players[lukkari].attributes.power = 5;
        m->players[first].attributes.speed = 1;
        m->players[first].body.location = formation_post_location(field, FORMATION_PATTERN_FIRST, 1);
        stop_movement(m->players, first);

        intent_push(
            &ctx->state->channels.catching,
            (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {BASE_FIRST}}
        );
        intent_push(
            &ctx->state->channels.catching, (IntentMessage){.kind = INTENT_THROW_POWER, .as.throw_power = {0.80f}}
        );

        int caught_on_first = 0;
        for (int t = 0; t < 120; t++) {
            simulate_frames(ctx, 1);
            if (m->ball.holder == first) {
                caught_on_first = fielder_guards_base(m, field, first, BASE_FIRST) ? 1 : 0;
                break;
            }
        }
        ASSERT_EQ(first, m->ball.holder, "1-vahti catches the full-power throw from home");
        ASSERT_EQ(1, caught_on_first, "and catches it while legally guarding 1st base in 1-tilanne");
        cleanup_scenario(ctx);
    }

    // Part 3: From Edges (far off 1st), a full-power bullet outruns 1-vahti to the base, but he catches it in the air
    // instead of letting it pass through him and bounce into foul ground.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        const FieldPositions* field = ctx->state->field_positions;
        give_ball_to_pitcher(ctx);
        m->fielding_posts.formation = FORMATION_EDGES;
        const int lukkari = m->fielding_posts.baseman[BASE_HOME];
        const int first = m->fielding_posts.baseman[BASE_FIRST];
        m->players[lukkari].attributes.power = 5;
        m->players[first].body.location = formation_post_location(field, FORMATION_PATTERN_EDGES, 1);
        stop_movement(m->players, first);

        intent_push(
            &ctx->state->channels.catching,
            (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {BASE_FIRST}}
        );
        intent_push(
            &ctx->state->channels.catching, (IntentMessage){.kind = INTENT_THROW_POWER, .as.throw_power = {1.0f}}
        );

        int bounced_before_catch = 0;
        for (int t = 0; t < 120; t++) {
            simulate_frames(ctx, 1);
            if (m->ball.holder == -1 && m->ball.flight_has_hit_ground) bounced_before_catch = 1;
            if (m->ball.holder == first) break;
        }
        ASSERT_EQ(first, m->ball.holder, "1-vahti catches the throw from home even starting from Edges");
        ASSERT_EQ(0, bounced_before_catch, "caught cleanly in the air instead of passing through into foul ground");
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}
