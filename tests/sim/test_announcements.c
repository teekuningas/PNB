#include "test_helpers.h"
#include "test_bodies.h"
#include <stdio.h>
#include "tick_outputs.h"
#include "sim_harness.h"
#include "sim_observers.h"
#include "game_screen.h"
#include "fixtures.h"
#include <string.h>

// What the referee announces — OUT, STRIKE, RUN — is an output of the tick, and nothing that decides the
// game may depend on whether anybody displayed it.
//
// That was not true while the announcement lived in the legal world. The draw code cleared it there
// after showing it, and the referee read it back: the foul-play announcement spoke only if nothing else
// was standing. A rendered game therefore announced fouls that a headless one swallowed, and the two
// held different bytes in their HalfInningState for the same seed — the World depending on whether a
// renderer had run, which is the one thing the tick equation says it may never depend on.
//
// So the same seed is played twice: once with a screen consuming every announcement the way the real
// one does (hud_after_tick, once per tick), and once with nobody consuming anything. The game
// must be the same game, and the announcements the same announcements, frame for frame.

#define ANNOUNCE_MAX 4096
#define PERIOD_MAX_FRAMES 120000L

typedef struct {
    int consume; // 1 = behave like the screen; 0 = nobody is watching
    HudState hud;
    int count;
    long frame[ANNOUNCE_MAX];
    GameEventType event[ANNOUNCE_MAX];
} AnnouncementLog;

static void announcement_hook(const SimGame* g, void* ctx)
{
    AnnouncementLog* log = (AnnouncementLog*)ctx;
    GameEventType* announcement = &g->state->announcement;
    if (*announcement != EVENT_NONE && log->count < ANNOUNCE_MAX) {
        log->frame[log->count] = g->frame;
        log->event[log->count] = *announcement;
        log->count++;
    }
    if (log->consume) hud_after_tick(&log->hud, announcement);
}

static int three_half_innings_done(const SimGame* g)
{
    return (g->state->rules->scoreboard.inning - g->start_inning) >= 3 || g->state->screen != SCREEN_GAME;
}

static int play(unsigned int seed, AnnouncementLog* log, unsigned long long* hash, long* frames)
{
    GameSetup setup;
    sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
    SimGame* g = sim_create(&setup, seed);
    if (!g) return 0;
    ChecksumObserver cs;
    checksum_observer_init(&cs);
    sim_attach(g, checksum_observer_hook, &cs);
    sim_attach(g, announcement_hook, log);
    sim_run_until(g, three_half_innings_done, PERIOD_MAX_FRAMES);
    int ok = !g->failed;
    *hash = cs.hash;
    *frames = g->frame;
    sim_destroy(g);
    return ok;
}

int test_announcements_do_not_depend_on_the_screen(void)
{
    // Check across four fixed seeds so every run verifies watched == unwatched frame-for-frame and
    // the combined sample reliably exercises both OUT and OUT_OF_BOUNDS announcements even at a
    // ~4–5% foul rate.
    int totalAnn = 0, outs = 0, fouls = 0;
    long totalFrames = 0;

    for (unsigned int s = 0; s < 4; s++) {
        static AnnouncementLog watched, unwatched;
        memset(&watched, 0, sizeof(watched));
        memset(&unwatched, 0, sizeof(unwatched));
        watched.consume = 1;
        watched.hud.info_event_timer = -1;

        unsigned long long watchedHash, unwatchedHash;
        long watchedFrames, unwatchedFrames;
        const unsigned int seed = 0xA11CE5EDu + s;
        ASSERT(play(seed, &watched, &watchedHash, &watchedFrames), "the watched run must stay healthy");
        ASSERT(play(seed, &unwatched, &unwatchedHash, &unwatchedFrames), "the unwatched run must stay healthy");

        ASSERT_EQ(watchedFrames, unwatchedFrames, "a screen consuming announcements must not change the game's length");
        ASSERT(watchedHash == unwatchedHash, "a screen consuming announcements must not change the game");
        ASSERT_EQ(watched.count, unwatched.count, "nobody watching must not change what the referee announces");
        for (int i = 0; i < watched.count; i++) {
            ASSERT_EQ(watched.frame[i], unwatched.frame[i], "each announcement must come on the same frame");
            ASSERT_EQ((int)watched.event[i], (int)unwatched.event[i], "each announcement must say the same thing");
            if (watched.event[i] == EVENT_OUT) outs++;
            if (watched.event[i] == EVENT_OUT_OF_BOUNDS) fouls++;
        }
        totalAnn += watched.count;
        totalFrames += watchedFrames;
    }
    printf("    announcements=%d (outs=%d out-of-bounds=%d) frames=%ld\n", totalAnn, outs, fouls, totalFrames);

    // The claim is about announcements, so there have to be some — and among them the foul's, which is the
    // one that asks whether anything has been announced before it speaks, and so the one a consumer used
    // to be able to change. (A STRIKE is announced only when nobody swings, which the AI almost never does.)
    ASSERT(outs > 0 && fouls > 0, "the run must announce outs and an out-of-bounds to mean anything");

    // And the screen's side, held where it is cheap to hold: an announcement starts the info line and is
    // consumed, so the next tick starts with nothing standing.
    HudState hud = {.info_event = EVENT_NONE, .info_event_timer = -1};
    GameEventType announcement = EVENT_STRIKE;
    hud_after_tick(&hud, &announcement);
    ASSERT_EQ(EVENT_STRIKE, (int)hud.info_event, "the info line shows what was announced");
    ASSERT_EQ(0, hud.info_event_timer, "and starts its clock");
    ASSERT_EQ(EVENT_NONE, (int)announcement, "and the announcement is consumed");
    hud_after_tick(&hud, &announcement);
    ASSERT_EQ(EVENT_STRIKE, (int)hud.info_event, "an empty tick leaves the line as it was");
    ASSERT_EQ(1, hud.info_event_timer, "but one tick older");
    return TEST_PASSED;
}

// A message on the info line is game time, not screen time: it stays up while the game is paused and
// runs out once play resumes. Driven through the real update_game_screen, which is where the clock
// lives, on a real headless game — the owner paused with "OUT" showing and watched it vanish anyway,
// because the clock counted screen frames and the screen keeps running under a pause.
static int an_announcement_is_on_the_line(HudState* hud, MatchSceneState* view, SimGame* g)
{
    for (long i = 0; i < PERIOD_MAX_FRAMES; i++) {
        update_game_screen(g->state, hud, view, test_bodies(), &g->menu, NULL, NULL, NULL);
        if (hud->info_event_timer == 0) return 1;
    }
    return 0;
}

int test_the_info_line_holds_its_message_while_paused(void)
{
    GameSetup setup;
    sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
    SimGame* g = sim_create(&setup, 0x9A05Eu);
    ASSERT_NOT_NULL(g, "sim_create returned NULL");
    HudState hud = {.info_event = EVENT_NONE, .info_event_timer = -1};
    MatchSceneState view = {0};
    player_view_init(&view.players, g->state->match);
    ASSERT(an_announcement_is_on_the_line(&hud, &view, g), "the referee never announced anything");
    const GameEventType shown = hud.info_event;

    g->state->paused = 1;
    const CameraView paused_camera = view.camera;
    const PlayerView paused_players = view.players;
    const unsigned int paused_sky = view.sky_ticks;
    for (int i = 0; i < 500; i++) {
        update_game_screen(g->state, &hud, &view, test_bodies(), &g->menu, NULL, NULL, NULL);
    }
    ASSERT_EQ((int)shown, (int)hud.info_event, "the paused screen still shows the message");
    ASSERT_EQ(0, hud.info_event_timer, "and its clock has not moved: 500 screen frames, no game time");
    ASSERT(
        memcmp(&paused_camera, &view.camera, sizeof(paused_camera)) == 0, "paused screen updates cannot move the camera"
    );
    ASSERT(
        memcmp(&paused_players, &view.players, sizeof(paused_players)) == 0,
        "paused screen updates cannot advance player clips"
    );
    ASSERT_EQ(paused_sky, view.sky_ticks, "paused screen updates cannot move the sky");

    g->state->paused = 0;
    int cleared = 0;
    for (int i = 0; i < 500 && !cleared; i++) {
        update_game_screen(g->state, &hud, &view, test_bodies(), &g->menu, NULL, NULL, NULL);
        cleared = (hud.info_event_timer == -1);
    }
    ASSERT(cleared, "once play resumes the message runs out as usual");
    sim_destroy(g);
    return TEST_PASSED;
}

// The stands clap only what is heard. A pause stops the crowd's applause, so the round being clapped ends with it, and
// play resumes before stands that are watching, not clapping on in silence.
int test_a_pause_ends_the_round_the_stands_clap(void)
{
    GameSetup setup;
    sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
    SimGame* g = sim_create(&setup, 0xC1A9u);
    ASSERT_NOT_NULL(g, "sim_create returned NULL");
    ASSERT(sim_skip_walk_out(g), "the walk-out is skipped");
    HudState hud = {.info_event = EVENT_NONE, .info_event_timer = -1};
    MatchSceneState view = {0};
    player_view_init(&view.players, g->state->match);
    int clapping = 0;
    for (int i = 0; i < 20000 && !clapping; i++) {
        update_game_screen(g->state, &hud, &view, test_bodies(), &g->menu, NULL, NULL, NULL);
        clapping = view.crowd_mood.applause.kind != APPLAUSE_NONE && view.crowd_mood.applause.ticks > 5;
    }
    ASSERT(clapping, "the stands never clapped a round");

    g->state->key_states->released[0][KEY_HOME] = 1;
    update_game_screen(g->state, &hud, &view, test_bodies(), &g->menu, NULL, NULL, NULL);
    ASSERT_EQ(1, g->state->paused, "the pause key pauses the match");
    ASSERT_EQ(
        APPLAUSE_NONE, view.crowd_mood.applause.kind, "and the round the stands were clapping ends with its sound"
    );
    sim_destroy(g);
    return TEST_PASSED;
}

// A won match is celebrated to its last tick and beyond: the celebration's clock, once begun, never falls back while
// the match screen is open, and the winners who stand in their ring are cheering as the match ends and go on behind its
// last card. The engine clears the ring on the match's last tick, which once stopped the clock, and the cheer, right
// there.
int test_a_won_match_is_celebrated_to_its_last_tick(void)
{
    int won = 0;
    for (unsigned int seed = 0xCE1E0u; seed < 0xCE1E0u + 8 && !won; seed++) {
        GameSetup setup;
        fixture_create_super_inning(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
        SimGame* g = sim_create(&setup, seed);
        ASSERT_NOT_NULL(g, "sim_create returned NULL");
        HudState hud = {.info_event = EVENT_NONE, .info_event_timer = -1};
        MatchSceneState view = {0};
        player_view_init(&view.players, g->state->match);
        int clock = 0;
        for (long i = 0; i < PERIOD_MAX_FRAMES && g->state->screen == SCREEN_GAME; i++) {
            update_game_screen(g->state, &hud, &view, test_bodies(), &g->menu, NULL, NULL, NULL);
            if (clock > 0) ASSERT_EQ(clock + 1, view.celebration_ticks, "a celebration's clock never falls back");
            clock = view.celebration_ticks;
        }
        if (g->state->screen == SCREEN_GAME || g->menu.mode != MENU_ENTRY_GAME_OVER) {
            sim_destroy(g); // tied: the contest comes next, and another seed is played
            continue;
        }
        won = 1;
        int cheering = 0;
        for (int p = 0; p < TOTAL_PLAYERS; p++)
            cheering += view.body_view.players[p].now.clip == BODY_CLIP_CHEER;
        ASSERT(clock > 0 && cheering >= PLAYERS_IN_TEAM, "the winners in their ring cheer as the match ends");
        const BodyMotion first = view.body_view.players[0];
        const unsigned int sky = view.sky_ticks;
        for (int t = 0; t < 30; t++)
            update_ended_match_scene(&view, test_bodies(), g->state->game_conclusion);
        ASSERT_EQ(clock + 30, view.celebration_ticks, "and the clock runs on behind the last card");
        ASSERT_EQ(sky + 30, view.sky_ticks, "the sky keeps moving without the HUD");
        int still_cheering = 0;
        for (int p = 0; p < TOTAL_PLAYERS; p++)
            still_cheering += view.body_view.players[p].now.clip == BODY_CLIP_CHEER;
        ASSERT_EQ(cheering, still_cheering, "with every winner cheering on");
        ASSERT(
            first.now.clip != BODY_CLIP_CHEER || first.now.frame != view.body_view.players[0].now.frame,
            "not held still"
        );
        sim_destroy(g);
    }
    ASSERT(won, "a super inning was won outright");
    return TEST_PASSED;
}
