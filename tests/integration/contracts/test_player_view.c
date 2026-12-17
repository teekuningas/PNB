#include "scenario_builder.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "game_frame.h"
#include "player_view.h"
#include "player_motion.h"
#include "body_view.h"
#include "test_bodies.h"

int test_player_view_preserves_phase_and_restart_boundaries(void)
{
    PlayerView view = {0};
    view.players[1] = (PlayerAnimation){.model = PLAYER_ANIM_STAND_BARE, .ticks_per_frame = 1};
    TickFacts facts = {0};
    facts.simulated_players[1].activity =
        (PlayerActivityEvents){.latest = PLAYER_ACTIVITY_TARGET_REACHED, .started = PLAYER_ACTIVITY_WALKING_TO_TARGET};
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(PLAYER_ANIM_STAND_BARE, view.players[1].model, "an arrival supersedes the earlier walk");
    ASSERT_EQ(16, view.players[1].frame_count, "arrival must not discard the earlier stride's setup");
    ASSERT_EQ(0, view.players[1].frame_tick, "an arrived body does not advance its former walking loop");

    facts = (TickFacts){0};
    facts.enforced_players[1].activity =
        (PlayerActivityEvents){.latest = PLAYER_ACTIVITY_RUNNING_ROUTE, .started = PLAYER_ACTIVITY_RUNNING_ROUTE};
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(PLAYER_ANIM_RUN_BARE, view.players[1].model, "a late enforced route reaches the client");
    ASSERT_EQ(0, view.players[1].frame_tick, "enforcement begins after this tick's clip advancement");
    facts = (TickFacts){0};
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(1, view.players[1].frame_tick, "the route first advances on the following tick");

    view.players[12] = (PlayerAnimation){
        .model = PLAYER_ANIM_THROW_RELEASE, .frame_tick = 17, .frame_count = 21, .ticks_per_frame = 2
    };
    facts.simulated_players[12].throw_recovering = true;
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(18, view.players[12].frame_tick, "the release follows physical recovery");
    facts.simulated_players[12].activity.latest = PLAYER_ACTIVITY_BALL_CAUGHT;
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(PLAYER_ANIM_STAND_WITH_BALL, view.players[12].model, "a recatch replaces the release");
    ASSERT_EQ(18, view.players[12].frame_tick, "a recatch does not invent a fresh clip clock");
    view.players[12] = (PlayerAnimation){
        .model = PLAYER_ANIM_THROW_RELEASE, .frame_tick = 40, .frame_count = 21, .ticks_per_frame = 2
    };
    facts.simulated_players[12].activity = (PlayerActivityEvents){0};
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(41, view.players[12].frame_tick, "a recovering release can reach its final mesh");
    facts.simulated_players[12].throw_recovering = false;
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(PLAYER_ANIM_STAND_NO_BALL, view.players[12].model, "physical expiry ends the follow-through");
    ASSERT_EQ(41, view.players[12].frame_tick, "expiry changes the pose without taking an extra clip step");

    // Replaying a tick whose simulated half carries a non-starting movement activity after a reset
    // leaves frame_count == 0; advancing must not divide by zero.
    view.players[12] = (PlayerAnimation){.model = PLAYER_ANIM_STAND_NO_BALL, .frame_count = 0, .ticks_per_frame = 1};
    facts = (TickFacts){0};
    facts.simulated_players[12].activity =
        (PlayerActivityEvents){.latest = PLAYER_ACTIVITY_CONTROLLED_RUNNING, .started = PLAYER_ACTIVITY_NONE};
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(PLAYER_ANIM_RUN_NO_BALL, view.players[12].model, "movement pose still applies");
    ASSERT_EQ(0, view.players[12].frame_tick, "zero-length clip does not divide by zero");
    return TEST_PASSED;
}

// A walker sent somewhere new keeps his step, and so does a runner, whatever he now carries; a new gait starts at its
// first frame. (A walk begun again from its first frame is the largest seam a match draws: every fielder re-targets.)
int test_player_view_a_stride_keeps_its_step(void)
{
    PlayerView view = {0};
    const PlayerActivityEvents walk_on = {
        .latest = PLAYER_ACTIVITY_WALKING_TO_TARGET, .started = PLAYER_ACTIVITY_WALKING_TO_TARGET
    };
    const PlayerActivityEvents run_on = {
        .latest = PLAYER_ACTIVITY_CONTROLLED_RUNNING, .started = PLAYER_ACTIVITY_CONTROLLED_RUNNING
    };
    TickFacts facts = {0};

    view.players[3] =
        (PlayerAnimation){.model = PLAYER_ANIM_WALK_NO_BALL, .frame_tick = 20, .frame_count = 16, .ticks_per_frame = 3};
    facts.simulated_players[3] = (PlayerTickFacts){.activity = walk_on, .wears_glove = true};
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(PLAYER_ANIM_WALK_NO_BALL, view.players[3].model, "still walking");
    ASSERT_EQ(21, view.players[3].frame_tick, "a walker sent somewhere new carries on in step");

    facts.simulated_players[3] = (PlayerTickFacts){.activity = walk_on, .wears_glove = false};
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(PLAYER_ANIM_WALK_BARE, view.players[3].model, "walking on without the glove");
    ASSERT_EQ(22, view.players[3].frame_tick, "and still in step: his legs walk alike, whatever he carries");

    facts.simulated_players[3] = (PlayerTickFacts){.activity = run_on, .wears_glove = true};
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(PLAYER_ANIM_RUN_NO_BALL, view.players[3].model, "breaking into a run");
    ASSERT_EQ(1, view.players[3].frame_tick, "a new gait starts at its first frame");

    view.players[3].frame_tick = 40;
    facts.simulated_players[3] = (PlayerTickFacts){.activity = run_on, .wears_glove = true, .holds_ball = true};
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(PLAYER_ANIM_RUN_WITH_BALL, view.players[3].model, "running on with the ball");
    ASSERT_EQ(41, view.players[3].frame_tick, "a runner sent on carries on in step");

    view.players[4] = (PlayerAnimation){.model = PLAYER_ANIM_STAND_NO_BALL, .frame_tick = 7, .ticks_per_frame = 1};
    facts = (TickFacts){0};
    facts.simulated_players[4] = (PlayerTickFacts){.activity = walk_on, .wears_glove = true};
    player_view_after_tick(&view, &facts);
    ASSERT_EQ(1, view.players[4].frame_tick, "a body standing still sets off from the walk's first frame");
    return TEST_PASSED;
}

// PlayerView clocks each clip in ticks and must know how many frames it has, and the windups pass through their clips
// by frame counts of their own; data/bodies says how long each clip really is. A clip re-authored longer or shorter
// must fail here, not be cut short or held on screen.
int test_player_view_clocks_every_clip_for_as_long_as_it_lasts(void)
{
    const BodyData* bodies = test_bodies();
    ASSERT_NOT_NULL(bodies, "the players' bodies load");
    const PlayerActivity begun[] = {
        PLAYER_ACTIVITY_WALKING_TO_TARGET, PLAYER_ACTIVITY_RUNNING_ROUTE,  PLAYER_ACTIVITY_CONTROLLED_RUNNING,
        PLAYER_ACTIVITY_PITCH_RELEASED,    PLAYER_ACTIVITY_THROW_RELEASED, PLAYER_ACTIVITY_SWINGING,
        PLAYER_ACTIVITY_BUNTING,           PLAYER_ACTIVITY_WITHDRAWING,
    };
    static MatchSession match;
    for (size_t i = 0; i < sizeof(begun) / sizeof(begun[0]); i++) {
        for (int glove = 0; glove < 2; glove++) {
            PlayerView view = {0};
            view.players[0] = (PlayerAnimation){.model = PLAYER_ANIM_STAND_BARE, .ticks_per_frame = 1};
            TickFacts facts = {0};
            facts.enforced_players[0] =
                (PlayerTickFacts){.activity = {.latest = begun[i], .started = begun[i]}, .wears_glove = glove == 1};
            player_view_after_tick(&view, &facts);
            const BodyMoment moment = body_moment_of(&view.players[0], &match);
            ASSERT_EQ(bodies->clips[moment.clip].frame_count, view.players[0].frame_count, body_clip_name(moment.clip));
        }
    }
    ASSERT_EQ(bodies->clips[BODY_CLIP_PITCH_DOWN].frame_count, PITCH_DOWN_MAX, "the crouch's frames");
    ASSERT_EQ(bodies->clips[BODY_CLIP_PITCH_UP].frame_count, PITCH_UP_MAX, "the rise's frames");
    ASSERT_EQ(bodies->clips[BODY_CLIP_THROW_LOAD].frame_count, THROW_LOAD_FRAMES, "the gather's frames");
    ASSERT_EQ(bodies->clips[BODY_CLIP_SIDESTEP].frame_count, SIDESTEP_FRAMES, "the sidestep's frames");
    return TEST_PASSED;
}

int test_player_activity_facts_survive_same_tick_arrival(void)
{
    ScenarioContext* ctx = create_scenario();
    ctx->state->rules->scoreboard.teams[0].control = CONTROL_PLAYER_1;
    ctx->state->rules->scoreboard.teams[1].control = CONTROL_PLAYER_2;
    MatchSession* match = ctx->state->match;
    PlayerView view;
    player_view_init(&view, match);
    move_to_target(match->players, 1, &match->players[1].body.location);
    ASSERT_EQ(1, update_game_frame(ctx->state, &ctx->menu), "the real pipeline runs");
    const TickFacts* facts = &ctx->state->tick_facts;
    ASSERT_EQ(PLAYER_ACTIVITY_WALKING_TO_TARGET, facts->simulated_players[1].activity.started, "the walk began");
    ASSERT_EQ(PLAYER_ACTIVITY_TARGET_REACHED, facts->simulated_players[1].activity.latest, "it also arrived");
    ASSERT_EQ(
        PLAYER_ACTIVITY_NONE, facts->enforced_players[1].activity.latest, "SIMULATE facts cannot leak into ENFORCE"
    );
    ASSERT_EQ(PLAYER_ACTIVITY_NONE, match->players[1].events.latest, "CLEAR leaves no activity for controllers");
    ASSERT_EQ(PLAYER_ACTIVITY_NONE, match->players[1].events.started, "CLEAR also drains the fresh-start fact");
    player_view_after_tick(&view, facts);
    ASSERT_EQ(PLAYER_ANIM_STAND_BARE, view.players[1].model, "the transient arrival selects the standing body");
    ASSERT_EQ(16, view.players[1].frame_count, "the transient fresh start still sets the original clip size");
    ASSERT_EQ(0, view.players[1].frame_tick, "the stopped body does not take a phantom stride");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_player_view_resets_before_batter_readiness(void)
{
    ScenarioContext* ctx = create_scenario();
    ctx->state->rules->scoreboard.teams[0].control = CONTROL_PLAYER_1;
    ctx->state->rules->scoreboard.teams[1].control = CONTROL_PLAYER_2;
    setup_batter_at_home(ctx, 0);
    give_ball_to_pitcher(ctx);
    initialize_referee_from_physical_state(ctx);
    PlayerView view;
    player_view_init(&view, ctx->state->match);
    ASSERT_EQ(1, update_game_frame(ctx->state, &ctx->menu), "initial setup settles before the reset fixture");
    player_view_after_tick(&view, &ctx->state->tick_facts);
    ctx->state->rules->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
    ctx->state->rules->referee.foul_state = FOUL_STATE_RESETTING;
    view.players[0] = (PlayerAnimation){
        .model = PLAYER_ANIM_SWING, .frame_tick = 37, .frame_count = BATTING_FRAMES, .ticks_per_frame = 3
    };
    ASSERT_EQ(1, update_game_frame(ctx->state, &ctx->menu), "the foul reset runs through the pipeline");
    const TickFacts* facts = &ctx->state->tick_facts;
    ASSERT(facts->world_reset, "the physical reset must really have happened");
    ASSERT_EQ(
        PLAYER_ACTIVITY_NONE, facts->simulated_players[0].activity.started,
        "no earlier fresh start may hide a missing enforcement reset"
    );
    ASSERT_EQ(PLAYER_ACTIVITY_RESET, facts->enforced_players[0].activity.started, "the reset restarts the lifetime");
    ASSERT_EQ(PLAYER_ACTIVITY_BATTER_READY, facts->enforced_players[0].activity.latest, "the same batter then resumes");
    player_view_after_tick(&view, facts);
    ASSERT_EQ(PLAYER_ANIM_BATTER_READY, view.players[0].model, "readiness must survive the reset");
    ASSERT_EQ(0, view.players[0].frame_tick, "no stale swing clock survives");
    ASSERT_EQ(0, view.players[0].frame_count, "the reset clears clip metadata");
    ASSERT_EQ(1, view.players[0].ticks_per_frame, "standing remains safe to draw immediately");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_player_view_uses_wears_glove_across_all_24_players(void)
{
    PlayerView view = {0};
    TickFacts facts = {0};

    // Player 0 (Team 0) wearing a glove during Team 1's batting half-inning takes gloved animations.
    facts.simulated_players[0].wears_glove = true;
    facts.simulated_players[0].activity = (PlayerActivityEvents){.latest = PLAYER_ACTIVITY_CONTROLLED_RUNNING,
                                                                 .started = PLAYER_ACTIVITY_CONTROLLED_RUNNING};

    // Player 21 (Team 1 bench joker) without a glove stays in bare-hand animations.
    facts.simulated_players[21].wears_glove = false;
    facts.simulated_players[21].activity = (PlayerActivityEvents){.latest = PLAYER_ACTIVITY_WALKING_TO_TARGET,
                                                                  .started = PLAYER_ACTIVITY_WALKING_TO_TARGET};

    player_view_after_tick(&view, &facts);

    ASSERT_EQ(PLAYER_ANIM_RUN_NO_BALL, view.players[0].model, "gloved Team 0 fielder plays gloved run clip");
    ASSERT_EQ(PLAYER_ANIM_WALK_BARE, view.players[21].model, "ungloved Team 1 bench joker plays bare walk clip");
    return TEST_PASSED;
}

int test_player_view_pallopoika_throws_on_init_and_reset_and_stop_keeps_bare(void)
{
    ScenarioContext* ctx = create_scenario();
    PlayerView view;
    player_view_init(&view, ctx->state->match);

    ASSERT_EQ(PLAYER_ANIM_THROW_RELEASE, view.pallopoika.model, "pallopoika opens every match/period throwing");
    ASSERT_EQ(0, view.pallopoika.frame_tick, "opening throw starts at frame 0");

    // Advance 41 ticks: still finishing the 21-frame x 2-tick release follow-through.
    TickFacts quiet = {0};
    for (int t = 0; t < 41; t++) {
        player_view_after_tick(&view, &quiet);
    }
    ASSERT_EQ(PLAYER_ANIM_THROW_RELEASE, view.pallopoika.model, "pallopoika holds throw clip through final frame");
    ASSERT_EQ(41, view.pallopoika.frame_tick, "pallopoika reached final release tick");

    // One more tick settles cleanly back to calm bare-handed standing.
    player_view_after_tick(&view, &quiet);
    ASSERT_EQ(PLAYER_ANIM_STAND_BARE, view.pallopoika.model, "pallopoika settles to calm standing after toss");

    // A world_reset tick triggers a fresh toss immediately.
    TickFacts reset = {.world_reset = true};
    player_view_after_tick(&view, &reset);
    ASSERT_EQ(PLAYER_ANIM_THROW_RELEASE, view.pallopoika.model, "world_reset triggers fresh pallopoika throw");
    ASSERT_EQ(0, view.pallopoika.frame_tick, "fresh toss restarts clip clock at 0");

    // Stopping a bare-handed runner keeps bare standing pose; walking with a ball selects WALK_WITH_BALL.
    TickFacts poses = {0};
    poses.simulated_players[1].wears_glove = false;
    poses.simulated_players[1].activity.latest = PLAYER_ACTIVITY_MOVEMENT_CANCELLED;
    poses.simulated_players[12].wears_glove = true;
    poses.simulated_players[12].holds_ball = true;
    poses.simulated_players[12].activity = (PlayerActivityEvents){.latest = PLAYER_ACTIVITY_WALKING_TO_TARGET,
                                                                  .started = PLAYER_ACTIVITY_WALKING_TO_TARGET};
    player_view_after_tick(&view, &poses);
    ASSERT_EQ(PLAYER_ANIM_STAND_BARE, view.players[1].model, "stopped bare-handed runner never flashes a glove");
    ASSERT_EQ(PLAYER_ANIM_WALK_WITH_BALL, view.players[12].model, "ball-holding fielder walks with ball mesh");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
