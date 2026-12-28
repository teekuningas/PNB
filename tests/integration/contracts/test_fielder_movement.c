#include "scenario_builder.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "intent_channel.h"
#include "ingest.h"
#include "actualize.h"
#include "actions/fielder_movement.h"
#include "player_motion.h"
#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include <math.h>
#include <string.h>
#include "game_reset.h"

/**
 * CONTRACT: the controlled fielder's movement is a DESTINATION, and the engine owns the walk.
 *
 * A producer declares INTENT_MOVE_TARGET{point} — a complete current value, held until replaced —
 * and the engine walks the controlled fielder there at RUN_SPEED. The producer never sends a
 * direction, an edge, or a "stop"; "stop" is just the point the fielder is standing on.
 *
 * The load-bearing property is idempotence, and it is the reason the shape was chosen: a message
 * that means the same thing however often it arrives is what makes "declare only when it changes" a
 * lossless compression of a per-tick value stream, and what makes rollback — which repeats the last
 * input it has when the next one is late — correct by construction. It is also not free: a spike
 * whose mover was NOT idempotent oscillated (arrive, stop, be re-sent to the point it stood on,
 * start) and drove the home-run contest into an illegal state.
 *
 * The tests below assert that in three strengths: one frame (the velocity is right), one arrival
 * (it stops and stays stopped), and one whole walk re-declared on every single frame of it (the
 * World comes out byte-identical to the walk that was declared once).
 */

#define FIELDER_INDEX 15

// A world containing exactly one thing worth watching: a controlled fielder standing in the field
// with nobody holding the ball, no pitch, no throw.
static ScenarioContext* fielder_scenario(void)
{
    ScenarioContext* ctx = create_scenario();
    move_pitcher_away(ctx);

    MatchSession* m = ctx->state->match;
    m->catching.controlled_fielder = FIELDER_INDEX;
    m->ball.holder = -1;
    m->ball.moving = 0;
    m->players[FIELDER_INDEX].body.location.x = 0.0f;
    m->players[FIELDER_INDEX].body.location.z = 5.0f;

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

// One frame of the ENGINE only — no producers, no physics — so the velocity can be read at the
// instant ingestion and actualization have run and nothing has integrated it yet.
static void ingest_and_actualize(ScenarioContext* ctx)
{
    {
        IngestedCommands ingested =
            ingest_intents(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ctx->state->channels);
        actualize(ctx->state->match, ctx->state->rules, ctx->state->field_positions, &ingested);
    }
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

// 1. One message, one frame: the fielder sets off toward the point, at RUN_SPEED and not the
//    auto-fielders' WALK_SPEED. The speed assertion is the one that would have caught the obvious
//    wrong implementation — reusing move_to_target, which walks at half the pace and never hands a
//    carried ball its velocity.
int test_move_target_sets_velocity_toward_the_point(void)
{
    ScenarioContext* ctx = fielder_scenario();
    MatchSession* m = ctx->state->match;

    declare_move_target(ctx, 0.0f, 25.0f); // straight ahead in +z
    ingest_and_actualize(ctx);

    ASSERT_EQ(1, m->players[FIELDER_INDEX].motion.moving, "a declared destination starts the fielder moving");
    ASSERT_FLOAT_EQ(RUN_ACCEL_PER_TICK, speed_xz(m, FIELDER_INDEX), 1e-5f, "the first tick accelerates from rest");
    ASSERT(m->players[FIELDER_INDEX].body.velocity.z > 0.0f, "and it is heading toward the point, not away");
    ASSERT_FLOAT_EQ(0.0f, m->players[FIELDER_INDEX].body.velocity.x, 1e-5f, "no sideways drift on a straight line");
    ASSERT_EQ(1, m->ball.needs_move_update, "a change of the carrier's velocity has to be offered to a carried ball");
    for (int t = 0; t < 60; t++) {
        ingest_and_actualize(ctx);
    }
    ASSERT_FLOAT_EQ(RUN_SPEED, speed_xz(m, FIELDER_INDEX), 1e-5f, "and sustained movement reaches RUN_SPEED");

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
        ingest_and_actualize(ctx);
        ASSERT_EQ(0, m->players[FIELDER_INDEX].motion.moving, "a fielder sent where it stands does not set off");
        ASSERT_FLOAT_EQ(0.0f, speed_xz(m, FIELDER_INDEX), 1e-6f, "and has no velocity to integrate");
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 3. The walk ends by itself: the fielder arrives, stops, and stays stopped with the destination
//    still standing. Nothing has to send a "stop".
int test_move_target_stops_on_arrival(void)
{
    ScenarioContext* ctx = fielder_scenario();
    MatchSession* m = ctx->state->match;

    declare_move_target(ctx, 0.0f, 10.0f); // 5 units away: ~42 frames at RUN_SPEED
    simulate_frames(ctx, 200);

    ASSERT_EQ(0, m->players[FIELDER_INDEX].motion.moving, "the fielder stops when it gets there");
    float dz = m->players[FIELDER_INDEX].body.location.z - 10.0f;
    float dx = m->players[FIELDER_INDEX].body.location.x;
    ASSERT(sqrtf(dx * dx + dz * dz) <= TARGET_ACHIEVED_THRESHOLD, "and it stops AT the point it was sent to");
    ASSERT_EQ(
        1, m->catching.controlled_move_target_active,
        "the destination is held, not consumed — arriving is not the same as being cancelled"
    );

    // And now the hazard itself: a producer that keeps restating the destination it already
    // reached. This is what the non-idempotent spike did on every tick — arrive, stop, be sent to
    // the point it was standing on, start — and that oscillation alone was enough to push the
    // home-run contest out of a legal state. The fielder must not twitch, and must not drift.
    Vector3D settled = m->players[FIELDER_INDEX].body.location;
    for (int i = 0; i < 200; i++) {
        declare_move_target(ctx, 0.0f, 10.0f);
        simulate_frames(ctx, 1);
        ASSERT_EQ(0, m->players[FIELDER_INDEX].motion.moving, "restating a reached destination never restarts a walk");
    }
    float driftX = m->players[FIELDER_INDEX].body.location.x - settled.x;
    float driftZ = m->players[FIELDER_INDEX].body.location.z - settled.z;
    ASSERT_FLOAT_EQ(0.0f, sqrtf(driftX * driftX + driftZ * driftZ), 1e-6f, "and the fielder does not creep");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 4. REPEAT SAFETY, the whole claim in one assertion: a walk declared ONCE and the same walk
//    re-declared on every single frame of it produce a byte-identical World.
//
//    This is the mechanism that holds the message law ("never anything that means something
//    different when applied twice") rather than vigilance holding it. A rollback re-applies the last
//    input it has for every frame it re-simulates; if that were not a no-op, every rolled-back frame
//    would be a divergence. It is written over the whole World, so it will keep catching the
//    violation when some future intent introduces one.
int test_restating_the_move_target_changes_nothing(void)
{
    ScenarioContext* ctx = fielder_scenario();

    WorldCapture start, once, restated;
    capture_world(ctx, &start);

    // Declared once, then left alone for the whole walk.
    declare_move_target(ctx, 6.0f, 20.0f);
    simulate_frames(ctx, 120);
    capture_world(ctx, &once);

    // The same walk, restated every frame of it.
    restore_world(ctx, &start);
    for (int i = 0; i < 120; i++) {
        declare_move_target(ctx, 6.0f, 20.0f);
        simulate_frames(ctx, 1);
    }
    capture_world(ctx, &restated);

    ASSERT(worlds_identical(&once, &restated), "restating a destination on every frame must change nothing at all");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 5. And the same law within a single frame: two identical messages in one tick are one message.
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

// 6. With nobody controlled there is nobody to send anywhere, and the gate says so rather than
//    storing a destination against a fielder that does not exist.
int test_move_target_refused_without_a_controlled_fielder(void)
{
    ScenarioContext* ctx = fielder_scenario();
    MatchSession* m = ctx->state->match;
    m->catching.controlled_fielder = -1;

    declare_move_target(ctx, 0.0f, 25.0f);
    ingest_and_actualize(ctx);

    ASSERT_EQ(
        0, m->catching.controlled_move_target_active, "a refused message leaves no destination behind in the engine"
    );
    ASSERT_EQ(0, ctx->state->channels.catching.count, "and the gate still drained it — a refusal is not a leak");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/**
 * CONTRACT: no fielding state survives a reset recipe.
 *
 * The reset recipes put the physical world back between plays. A destination that outlived one is a
 * controller's intent from a play that no longer exists, and the engine would act on it — walking the
 * fielder off toward a point that meant something in a world that has been taken away. The engine's
 * own ball prediction is the same kind of stale.
 *
 * It asserts the CLAIM ("nothing a fielder was told survives") against the REAL recipes rather than
 * against the one function that happens to clear it today. That distinction is not academic here:
 * the last field to move house — the ball target point, which came out of camera state in this slice
 * — was cleared by a different recipe from the one that clears the destination, and a whole-struct
 * clear in the wrong recipe would have left it standing with all five tiers green. The channel slice
 * lost two declarations to exactly that shape.
 */
int test_reset_recipes_leave_no_fielding_state(void)
{
    ScenarioContext* ctx = fielder_scenario();
    MatchSession* m = ctx->state->match;
    FieldingPlayerState* fielding = &m->players[FIELDER_INDEX].fielding;

    // Everything a play can leave behind on the catching side.
    m->catching.controlled_move_target.x = 17.0f;
    m->catching.controlled_move_target.z = -23.0f;
    m->catching.controlled_move_target_active = 1;
    m->catching.ball_target_point.x = -9.0f;
    m->catching.ball_target_point.z = 31.0f;
    fielding->throw_recovery_ticks = 1;

    reset_for_foul_play(m, ctx->state->field_positions, ctx->state->rules);

    ASSERT_EQ(
        0, m->catching.controlled_move_target_active,
        "a foul reset leaves the controlled fielder with nowhere it was told to go"
    );
    ASSERT_FLOAT_EQ(0.0f, m->catching.controlled_move_target.x, 1e-6f, "and no coordinates of it either");
    ASSERT_FLOAT_EQ(0.0f, m->catching.controlled_move_target.z, 1e-6f, "and no coordinates of it either");
    ASSERT_FLOAT_EQ(0.0f, m->catching.ball_target_point.x, 1e-6f, "nor a prediction about a ball that is gone");
    ASSERT_FLOAT_EQ(0.0f, m->catching.ball_target_point.z, 1e-6f, "nor a prediction about a ball that is gone");
    ASSERT_EQ(0, fielding->throw_recovery_ticks, "a foul cancels physical throw recovery");

    // The other two recipes, on the same claim.
    m->catching.controlled_move_target.x = 5.0f;
    m->catching.controlled_move_target_active = 1;
    m->catching.ball_target_point.z = 12.0f;
    fielding->throw_recovery_ticks = 1;
    reset_for_new_half_inning(m, ctx->state->field_positions, ctx->state->match_rosters, ctx->state->rules);
    ASSERT_EQ(0, m->catching.controlled_move_target_active, "a half-inning reset leaves no destination");
    ASSERT_FLOAT_EQ(0.0f, m->catching.ball_target_point.z, 1e-6f, "a half-inning reset leaves no prediction");
    ASSERT_EQ(0, fielding->throw_recovery_ticks, "a half-inning cancels physical throw recovery");

    m->catching.controlled_move_target.x = 5.0f;
    m->catching.controlled_move_target_active = 1;
    m->catching.ball_target_point.z = 12.0f;
    fielding->throw_recovery_ticks = 1;
    reset_for_next_pair(
        m, ctx->state->field_positions, &ctx->state->rules->scoreboard, &ctx->state->rules->homerun_contest
    );
    ASSERT_EQ(0, m->catching.controlled_move_target_active, "a contest-pair reset leaves no destination");
    ASSERT_FLOAT_EQ(0.0f, m->catching.ball_target_point.z, 1e-6f, "a contest-pair reset leaves no prediction");
    ASSERT_EQ(0, fielding->throw_recovery_ticks, "a contest pair cancels physical throw recovery");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 8. One body, one sprint speed with acceleration: controlled fielders and base runners share
//    player_run_speed (1..5 centered on RUN_SPEED; unset 0 -> RUN_SPEED), accelerating smoothly
//    from rest at RUN_ACCEL_PER_TICK up to their top speed.
int test_fielder_run_speed_scales_with_attributes(void)
{
    ScenarioContext* ctx = fielder_scenario();
    MatchSession* m = ctx->state->match;

    const float expected_default = fielder_run_speed(&m->players[FIELDER_INDEX]);
    ASSERT_FLOAT_EQ(RUN_SPEED, expected_default, 1e-6f, "unset speed (0) yields exact RUN_SPEED");

    m->players[FIELDER_INDEX].attributes.speed = 3;
    ASSERT_FLOAT_EQ(RUN_SPEED, fielder_run_speed(&m->players[FIELDER_INDEX]), 1e-6f, "speed 3 centers on RUN_SPEED");
    ASSERT_FLOAT_EQ(
        player_run_speed(&m->players[FIELDER_INDEX]), fielder_run_speed(&m->players[FIELDER_INDEX]), 1e-6f,
        "fielder and runner share one unified run-speed formula"
    );

    // First tick from rest steps by RUN_ACCEL_PER_TICK; sustained ticks accelerate to top speed.
    m->players[FIELDER_INDEX].attributes.speed = 1;
    declare_move_target(ctx, 0.0f, 25.0f);
    ingest_and_actualize(ctx);
    ASSERT_FLOAT_EQ(RUN_ACCEL_PER_TICK, speed_xz(m, FIELDER_INDEX), 1e-5f, "first tick accelerates from rest");
    for (int t = 0; t < 60; t++) {
        ingest_and_actualize(ctx);
    }
    const float slow_v = speed_xz(m, FIELDER_INDEX);
    ASSERT_FLOAT_EQ(
        fielder_run_speed(&m->players[FIELDER_INDEX]), slow_v, 1e-5f, "slow fielder reaches fielder_run_speed(1)"
    );

    m->players[FIELDER_INDEX].attributes.speed = 5;
    for (int t = 0; t < 60; t++) {
        ingest_and_actualize(ctx);
    }
    const float fast_v = speed_xz(m, FIELDER_INDEX);
    ASSERT_FLOAT_EQ(
        fielder_run_speed(&m->players[FIELDER_INDEX]), fast_v, 1e-5f, "fast fielder reaches fielder_run_speed(5)"
    );

    ASSERT(slow_v < RUN_SPEED && RUN_SPEED < fast_v, "speed 1 < speed 3 < speed 5 strictly");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
