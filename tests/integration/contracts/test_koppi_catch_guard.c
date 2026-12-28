#include <math.h>
#include "vector_math.h"
#include "all_contracts.h"
#include "actions/batting_system.h"
#include "actions_pure/swing_geometry.h"
#include "ball_catch.h"
#include "ball_flight.h"
#include "field.h"
#include "fielder_behaviours.h"
#include "intent_channel.h"
#include "intents.h"
#include "scenario_builder.h"
#include "simulate.h"
#include "state_validator.h"
#include "test_helpers.h"
#include "world.h"

// Step the play frame by frame and count the frames on which the referee confirmed a koppi: its whistle.
static int frames_whistling_koppi(ScenarioContext* ctx, int frames)
{
    int whistled = 0;
    for (int f = 0; f < frames; f++) {
        simulate_frames(ctx, 1);
        whistled += ctx->state->tick_facts.verdicts.catch_confirmed ? 1 : 0;
    }
    return whistled;
}

// 1. Bat contact clears the pitcher's released_by and arms the physical catch-reaction delay.
int test_batted_ball_clears_released_by_and_arms_the_reaction(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    int pitcher = m->fielding_posts.baseman[BASE_HOME];

    setup_batter_at_home(ctx, 0);
    m->players[0].attributes.power = 3;
    prepare_batter(ctx->state->match);
    initialize_referee_from_physical_state(ctx);

    // Give the pitcher the ball at home and deliver a real pitch via intents.
    give_ball_to_pitcher(ctx);
    m->players[pitcher].fielding.near_home = 1;
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {0.5f}});
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_AIM, .as.pitch_aim = {0.0f}});

    // Advance until pitch is released, then declare a level swing.
    int released = 0;
    for (int f = 0; f < 200; f++) {
        simulate_frames(ctx, 1);
        if (m->ball.pitch_in_flight) {
            released = 1;
            break;
        }
    }
    ASSERT_EQ(1, released, "setup: pitch must release into flight");
    ASSERT_EQ(pitcher, m->ball.released_by, "setup: pitched ball names the lukkari as released_by");

    intent_push(&ctx->state->channels.batting, (IntentMessage){.kind = INTENT_SWING_POWER, .as.swing_power = {0.75f}});
    intent_push(
        &ctx->state->channels.batting,
        (IntentMessage){.kind = INTENT_SWING_VERTICAL, .as.swing_vertical = {SWING_VERTICAL_FOCAL}}
    );

    int hit = 0;
    for (int f = 0; f < 200; f++) {
        simulate_frames(ctx, 1);
        if (ctx->state->rules->between_pitch.bat_outcome == BAT_OUTCOME_HIT) {
            hit = 1;
            break;
        }
    }
    ASSERT_EQ(1, hit, "setup: batter must make contact");
    ASSERT_EQ(-1, m->ball.released_by, "bat contact must clear released_by so pitcher self-catch guard does not leak");
    ASSERT_EQ(0, m->ball.pitch_in_flight, "bat contact ends pitch_in_flight");
    ASSERT_EQ(BASE_NONE, m->ball.thrown_to, "batted ball is not a throw");
    // The contact tick's own SIMULATE already decremented reaction_ticks once.
    ASSERT_EQ(
        FIELDERS_REACTION_TICKS - 1, m->ball.reaction_ticks,
        "bat contact arms reaction_ticks (decremented once on the contact tick)"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 2. Physical catch-reaction delay blocks immediate off-the-bat clips on every frame of the delay,
//    then opens for BOTH the lukkari (kotipesäkoppi) and close infielders (< 15 units from the lukkari).
int test_reaction_blocks_immediate_clip_then_allows_lukkari_and_close_infield_catch(void)
{
    // Part A: Lukkari inside reach of a newly batted ball cannot catch during the delay, then catches at tick N.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        int pitcher = m->fielding_posts.baseman[BASE_HOME];

        // Move every other fielder far away so only the lukkari can catch.
        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            if (!player_is_fielding(m, i) || i == pitcher) continue;
            m->players[i].body.location = (Vector3D){40.0f, BALL_HEIGHT_WITH_PLAYER, -70.0f};
            m->players[i].body.home_location = m->players[i].body.location;
            m->players[i].fielding.near_home = 1;
        }
        m->players[pitcher].body.location = (Vector3D){2.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f};
        m->players[pitcher].body.home_location = m->players[pitcher].body.location;
        m->players[pitcher].fielding.near_home = 1;

        // Hang a freshly batted ball right inside the lukkari's catch sphere with the full reaction delay.
        m->ball.location = (Vector3D){2.0f, 1.0f, 0.0f};
        m->ball.previous_location = m->ball.location;
        launch_batted_ball(&m->ball, (Vector3D){0.0f, 0.0f, 0.0f}, FIELDERS_REACTION_TICKS);
        m->ball.moving = 0; // keep stationary in air to isolate the delay clock
        m->chase_replan = CHASE_REPLAN_NONE;

        for (int t = 0; t < FIELDERS_REACTION_TICKS; t++) {
            simulate(m, ctx->state->field_positions);
            ASSERT_EQ(-1, m->ball.holder, "lukkari must not catch during reaction_ticks");
            ASSERT_EQ(0, m->events.catch_made, "no catch event during reaction_ticks");
        }
        ASSERT_EQ(0, m->ball.reaction_ticks, "delay must expire after FIELDERS_REACTION_TICKS ticks");

        simulate(m, ctx->state->field_positions);
        ASSERT_EQ(pitcher, m->ball.holder, "lukkari catches the batted ball as soon as reaction_ticks expires");
        ASSERT_EQ(1, m->events.catch_made, "catch_made event raised on lukkari's kotipesäkoppi");

        cleanup_scenario(ctx);
    }

    // Part B: A close infielder within 15 units of the lukkari can catch a batted fly ball cleanly.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        int pitcher = m->fielding_posts.baseman[BASE_HOME];
        int infielder = m->fielding_posts.cover[BASE_HOME]; // bottom_right_catcher

        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            if (!player_is_fielding(m, i)) continue;
            m->players[i].body.location = (Vector3D){40.0f, BALL_HEIGHT_WITH_PLAYER, -70.0f};
            m->players[i].body.home_location = m->players[i].body.location;
            m->players[i].fielding.near_home = 1;
        }
        m->players[pitcher].body.location = (Vector3D){1.5f, BALL_HEIGHT_WITH_PLAYER, 0.0f};
        m->players[pitcher].body.home_location = m->players[pitcher].body.location;
        // 8 units from pitcher — strictly inside PLAYER_TOO_CLOSE_TO_CATCH_LIMIT (15.0f).
        m->players[infielder].body.location = (Vector3D){1.5f, BALL_HEIGHT_WITH_PLAYER, -8.0f};
        m->players[infielder].body.home_location = m->players[infielder].body.location;

        m->ball.location = (Vector3D){1.5f, 1.0f, -8.0f};
        m->ball.previous_location = m->ball.location;
        launch_batted_ball(&m->ball, (Vector3D){0.0f, 0.0f, 0.0f}, 0);
        m->ball.moving = 0;
        m->chase_replan = CHASE_REPLAN_NONE;

        simulate(m, ctx->state->field_positions);
        ASSERT_EQ(infielder, m->ball.holder, "close infielder (<15u from lukkari) must catch batted fly ball");
        ASSERT_EQ(1, m->events.catch_made, "close infielder catch raises catch_made");

        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

// 3. §25(4): during pitch_in_flight the lukkari stays at their evaded spot even when uncontrolled,
//    and cover[0] (bottom_right_catcher) stays at his post instead of marching toward home plate;
//    once the lukkari genuinely leaves HOME_RADIUS after the pitch, cover[0] activates.
int test_lukkari_stays_evaded_and_cover0_stays_put_during_pitch_in_flight(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    int pitcher = m->fielding_posts.baseman[BASE_HOME];
    int cover0 = m->fielding_posts.cover[BASE_HOME];

    setup_batter_at_home(ctx, 0);
    prepare_batter(m);
    initialize_referee_from_physical_state(ctx);
    give_ball_to_pitcher(ctx);
    m->players[pitcher].fielding.near_home = 1;

    Vector3D cover0_home = m->players[cover0].body.home_location;

    // Throw a high pitch so pitch_in_flight lasts > 100 frames.
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {0.8f}});
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_AIM, .as.pitch_aim = {0.0f}});

    int released = 0;
    for (int f = 0; f < 200; f++) {
        simulate_frames(ctx, 1);
        if (m->ball.pitch_in_flight) {
            released = 1;
            break;
        }
    }
    ASSERT_EQ(1, released, "setup: pitch must release");

    // Let the lukkari finish walking to the evaded spot (~35 frames).
    for (int f = 0; f < 40; f++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, m->ball.pitch_in_flight, "setup: pitch still in flight while lukkari evades");
    }
    ASSERT_EQ(0, m->players[pitcher].motion.moving, "lukkari should have arrived at evaded spot");
    float evaded_x = m->players[pitcher].body.location.x;
    ASSERT(evaded_x > m->players[pitcher].body.home_location.x + 1.5f, "lukkari stepped aside from the plate");

    // Drop control off the lukkari so move_idling_players_to_home_location is the only guard tested.
    m->catching.controlled_fielder = -1;

    for (int f = 0; f < 30 && m->ball.pitch_in_flight; f++) {
        simulate_frames(ctx, 1);
        ASSERT_FLOAT_EQ(
            evaded_x, m->players[pitcher].body.location.x, 1e-4f,
            "lukkari must remain at evaded spot throughout pitch_in_flight (§25(4))"
        );
        ASSERT_EQ(
            REPLACEMENT_IDLE, m->players[cover0].fielding.replacement,
            "cover[0] must not be pulled off his post during pitch_in_flight"
        );
        ASSERT_FLOAT_EQ(
            cover0_home.x, m->players[cover0].body.location.x, 1e-4f, "cover[0] stays at his formation post x"
        );
        ASSERT_FLOAT_EQ(
            cover0_home.z, m->players[cover0].body.location.z, 1e-4f, "cover[0] stays at his formation post z"
        );
    }

    // Now end pitch_in_flight and verify:
    // (a) evaded spot inside HOME_RADIUS still does not pull cover[0];
    // (b) genuinely leaving HOME_RADIUS DOES pull cover[0].
    m->ball.pitch_in_flight = 0;
    basemen_replacements(m);
    ASSERT_EQ(
        REPLACEMENT_IDLE, m->players[cover0].fielding.replacement,
        "lukkari stepping aside inside HOME_RADIUS must not pull cover[0]"
    );

    m->players[pitcher].body.location.z = -HOME_RADIUS - 3.0f;
    m->players[pitcher].fielding.near_home = 0;
    basemen_replacements(m);
    ASSERT_EQ(
        REPLACEMENT_ACTIVE, m->players[cover0].fielding.replacement,
        "cover[0] activates when lukkari genuinely leaves HOME_RADIUS"
    );
    ASSERT_EQ(BASE_HOME, m->players[cover0].fielding.replacement_base, "cover[0] targets BASE_HOME");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// 4. §30 / §36: a bounced throw NEVER sets hit_ground_to_unwound or cancels a clean koppi;
//    a deliberate tactical drop initiated within 0.5 s (25 ticks) DOES cancel wounding even though
//    the dropped ball takes ~36 ticks to fall to the ground; waiting past 0.5 s confirms the koppi.
int test_bounced_throw_never_unwounds_koppi_while_tactical_drop_within_half_second_does(void)
{
    // Part A: Catch koppi -> throw ball immediately -> throw bounces before 0.5 s -> koppi STILL confirms!
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        place_runner_at_base(ctx, 0, BASE_FIRST, 0.4f);
        m->players[0].batting.presence.state = PLAYER_STATE_RUNNING;
        setup_batter_at_home(ctx, 1);
        move_pitcher_away(ctx);

        int fielder = 16;
        Vector3D outfield = {0.0f, BALL_HEIGHT_WITH_PLAYER, -55.0f};
        m->players[fielder].body.location = outfield;
        m->players[fielder].body.home_location = outfield;

        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);

        // Start koppi evaluation on catch.
        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        m->ball.holder = fielder;
        m->ball.location = outfield;
        m->events.catch_made = 1;
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, r->referee.wounding_evaluation_active, "setup: koppi evaluation started");
        ASSERT_EQ(PLAYER_STATUS_WOUND_MARKED, (int)r->referee.batting_players[0].status, "runner WOUND_MARKED");

        // Fielder launches a low throw that bounces on the ground quickly (within ~15 ticks).
        m->ball.location = outfield;
        launch_thrown_ball(&m->ball, (Vector3D){0.0f, -0.05f, 0.1f}, fielder, BASE_SECOND);
        ASSERT_EQ(0, m->ball.dropped_in_flight, "thrown ball must have dropped_in_flight == 0");

        int bounced = 0;
        int koppi_whistles = 0;
        for (int f = 0; f < 30; f++) {
            simulate_frames(ctx, 1);
            koppi_whistles += ctx->state->tick_facts.verdicts.catch_confirmed ? 1 : 0;
            if (m->ball.flight_has_hit_ground == 1) {
                bounced = 1;
                ASSERT_EQ(0, m->ball.hit_ground_to_unwound, "§30: bounced throw must NOT set hit_ground_to_unwound");
            }
        }
        ASSERT_EQ(1, bounced, "setup: low throw must bounce on the ground during evaluation");
        ASSERT_EQ(
            1, r->referee.wounding_evaluation_finished, "§30: clean koppi confirms at 0.5 s despite bounced throw"
        );
        ASSERT_EQ(1, koppi_whistles, "§48: the koppi that stands is whistled, once");
        ASSERT(
            r->referee.batting_players[0].status >= PLAYER_STATUS_WOUND_PENDING,
            "runner remains wounded (never un-wounded by a bounced throw)"
        );

        cleanup_scenario(ctx);
    }

    // Part B: Catch koppi -> drop at tick 20 (inside 0.5 s) -> dropped ball falls ~36 ticks -> cancels koppi!
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        place_runner_at_base(ctx, 0, BASE_FIRST, 0.4f);
        m->players[0].batting.presence.state = PLAYER_STATE_RUNNING;
        setup_batter_at_home(ctx, 1);
        move_pitcher_away(ctx);

        int fielder = 16;
        Vector3D outfield = {0.0f, BALL_HEIGHT_WITH_PLAYER, -55.0f};
        m->players[fielder].body.location = outfield;
        m->players[fielder].body.home_location = outfield;

        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);

        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        m->ball.holder = fielder;
        m->ball.location = outfield;
        m->catching.controlled_fielder = fielder;
        m->events.catch_made = 1;
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, r->referee.wounding_evaluation_active, "setup: evaluation active");

        // Wait 19 frames (tick 20 < 25 = 0.5 s window), then declare INTENT_DROP_BALL.
        int koppi_whistles = frames_whistling_koppi(ctx, 19);
        ASSERT_EQ(1, r->referee.wounding_evaluation_active, "evaluation still open at tick 20 (< 0.5 s)");
        intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_DROP_BALL});
        koppi_whistles += frames_whistling_koppi(ctx, 1);
        ASSERT_EQ(-1, m->ball.holder, "drop released the ball");
        ASSERT_EQ(1, m->ball.dropped_in_flight, "dropped ball sets dropped_in_flight == 1");

        // Let the dropped ball fall ~36 ticks to the ground; drop fall margin keeps evaluation alive until impact.
        int unwound = 0;
        for (int f = 0; f < 50; f++) {
            koppi_whistles += frames_whistling_koppi(ctx, 1);
            if (r->referee.wounding_evaluation_active == 0 && r->referee.wounding_evaluation_finished == 0) {
                unwound = 1;
                break;
            }
        }
        ASSERT_EQ(1, unwound, "§30: tactical drop initiated within 0.5 s must cancel koppi when it hits ground");
        koppi_whistles += frames_whistling_koppi(ctx, 50);
        ASSERT_EQ(0, koppi_whistles, "§48: a catch dropped in time is no koppi, and is never whistled as one");
        ASSERT_EQ(
            PLAYER_STATUS_ACTIVE, (int)r->referee.batting_players[0].status,
            "runner returns to ACTIVE after legal tactical drop"
        );

        cleanup_scenario(ctx);
    }

    // Part C: Holding past 0.5 s (26 ticks) confirms the koppi — too late to tactically drop.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;

        place_runner_at_base(ctx, 0, BASE_FIRST, 0.4f);
        m->players[0].batting.presence.state = PLAYER_STATE_RUNNING;
        setup_batter_at_home(ctx, 1);
        move_pitcher_away(ctx);

        int fielder = 16;
        Vector3D outfield = {0.0f, BALL_HEIGHT_WITH_PLAYER, -55.0f};
        m->players[fielder].body.location = outfield;
        m->players[fielder].body.home_location = outfield;

        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);

        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        m->ball.holder = fielder;
        m->ball.location = outfield;
        m->catching.controlled_fielder = fielder;
        m->events.catch_made = 1;
        simulate_frames(ctx, 1);

        // Hold for 25 more ticks (total 26 > 25 = 0.5 s): koppi must already be confirmed!
        const int koppi_whistles = frames_whistling_koppi(ctx, 25);
        ASSERT_EQ(1, koppi_whistles, "§48: the koppi is whistled on the tick it stands, once");
        ASSERT_EQ(0, r->referee.wounding_evaluation_active, "§30: 0.5 s window closed");
        ASSERT_EQ(1, r->referee.wounding_evaluation_finished, "§30: koppi confirmed at 0.5 s");
        ASSERT(
            r->referee.batting_players[0].status >= PLAYER_STATUS_WOUND_PENDING,
            "runner is already wounded/pending after 0.5 s"
        );

        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

// §48: the referee whistles every koppi, not only one that wounds somebody. With nobody off his base the catch
// wounds nobody, so the screen announces nothing; the koppi stands all the same, and is whistled once, as it stands.
int test_a_koppi_that_wounds_nobody_is_still_whistled(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    setup_batter_at_home(ctx, 0);
    move_pitcher_away(ctx);
    int fielder = 16;
    Vector3D outfield = {0.0f, BALL_HEIGHT_WITH_PLAYER, -55.0f};
    m->players[fielder].body.location = outfield;
    m->players[fielder].body.home_location = outfield;
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);

    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    m->ball.holder = fielder;
    m->ball.location = outfield;
    m->events.catch_made = 1;
    int koppi_whistles = 0;
    int wounded_announced = 0;
    for (int f = 0; f < 60; f++) {
        simulate_frames(ctx, 1);
        koppi_whistles += ctx->state->tick_facts.verdicts.catch_confirmed ? 1 : 0;
        wounded_announced += (ctx->state->announcement == EVENT_WOUNDED) ? 1 : 0;
    }
    ASSERT_EQ(1, r->referee.wounding_evaluation_finished, "setup: the koppi stands");
    ASSERT_EQ(0, wounded_announced, "setup: nobody was wounded, so the screen announced nothing");
    ASSERT_EQ(1, koppi_whistles, "§48: the koppi is whistled all the same, once");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// §20 / §30: Leading runner A on 1st + arriving batter B both WOUND_MARKED during catch evaluation,
// followed by a legal tactical drop, must cleanly unwind shared safety and displace A per §20(1)
// without triggering a state_validator Invariant 1b failure.
int test_tactical_drop_unwound_resolves_two_wound_marked_runners_cleanly(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    // Runner 0 starts safe ON_BASE at 1st (holding BASE_FIRST safety); Batter 1 starts at home.
    place_runner_at_base(ctx, 0, BASE_FIRST, 0.0f);
    setup_batter_at_home(ctx, 1);
    move_pitcher_away(ctx);

    int fielder = 16;
    Vector3D outfield = {0.0f, BALL_HEIGHT_WITH_PLAYER, -55.0f};
    m->players[fielder].body.location = outfield;
    m->players[fielder].body.home_location = outfield;
    m->players[fielder].fielding.near_home = 0;

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    ASSERT_EQ(BASE_FIRST, (int)r->referee.batting_players[0].current_safety_base, "runner 0 starts safe on 1st");

    // Runner 0 leads off 1st (keeping BASE_FIRST safety) while Batter 1 runs toward 1st on a fly ball.
    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    m->players[0].batting.presence.state = PLAYER_STATE_LEADING;
    m->players[1].batting.presence.base_id = BASE_FIRST;
    m->players[1].batting.presence.state = PLAYER_STATE_RUNNING;
    m->ball.holder = fielder;
    m->ball.location = outfield;
    m->catching.controlled_fielder = fielder;
    m->events.catch_made = 1;
    simulate_frames(ctx, 1);

    ASSERT_EQ(1, r->referee.wounding_evaluation_active, "koppi evaluation active");
    ASSERT_EQ(PLAYER_STATUS_WOUND_MARKED, (int)r->referee.batting_players[0].status, "leading runner 0 WOUND_MARKED");
    ASSERT_EQ(PLAYER_STATUS_WOUND_MARKED, (int)r->referee.batting_players[1].status, "running batter 1 WOUND_MARKED");
    ASSERT_EQ(BASE_FIRST, (int)r->referee.batting_players[0].current_safety_base, "runner 0 still holds BASE_FIRST");

    // Batter 1 arrives ON_BASE at BASE_FIRST during the evaluation window while Runner 0 stays LEADING.
    m->players[1].batting.presence.state = PLAYER_STATE_ON_BASE;
    m->players[1].body.location = ctx->state->field_positions->first_base_run;
    simulate_frames(ctx, 1);
    ASSERT_EQ(
        BASE_FIRST, (int)r->referee.batting_players[0].current_safety_base,
        "runner 0 still holds BASE_FIRST while catch is under evaluation"
    );
    ASSERT_EQ(
        BASE_FIRST, (int)r->referee.batting_players[1].current_safety_base,
        "arriving batter 1 temporarily shares BASE_FIRST during wounding evaluation"
    );

    // Fielder drops the ball within the 0.5 s window -> hits ground -> unwounds both runners cleanly.
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_DROP_BALL});
    state_validator_set_active(1);
    int unwound = 0;
    for (int f = 0; f < 60; f++) {
        simulate_frames(ctx, 1);
        ASSERT_EQ(
            1, state_validator_check(ctx->state), "state_validator must stay green through tactical drop unwound"
        );
        if (r->referee.wounding_evaluation_active == 0) {
            unwound = 1;
            break;
        }
    }
    state_validator_set_active(0);
    ASSERT_EQ(1, unwound, "tactical drop unwound evaluation");
    ASSERT_EQ(PLAYER_STATUS_ACTIVE, (int)r->referee.batting_players[0].status, "runner 0 returns to ACTIVE");
    ASSERT_EQ(PLAYER_STATUS_ACTIVE, (int)r->referee.batting_players[1].status, "batter 1 returns to ACTIVE");
    ASSERT_EQ(
        BASE_FIRST, (int)r->referee.batting_players[1].current_safety_base,
        "§20(1): arriving batter 1 holds BASE_FIRST safety"
    );
    ASSERT(
        r->referee.batting_players[0].current_safety_base != BASE_FIRST,
        "§20(1): prior occupant runner 0 is cleanly displaced from BASE_FIRST"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Everybody reads a hit for the same moment, and then everybody who goes after it runs: the chase is planned at a
// run, so a fielder who walked would head for a place he cannot reach in time.
int test_fielders_read_a_hit_and_then_run_after_it(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    initialize_referee_from_physical_state(ctx);
    simulate_frames(ctx, 1);
    Vector3D stood[TOTAL_PLAYERS];
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        stood[i] = m->players[i].body.location;
    }
    m->ball.holder = -1;
    m->ball.location = (Vector3D){0.0f, 1.0f, -2.0f};
    launch_batted_ball(&m->ball, (Vector3D){0.05f, 0.25f, -0.55f}, FIELDERS_REACTION_TICKS);

    for (int tick = 0; tick < FIELDERS_REACTION_TICKS - 1; tick++) {
        simulate(m, ctx->state->field_positions);
    }
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        if (!player_is_fielding(m, i)) continue;
        ASSERT(vec3_distance_xz(&stood[i], &m->players[i].body.location) < 0.01f, "nobody sets off before reading it");
    }

    int chasers = 0;
    for (int tick = 0; tick < 40; tick++) {
        simulate(m, ctx->state->field_positions);
    }
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        const PlayerInfo* player = &m->players[i];
        if (!player_is_fielding(m, i) || i == m->catching.controlled_fielder) continue;
        if (player->fielding.busy_catching == 0 || player->motion.moving == 0) continue;
        const float speed = hypotf(player->body.velocity.x, player->body.velocity.z);
        ASSERT(speed > 1.5f * WALK_SPEED, "whoever goes after the ball runs");
        chasers++;
    }
    ASSERT(chasers > 0, "somebody besides the controlled fielder goes after it");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
