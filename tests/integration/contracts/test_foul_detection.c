#include "intent_channel.h"
#include "state_validator.h"
#include "scenario_builder.h"
#include "ball_flight.h"
#include "field_layout.h"
#include "tick_outputs.h"
#include "rules_state.h"
#include "test_helpers.h"
#include "all_contracts.h"

/**
 * CONTRACT: When the ball hits the ground out of bounds after a bat hit,
 * the referee transitions foul_state to FOUL_STATE_DETECTED.
 */
int test_foul_detected_on_out_of_bounds_hit(void)
{
    ScenarioContext* ctx = create_scenario();

    setup_batter_at_home(ctx, 1);
    move_pitcher_away(ctx);

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    // Place ball clearly behind home line (out of bounds)
    ctx->state->match->ball.location.x = 0.0f;
    ctx->state->match->ball.location.y = 0.0f;
    ctx->state->match->ball.location.z = 10.0f;
    ctx->state->match->ball.on_ground = 1;
    ctx->state->match->ball.moving = 0;
    ctx->state->match->ball.velocity.x = 0.0f;
    ctx->state->match->ball.velocity.y = 0.0f;
    ctx->state->match->ball.velocity.z = 0.0f;

    ctx->state->rules->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    ctx->state->match->events.ball_hit_ground = 1;

    ASSERT_EQ(FOUL_STATE_NONE, ctx->state->rules->referee.foul_state, "Precondition: foul_state should be NONE");
    ASSERT_EQ(0, ctx->state->rules->between_pitch.has_ball_hit_ground, "Precondition: has_ball_hit_ground should be 0");

    simulate_frames(ctx, 1);

    ASSERT_EQ(
        FOUL_STATE_DETECTED, ctx->state->rules->referee.foul_state,
        "Foul state should be DETECTED after out-of-bounds hit"
    );
    ASSERT_EQ(EVENT_OUT_OF_BOUNDS, ctx->state->announcement, "the referee should announce OUT_OF_BOUNDS");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/**
 * CONTRACT: An unbounced batted fly ball clearing the outfield boards triggers an immediate
 * simultaneous laiton (FOUL_STATE_DETECTED + EVENT_OUT_OF_BOUNDS, or EVENT_OUT + burn on 3rd strike),
 * voids pending runs, cannot be caught outside the arena, and publishes TickFacts.ball_splashed_lake
 * when it drops into the scenic lake.
 */
int test_over_the_fence_fly_ball_calls_laiton_and_splashes_lake(void)
{
    ScenarioContext* ctx = create_scenario();

    setup_batter_at_home(ctx, 1);
    move_pitcher_away(ctx);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    // Place a fielder right at the back board to prove an over-the-fence ball cannot be caught past the fence.
    m->players[19].body.location = (Vector3D){40.0f, BALL_HEIGHT_WITH_PLAYER, ARENA_BACK_BOARD_Z + 0.6f};
    m->players[19].body.previous_location = m->players[19].body.location;

    // Give a runner a pending run while the fly ball is in the air; clearing the fence must void it immediately.
    r->referee.batting_players[0].has_pending_run = 1;
    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;

    // Launch an unbounced batted fly ball just inside the back board, sailing cleanly over it into the lake.
    m->ball.location = (Vector3D){40.0f, 3.0f, ARENA_BACK_BOARD_Z + 0.3f};
    m->ball.previous_location = m->ball.location;
    launch_batted_ball(&m->ball, (Vector3D){0.0f, 0.0f, -0.70f}, 0);

    simulate_frames(ctx, 1);

    ASSERT_EQ(1, m->ball.left_arena, "Unbounced batted fly ball above board height leaves the arena");
    ASSERT_EQ(-1, m->ball.holder, "Fielder by the board cannot reach over the fence to catch it");
    ASSERT_EQ(FOUL_STATE_DETECTED, r->referee.foul_state, "Clearing the fence calls laiton on the exact same tick");
    ASSERT_EQ(EVENT_OUT_OF_BOUNDS, ctx->state->announcement, "Clearing the fence announces OUT_OF_BOUNDS");
    ASSERT_EQ(0, r->referee.batting_players[0].has_pending_run, "Over-the-fence foul voids pending runs immediately");
    ASSERT(m->ball.location.z < ARENA_BACK_BOARD_Z, "Ball continues flying past the outfield boards");

    // Let it fly over the grass strip and splash into the lake before the 100-tick foul reset.
    int splashed = 0;
    for (int f = 0; f < 95 && !splashed; f++) {
        simulate_frames(ctx, 1);
        if (ctx->state->tick_facts.ball_splashed_lake) {
            splashed = 1;
            ASSERT_EQ(0, m->ball.visible, "Splashed ball disappears from view");
            ASSERT_EQ(0, m->ball.moving, "Splashed ball stops moving");
            float height;
            const ArenaLake* lake = &ctx->state->field_positions->arena.lake;
            ASSERT_EQ(
                1, arena_lake_surface_height(lake, m->ball.location.x, m->ball.location.z, &height),
                "Splash is in water"
            );
            ASSERT_FLOAT_EQ(height + BALL_RADIUS, m->ball.location.y, 1e-5f, "Splash is at the water surface");
        }
    }
    ASSERT_EQ(1, splashed, "Over-the-fence blast into the lake publishes TickFacts.ball_splashed_lake");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_foul_ball_splashes_only_at_visible_water(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    const ArenaGeometry* arena = &ctx->state->field_positions->arena;
    const float radius = BALL_RADIUS;

    m->ball.location = (Vector3D){140.0f, radius + 0.01f, -162.0f};
    launch_batted_ball(&m->ball, (Vector3D){0.0f, -0.1155f, 0.0f}, 0);
    m->ball.left_arena = 1;
    update_ball_status(m, arena);
    ASSERT_EQ(1, m->events.ball_bounced_ground, "dry ground beyond the right cove tip still bounces");
    ASSERT_EQ(0, m->events.ball_splashed_lake, "dry ground inside the former water rectangle does not splash");
    ASSERT_EQ(1, m->ball.visible, "dry ground does not hide the foul ball");

    m->events = (GameEvents){0};
    m->ball.location = (Vector3D){55.0f, radius + 2.31f, -166.0f};
    launch_batted_ball(&m->ball, (Vector3D){0.0f, -0.01155f, 0.0f}, 0);
    m->ball.left_arena = 1;
    update_ball_status(m, arena);
    ASSERT_EQ(1, m->ball.visible, "airborne ball above the lake stays visible");
    ASSERT_EQ(0, m->events.ball_splashed_lake, "flying over the lake is not a splash");
    m->ball.velocity.y = -0.924f;
    update_ball_status(m, arena);
    ASSERT_EQ(1, m->events.ball_splashed_lake, "descending ball splashes at the water before reaching ground");
    ASSERT_EQ(0, m->events.ball_hit_ground, "water contact does not emit a ground hit");

    m->events = (GameEvents){0};
    m->ball.location = (Vector3D){132.5f, radius, -169.5f};
    launch_batted_ball(&m->ball, (Vector3D){-0.924f, 0.0f, 0.0f}, 0);
    m->ball.left_arena = 1;
    m->ball.on_ground = 1;
    m->ball.flight_has_hit_ground = 1;
    update_ball_status(m, arena);
    ASSERT_EQ(1, m->events.ball_splashed_lake, "rolling ball splashes when it enters the cove");
    ASSERT_EQ(0, m->ball.visible, "rolling ball is hidden on contact");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/**
 * CONTRACT: A 3rd-strike unbounced batted fly ball clearing the fence burns the batter immediately
 * (EVENT_OUT + outs += 1), while a ground-bounced batted ball (läpilyönti) stays strictly inside
 * the arena perimeter even when bouncing high at the outfield boards.
 */
int test_third_strike_over_fence_burns_and_bounced_hit_stays_inside(void)
{
    // Part 1: 3rd-strike over-the-fence fly ball -> immediate OUT & batter burned.
    {
        ScenarioContext* ctx = create_scenario();
        setup_batter_at_home(ctx, 1);
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);
        ctx->state->rules->half_inning.strikes = 2;
        snapshot_pitch_start_state(ctx);

        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        m->ball.location = (Vector3D){-10.0f, 4.0f, ARENA_BACK_BOARD_Z + 0.2f};
        m->ball.previous_location = m->ball.location;
        launch_batted_ball(&m->ball, (Vector3D){0.0f, 0.05f, -0.60f}, 0);

        simulate_frames(ctx, 1);

        ASSERT_EQ(1, m->ball.left_arena, "3rd-strike fly ball clears the back board");
        ASSERT_EQ(FOUL_STATE_DETECTED, r->referee.foul_state, "3rd-strike over-fence enters FOUL_STATE_DETECTED");
        ASSERT_EQ(EVENT_OUT, ctx->state->announcement, "3rd-strike over-fence announces OUT");
        ASSERT_EQ(1, r->half_inning.outs, "3rd-strike over-fence increments outs");
        cleanup_scenario(ctx);
    }

    // Part 2: Ground-bounced batted ball (läpilyönti) hitting the back board at y=5 stays strictly inside!
    {
        ScenarioContext* ctx = create_scenario();
        setup_batter_at_home(ctx, 1);
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);

        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        r->between_pitch.has_ball_hit_ground = 1;
        m->ball.location = (Vector3D){0.0f, 5.0f, ARENA_BACK_BOARD_Z + 0.2f};
        m->ball.previous_location = m->ball.location;
        launch_batted_ball(&m->ball, (Vector3D){0.0f, 0.0f, -0.80f}, 0);
        m->ball.flight_has_hit_ground = 1; // already bounced inside the legal field!

        simulate_frames(ctx, 1);

        ASSERT_EQ(0, m->ball.left_arena, "Bounced ball never clears the arena perimeter");
        ASSERT_EQ(FOUL_STATE_NONE, r->referee.foul_state, "Bounced läpilyönti stays live play");
        ASSERT(m->ball.location.z >= ARENA_BACK_BOARD_Z, "Bounced ball stays inside back board");
        ASSERT(m->ball.velocity.z > 0.0f, "Bounced ball rebounds back into the field");
        cleanup_scenario(ctx);
    }

    // Part 2b: the same bounced ball, already dead because a foul is being walked back from, sails over the board.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        m->ball.location = (Vector3D){0.0f, 5.0f, ARENA_BACK_BOARD_Z + 0.2f};
        m->ball.previous_location = m->ball.location;
        launch_batted_ball(&m->ball, (Vector3D){0.0f, 0.0f, -0.80f}, 0);
        m->ball.flight_has_hit_ground = 1;
        m->return_play.kind = RETURN_FOUL;

        update_ball_status(m, &ctx->state->field_positions->arena);

        ASSERT_EQ(1, m->ball.left_arena, "a dead bounced foul clears the board instead of ricocheting");
        ASSERT(m->ball.velocity.z < 0.0f, "and keeps flying outward");
        cleanup_scenario(ctx);
    }

    // Part 3: Unbounced fly ball over the right wing stand kick-wall (1.05) bounces off the stepped stand tiers.
    {
        ScenarioContext* ctx = create_scenario();
        setup_batter_at_home(ctx, 1);
        move_pitcher_away(ctx);
        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);

        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        m->ball.location = (Vector3D){ARENA_RIGHT_WALL_X - 0.2f, 1.5f, -20.0f};
        m->ball.previous_location = m->ball.location;
        launch_batted_ball(&m->ball, (Vector3D){0.55f, 0.0f, 0.0f}, 0);

        int bounced_off_stand = 0;
        for (int f = 0; f < 25; f++) {
            simulate_frames(ctx, 1);
            if (f == 0) {
                ASSERT_EQ(1, m->ball.left_arena, "y=1.5 clears the 1.05 right wing kick-wall");
                ASSERT_EQ(
                    FOUL_STATE_DETECTED, r->referee.foul_state, "clearing wing kick-wall calls laiton immediately"
                );
            }
            if (m->ball.velocity.x < 0.0f) {
                bounced_off_stand = 1;
                break;
            }
        }
        ASSERT_EQ(1, bounced_off_stand, "fly ball into right wing stand rebounds off the stepped stand tier");
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

// §35: a batter on his way to first when the next one was pitched to is not sent back by that one's laiton: his place
// at the plate is taken. He is put on first, and one man stands at the plate.
int test_foul_puts_a_runner_whose_base_is_taken_on_the_next(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    move_pitcher_away(ctx);
    place_runner_at_base(ctx, 0, BASE_SECOND, 0.0f);
    place_runner_at_base(ctx, 1, BASE_HOME, 0.6f);
    setup_batter_at_home(ctx, 2);
    initialize_referee_from_physical_state(ctx);
    r->referee.batting_players[1].current_safety_base = BASE_NONE;
    snapshot_pitch_start_state(ctx);

    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    m->ball.location = (Vector3D){200.0f, 0.0f, 200.0f};
    m->events.ball_hit_ground = 1;
    simulate_frames(ctx, 1);
    ASSERT_EQ(FOUL_STATE_DETECTED, (int)r->referee.foul_state, "setup: the hit is illegal");
    intent_push(&ctx->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    simulate_frames(ctx, 1);

    ASSERT_EQ(BASE_SECOND, (int)m->players[0].batting.presence.base_id, "the runner on second is where he was");
    ASSERT_EQ(BASE_FIRST, (int)m->players[1].batting.presence.base_id, "the one on his way has got to first");
    ASSERT_EQ(PLAYER_STATE_ON_BASE, (int)m->players[1].batting.presence.state, "and stands there");
    ASSERT_EQ(PLAYER_STATE_AT_BAT, (int)m->players[2].batting.presence.state, "the batter bats again");
    ASSERT_EQ(1, state_validator_check(ctx->state), "one man to a base");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}
