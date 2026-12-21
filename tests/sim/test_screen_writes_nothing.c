#include "test_helpers.h"
#include "test_bodies.h"
#include <stdio.h>
#include "tick_outputs.h"
#include "rules_state.h"
#include "world.h"
#include "sim_harness.h"
#include "game_screen.h"
#include "game_frame.h"
#include <string.h>

// The screen writes nothing into the World. The same seed is played twice, frame for frame: once through
// the screen's own update — the camera following the ball, the HUD taking announcements, the pause key
// read — and once ticked bare, the way the headless tiers and a future peer tick it. The World must be the
// same bytes after every tick, the physical half and the legal half alike.
//
// It holds a second claim on the way. The two games load their rosters separately, so every name and
// every TeamData lives at a different address in each; a pointer anywhere in the World would make the
// bytes differ. That is the mechanism behind "MatchSession holds no pointers" — the blittability a
// snapshot, a rollback and a peer all depend on — where there used to be only a sentence, and the sentence
// was wrong: each batting player carried a pointer to his name.

#define SCREEN_TEST_FRAMES 6000

// Field by field, since a struct's padding is no part of what it says.
static int same_ball_marks(const BallView* a, const BallView* b)
{
    if (a->trail_count != b->trail_count || a->puff_count != b->puff_count) return 0;
    for (int i = 0; i < a->trail_count; i++) {
        const BallTrailSample* x = &a->trail[i];
        const BallTrailSample* y = &b->trail[i];
        if (memcmp(&x->location, &y->location, sizeof(Vector3D)) != 0 || x->weight != y->weight ||
            x->batted != y->batted) {
            return 0;
        }
    }
    for (int i = 0; i < a->puff_count; i++) {
        const BallSandPuff* x = &a->puffs[i];
        const BallSandPuff* y = &b->puffs[i];
        if (memcmp(&x->location, &y->location, sizeof(Vector3D)) != 0 || x->strength != y->strength ||
            x->ticks != y->ticks) {
            return 0;
        }
    }
    return 1;
}

int test_the_screen_writes_nothing_into_the_world(void)
{
    GameSetup setup;
    sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
    SimGame* screened = sim_create(&setup, 0x5C2EE1u);
    SimGame* bare = sim_create(&setup, 0x5C2EE1u);
    ASSERT_NOT_NULL(screened, "sim_create returned NULL");
    ASSERT_NOT_NULL(bare, "sim_create returned NULL");
    ASSERT_NOT_NULL(test_bodies(), "the players' bodies load");
    ASSERT(
        screened->state->match_rosters != bare->state->match_rosters,
        "the two rosters must live apart for this to see pointers"
    );

    HudState hud = {.info_event = EVENT_NONE, .info_event_timer = -1};
    MatchSceneState view = {0};
    player_view_init(&view.players, screened->state->match);
    PlayerView replayed_players = view.players;
    body_view_init(&view.body_view, &view.players, screened->state->match);
    BodyView bare_bodies;
    body_view_init(&bare_bodies, &view.players, bare->state->match);
    PlayerView noisy_players = view.players;
    static TickFacts facts[SCREEN_TEST_FRAMES];
    static PlayerView player_views[SCREEN_TEST_FRAMES];
    static CameraSubject subjects[SCREEN_TEST_FRAMES];
    static CameraPose poses[SCREEN_TEST_FRAMES];
    CameraView first_camera = view.camera;
    BallView bare_marks = {0};
    long marked_frames = 0;
    for (int frame = 0; frame < SCREEN_TEST_FRAMES; frame++) {
        update_game_screen(screened->state, &hud, &view, test_bodies(), &screened->menu, NULL, NULL, NULL);
        update_game_frame(bare->state, &bare->menu);
        facts[frame] = bare->state->tick_facts;
        // The ball's marks are the bare game's ball and facts, and nothing else the screen holds.
        ball_view_after_tick(&bare_marks, &bare->state->match->ball, &facts[frame]);
        ASSERT(
            same_ball_marks(&view.ball_view, &bare_marks), "the ball's marks are derived from the ball and the facts"
        );
        marked_frames += view.ball_view.trail[0].weight > 0.0f;
        // Every body's moments are the bare game's World and the players' clips and clocks, and nothing else.
        body_view_after_tick(
            &bare_bodies, test_bodies(), &view.players, bare->state->match, facts[frame].world_reset,
            view.celebration_ticks
        );
        ASSERT(
            memcmp(&view.body_view, &bare_bodies, sizeof(BodyView)) == 0,
            "every body's moments are derived from the World and the players' clips"
        );
        subjects[frame] = camera_subject(bare->state->match);
        poses[frame] = view.camera.pose;
        if (frame == 0) first_camera = view.camera;
        player_views[frame] = view.players;
        noisy_players.players[frame % TOTAL_PLAYERS] =
            (PlayerAnimation){.model = PLAYER_ANIM_BUNT, .frame_count = 1, .ticks_per_frame = 1};
        for (int extra = 0; extra < frame % 5; extra++) {
            player_view_after_tick(&noisy_players, &facts[frame]);
        }
        if (memcmp(screened->state->match, bare->state->match, sizeof(MatchSession)) != 0) {
            printf("    MatchSession differs after frame %d\n", frame);
            ASSERT(0, "the screen must not change the physical world");
        }
        if (memcmp(screened->state->rules, bare->state->rules, sizeof(GameRulesState)) != 0) {
            printf("    GameRulesState differs after frame %d\n", frame);
            ASSERT(0, "the screen must not change the legal world");
        }
    }
    ASSERT(view.camera.pose.eye.y != 0.0f, "and the screen really did run: its camera stands somewhere");
    ASSERT(marked_frames > 100, "and the ball flew, marking the air");

    CameraView replayed = first_camera;
    for (int frame = 0; frame < SCREEN_TEST_FRAMES; frame++) {
        if (frame > 0) camera_view_after_tick(&replayed, subjects[frame], &facts[frame]);
        player_view_after_tick(&replayed_players, &facts[frame]);
        ASSERT(
            memcmp(&poses[frame], &replayed.pose, sizeof(CameraPose)) == 0,
            "a delayed replay of the bare game's subjects and facts reproduces the screen's camera without a World"
        );
        ASSERT(
            memcmp(&player_views[frame], &replayed_players, sizeof(PlayerView)) == 0,
            "delayed replay reproduces every player's clip and clock without a World"
        );
    }

    sim_destroy(screened);
    sim_destroy(bare);
    return TEST_PASSED;
}
