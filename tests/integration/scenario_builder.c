#include "game_reset.h"
#include "rules_pure/player_utils.h"
#include <stdio.h>
#include <math.h>
#include "ball_physics.h"
#include "field.h"
#include "rules_state.h"
#include "world.h"
#include "scenario_builder.h"
#include "fixtures.h"
#include "game_setup.h"
#include "game_consolidation.h"
#include "engine_tick.h"
#include "simulate.h"
#include "ball_flight.h"
#include "frame_events.h"
#include "runner_paths.h"
#include "player_motion.h"
#include "referee.h"
#include "intent_channel.h"
#include "action_invocations.h"
#include "test_helpers.h"
#include <stdlib.h>
#include <string.h>

ScenarioContext* create_scenario(void)
{
    ScenarioContext* ctx = malloc(sizeof(ScenarioContext));
    memset(ctx, 0, sizeof(ScenarioContext));

    // Create basic state
    ctx->state = setup_test_state();

    // Initialize game setup (scoreboard, teams, batting order)
    ctx->seed = 0;
    GameSetup setup = {0};
    setup.launch_type = GAME_LAUNCH_NEW;
    setup.game_mode = GAME_MODE_NORMAL;
    setup.teams[0].club = 0;
    setup.teams[1].club = 1;
    setup.teams[0].control = 0;
    setup.teams[1].control = 2;
    setup.half_innings_in_period = 4;
    setup.plays_first = 0;
    // The batting order is not decoration: it is what gives players their jersey numbers and their
    // JOKER_REGULAR / JOKER_AVAILABLE status (game_setup.c → initialize_inning_permanent_player_information),
    // and §12's side change is defined on it. Left zeroed — as it was until 2026-08-23 — every slot named
    // player 0, so nine "regulars" and three "jokers" were all the same person and no scenario test could
    // say anything true about the order. The sim and the fixture factories have always used this identity
    // order; the scenario tier now matches them.
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        setup.teams[0].batting_order[i] = i;
        setup.teams[1].batting_order[i] = i;
    }

    initialize_game_from_menu(ctx->state, &setup, &ctx->seed);

    // In tests, we don't have a game loop that responds to change_screen=1,
    // so manually call reset_for_new_half_inning to initialize physical+flow+team,
    // then referee_reset_for_new_inning to clear all referee state (from-menu init).
    reset_for_new_half_inning(
        ctx->state->match, ctx->state->field_positions, ctx->state->match_rosters, ctx->state->rules
    );
    referee_reset_for_new_inning(
        &ctx->state->rules->referee, &ctx->state->rules->half_inning, &ctx->state->rules->between_pitch
    );

    // The ball boy's toss is still in the air, which a scenario that puts the ball somewhere else has no use for.
    ctx->state->match->ball.thrown_to = BASE_NONE;

    ctx->currentFrame = 0;

    return ctx;
}

static int current_phase_start(const Scoreboard* scoreboard)
{
    if (scoreboard->period >= 4) return scoreboard->inning - scoreboard->inning % 2;
    return scoreboard->period * scoreboard->half_innings_in_period;
}

void scenario_set_phase_score(ScenarioContext* ctx, int runs0, int runs1)
{
    GameRulesState* rules = ctx->state->rules;
    test_record_score(&rules->record, &rules->scoreboard, current_phase_start(&rules->scoreboard), runs0, runs1);
}

int scenario_phase_runs(const ScenarioContext* ctx, int side)
{
    const GameRulesState* rules = ctx->state->rules;
    return game_record_current_runs(&rules->record, &rules->scoreboard, side);
}

void initialize_referee_from_physical_state(ScenarioContext* ctx)
{
    // Initialize referee by scanning the physical world
    // This replaces the old gameInitialized event pattern
    initialize_referee(ctx->state->match, &ctx->state->rules->scoreboard, &ctx->state->rules->referee);
}

void snapshot_pitch_start_state(ScenarioContext* ctx)
{
    // Emit the pitch_released event
    ctx->state->match->events.pitch_released = 1;

    // Simulate ONE frame so referee snapshots base_at_pitch_start
    simulate_frames(ctx, 1);

    // Event should now be cleared
}

void place_runner_at_base(ScenarioContext* ctx, int playerIndex, BaseID base, float progressToNext)
{
    if (!ctx || !ctx->state || playerIndex < 0 || playerIndex >= PLAYERS_IN_TEAM + JOKER_COUNT) {
        return;
    }

    MatchSession* game = ctx->state->match;
    FieldPositions* field = ctx->state->field_positions;

    // Determine physical start and end positions
    Vector3D startPos, endPos;

    switch (base) {
    case BASE_HOME:
        startPos = field->pitch_plate;
        startPos.z = 1.0f; // Slightly in front of plate
        endPos = field->first_base;
        break;
    case BASE_FIRST:
        startPos = field->first_base;
        endPos = field->second_base;
        break;
    case BASE_SECOND:
        startPos = field->second_base;
        endPos = field->third_base;
        break;
    case BASE_THIRD:
        startPos = field->third_base;
        endPos = field->pitch_plate;
        endPos.z = 1.0f; // Home scoring position
        break;
    default:
        return;
    }

    // Interpolate physical position
    Vector3D position;
    position.x = startPos.x + (endPos.x - startPos.x) * progressToNext;
    position.y = 0.0f;
    position.z = startPos.z + (endPos.z - startPos.z) * progressToNext;

    // ONLY set PHYSICAL state - let referee handle legal state
    game->players[playerIndex].body.location = position;
    game->players[playerIndex].body.previous_location = position;
    game->players[playerIndex].body.home_location = startPos;

    // Set logical state
    if (progressToNext < 0.1f) {
        // At the base
        game->players[playerIndex].batting.presence.base_id = base;
        game->players[playerIndex].batting.presence.state = PLAYER_STATE_ON_BASE;
    } else {
        // Between bases - running
        game->players[playerIndex].batting.presence.base_id = base; // Still logically at source base
        game->players[playerIndex].batting.presence.state = PLAYER_STATE_RUNNING;
    }

    // Set runtime state
    game->players[playerIndex].path.arrived_at_base = (progressToNext < 0.1f) ? 1 : 0;
    game->players[playerIndex].path.going_forward = 1;

    // DO NOT touch referee state - let referee infer it from events
}

int scenario_joker(ScenarioContext* ctx, int k)
{
    int jokers[JOKER_COUNT];
    batting_team_jokers(&ctx->state->rules->scoreboard, jokers);
    return jokers[k];
}

void exhaust_jokers(ScenarioContext* ctx)
{
    if (!ctx || !ctx->state) return;

    MatchSession* game = ctx->state->match;
    for (int i = 0; i < JOKER_COUNT; i++) {
        game->players[scenario_joker(ctx, i)].batting.joker = JOKER_USED;
    }
    ctx->state->rules->half_inning.jokers_left = 0;
}

void move_pitcher_away(ScenarioContext* ctx)
{
    if (!ctx || !ctx->state) return;

    // Move pitcher (Lukkari, player index 12) to the far back-left corner inside the arena
    // so they don't catch fly balls or interfere with runners while staying inside ArenaGeometry.
    Vector3D away = {ARENA_LEFT_WALL_X + 3.0f, 0.0f, ARENA_BACK_BOARD_Z + 3.0f};
    ctx->state->match->players[12].body.location = away;
}

void hold_fielders_still(ScenarioContext* ctx, int ticks)
{
    MatchSession* match = ctx->state->match;
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        if (!player_is_fielding(match, i)) continue;
        stop_movement(match->players, i);
        match->players[i].fielding.throw_recovery_ticks = ticks;
    }
}

void give_ball_to_pitcher(ScenarioContext* ctx)
{
    if (!ctx || !ctx->state) return;

    MatchSession* game = ctx->state->match;
    int pitcherIdx = 12; // Lukkari stands at home plate in pesäpallo

    // Ensure pitcher is at their home location (near home plate)
    game->players[pitcherIdx].body.location = game->players[pitcherIdx].body.home_location;

    // Give them the ball and snap ball position to match (at carried height)
    game->ball.holder = pitcherIdx;
    game->ball.location = game->players[pitcherIdx].body.location;
    game->ball.location.y = BALL_HEIGHT_WITH_PLAYER;
    game->ball.previous_location = game->ball.location;
    game->ball.moving = 0;
    game->ball.on_ground = 1;
    game->ball.velocity = (Vector3D){0.0f, 0.0f, 0.0f};
}

void setup_pitcher_ready(ScenarioContext* ctx)
{
    if (!ctx || !ctx->state) return;

    MatchSession* game = ctx->state->match;
    const int pitcherIdx = 12; // Lukkari, the home catcher

    give_ball_to_pitcher(ctx); // ball in hand at the plate
    game->fielding_posts.baseman[0] = pitcherIdx; // the pitcher is the home catcher
    game->at_bat.cycle = BATTING_CYCLE_AWAITING_PITCH; // a batter is in, standing ready
}

void place_ball_over_location(ScenarioContext* ctx, Vector3D targetLocation)
{
    if (!ctx || !ctx->state) return;

    MatchSession* game = ctx->state->match;

    // Place ball in the air above the target location
    // It will naturally fall and hit the ground at/near targetLocation
    Vector3D startLocation = targetLocation;
    startLocation.y = 5.0f; // 5 meters above target

    game->ball.location = startLocation;
    game->ball.previous_location = startLocation;
    game->ball.visible = 1;
    game->ball.moving = 1;
    game->ball.on_ground = 0;
    game->ball.flight_has_hit_ground = 0;

    // Give it a small downward velocity to start falling
    game->ball.velocity.x = 0.0f;
    game->ball.velocity.y = -0.1f; // Small initial downward velocity
    game->ball.velocity.z = 0.0f;

    game->ball.holder = -1; // No one has it
    // DO NOT set batHit here - that should be done via actual bat swing simulation
}

void trigger_player_run_to_next_base(ScenarioContext* ctx, int playerIndex, BaseID fromBase)
{
    if (!ctx || !ctx->state) return;

    // Call the game's base-running machinery
    run_to_next_base(ctx->state->match, ctx->state->field_positions, playerIndex, fromBase);
}

void trigger_player_run_to_previous_base(ScenarioContext* ctx, int playerIndex, BaseID toBase)
{
    if (!ctx || !ctx->state) return;

    // Call the game's base-running machinery
    // Note: run_to_previous_base treats 'toBase' as the base we are retreating TO (e.g. retreating TO Base 2 from Base
    // 3). But the game logic's `run_to_previous_base` actually takes `BaseID base` as the "current base" or "base we
    // are retreating FROM"? Let's check runner_paths.c: void run_to_previous_base(MatchSession* match, FieldPositions*
    // field_positions, int index, BaseID base) if(base == BASE_HOME) ... target = ready pos if(base == BASE_FIRST) ...
    // target = first_base_run So `base` is the destination base.

    run_to_previous_base(ctx->state->match, ctx->state->field_positions, playerIndex, toBase);
}

void setup_batter_at_home(ScenarioContext* ctx, int playerIndex)
{
    if (!ctx || !ctx->state) return;

    MatchSession* game = ctx->state->match;

    // Physical state: at home plate
    game->players[playerIndex].body.location = ctx->state->field_positions->pitch_plate;
    game->players[playerIndex].body.location.z += 1.0f; // Slightly in front
    game->players[playerIndex].body.home_location = game->players[playerIndex].body.location;

    // Logical state: ready to bat/run
    game->players[playerIndex].batting.presence.base_id = BASE_HOME;
    game->players[playerIndex].batting.presence.state = PLAYER_STATE_AT_BAT;

    // Referee state is NOT set here - let initialize_referee_from_physical_state() handle it

    // Runtime state
    game->players[playerIndex].path.going_forward = 0;
    game->players[playerIndex].path.waypoint = 0;
}

int simulate_frames(ScenarioContext* ctx, int maxFrames)
{
    if (!ctx || !ctx->state) return 0;

    // Safety cap: prevent infinite loops
    if (maxFrames > 10000) {
        printf("WARNING: simulate_frames capped at 10000 frames (requested %d)\n", maxFrames);
        maxFrames = 10000;
    }

    // Scenarios can start directly in a later phase, without the menu's field-entry recipe.
    GameRulesState* rules = ctx->state->rules;
    Scoreboard start = rules->scoreboard;
    start.inning = current_phase_start(&start);
    if (ctx->state->screen == SCREEN_GAME) game_record_open_phase(&rules->record, &start);

    for (int i = 0; i < maxFrames; i++) {
        // action_invocations() is intentionally omitted here: in this tier the TEST is the producer.
        // It declares intent straight onto the channel (intent_push), and engine_tick() runs the exact
        // production INGEST -> ACTUALIZE -> SIMULATE -> ADJUDICATE -> ENFORCE -> SETTLE -> CLEAR stages.
        TickOutputs outputs;
        engine_tick(
            ctx->state->match, ctx->state->rules, ctx->state->field_positions, ctx->state->match_rosters,
            &ctx->state->channels, ctx->state->game_conclusion, &outputs
        );
        ctx->state->announcement = outputs.announcement;
        ctx->state->tick_facts = outputs.facts;
        ctx->state->tick_refusals = outputs.refusals;

        // Handle screen transition in test context
        if (outputs.consolidation.request_screen_change) {
            ctx->state->screen = outputs.consolidation.target_screen;
            ctx->state->change_screen = 1;
            ctx->state->updated = 0;
        }

        ctx->currentFrame++;
    }

    return maxFrames;
}

void cleanup_scenario(ScenarioContext* ctx)
{
    if (!ctx) return;

    if (ctx->state) {
        cleanup_test_state(ctx->state);
    }

    free(ctx);
}

void scenario_throw_ball_to_base(ScenarioContext* ctx, Vector3D fromLocation, BaseID targetBase)
{
    if (!ctx || !ctx->state) return;

    MatchSession* game = ctx->state->match;
    FieldPositions* field = ctx->state->field_positions;

    // Get target position based on base
    Vector3D targetPos;
    switch (targetBase) {
    case BASE_HOME:
        targetPos = field->pitcher;
        break;
    case BASE_FIRST:
        targetPos = field->first_base_post;
        break;
    case BASE_SECOND:
        targetPos = field->second_base_post;
        break;
    case BASE_THIRD:
        targetPos = field->third_base_post;
        break;
    default:
        return;
    }

    // Calculate direction and distance (same as game's prepareThrow)
    float dx = targetPos.x - fromLocation.x;
    float dz = targetPos.z - fromLocation.z;
    float distance = sqrtf(dx * dx + dz * dz);

    if (distance < 0.1f) return;

    // Normalize direction
    dx /= distance;
    dz /= distance;

// Use game's throwing formula (from throwing_system.c constants)
#define THROW_POWER_CONSTANT 0.65f
#define THROW_DISTANCE_CONSTANT 0.0012f

    float power = 1.0f; // Full power
    float dy = 0.06f + distance * THROW_DISTANCE_CONSTANT;

    // Place ball at starting location
    game->ball.location = fromLocation;
    game->ball.previous_location = fromLocation;

    launch_thrown_ball(
        &game->ball, (Vector3D){dx * power * THROW_POWER_CONSTANT, dy, dz * power * THROW_POWER_CONSTANT},
        game->ball.holder, targetBase
    );
}

// The velocity that has a ball at `to` after `ticks` of flight: guess, fly, and correct the guess by the miss.
static Vector3D velocity_to_be_at(Vector3D from, Vector3D to, int ticks)
{
    Vector3D velocity = {0.0f, 0.0f, 0.0f};
    for (int round = 0; round < 20; round++) {
        // from high up, so that the ground is never in the way of a guess
        BallInfo ball = {.location = from, .velocity = velocity, .moving = 1};
        ball.location.y += 1000.0f;
        for (int t = 0; t < ticks; t++) {
            ball_step(&ball, NULL, false);
        }
        velocity.x += (to.x - ball.location.x) / (float)ticks;
        velocity.y += (to.y + 1000.0f - ball.location.y) / (float)ticks;
        velocity.z += (to.z - ball.location.z) / (float)ticks;
    }
    return velocity;
}

void hit_fly_ball_to_location_with_time(
    ScenarioContext* ctx, Vector3D fromLocation, Vector3D targetLocation, float flightFrames
)
{
    if (!ctx || !ctx->state) return;

    MatchSession* game = ctx->state->match;

    float dx = targetLocation.x - fromLocation.x;
    float dz = targetLocation.z - fromLocation.z;
    if (sqrtf(dx * dx + dz * dz) < 0.1f) return;
    const Vector3D velocity = velocity_to_be_at(fromLocation, targetLocation, (int)flightFrames);

    // Set starting location and launch batted fly ball
    game->ball.location = fromLocation;
    game->ball.previous_location = fromLocation;
    launch_batted_ball(&game->ball, velocity, 0);
    ctx->state->rules->between_pitch.bat_outcome = BAT_OUTCOME_HIT; // Crucial: signals this ball came from the bat
}

void hit_fly_ball_to_location(ScenarioContext* ctx, Vector3D fromLocation, Vector3D targetLocation)
{
    hit_fly_ball_to_location_with_time(ctx, fromLocation, targetLocation, 150.0f);
}

void perform_pitch(ScenarioContext* ctx, float targetX)
{
    if (!ctx || !ctx->state) return;

    MatchSession* game = ctx->state->match;
    FieldPositions* field = ctx->state->field_positions;

    // 1. Locate Pitcher
    Vector3D startPos = field->pitcher;

    // 2. Up out of the raised hand, and down on the ground beside the plate after a hundred ticks.
    startPos.y = 1.5f;
    const Vector3D landing = {targetX, BALL_RADIUS, field->pitch_plate.z};
    const Vector3D velocity = velocity_to_be_at(startPos, landing, 100);

    // 3. Set Ball State & Pitch State
    game->ball.location = startPos;
    game->ball.previous_location = startPos;
    launch_pitched_ball(&game->ball, velocity, game->fielding_posts.baseman[0]);
    game->events.pitch_released = 1; // Signal event - referee snapshots state and grants §32 right automatically

    // Note: We emit pitch_released event which triggers the referee to snapshot
    // base_at_pitch_start and strikes_at_pitch_start automatically in update_initialization_events().
    // No need to manually set referee state here - that would violate Referee Supremacy.
}
