#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "all_contracts.h"
#include "app.h"
#include "clubs_menu.h"
#include "controls_menu.h"
#include "font.h"
#include "match_resume.h"
#include "platform.h"
#include "pointer.h"
#include "season.h"
#include "state_validator.h"
#include "test_helpers.h"
#include "ui_draw.h"

// The whole app, headless, driven through its host edge as a window drives it: a key is held for a few ticks and
// latched as raw input on the tick it goes down, and a finger presses a control by what it says. What lives between
// the host and the screens (the bindings, the seats, the deck, the keys a field took) is held here and nowhere else
// below the screen matrix.

#define HAND_TICK_MS 20u
#define HAND_HOME "/tmp/pnb_test_app_home"
#define HAND_DUMP HAND_HOME "/broken.json"

typedef struct {
    AppContext app;
    unsigned int now_ms;
    unsigned char keys_down[PHYS_KEY_COUNT];
    PhysicalKey pressed;
    PointerContacts fingers;
    HostFullscreen fullscreen;
} Hand;

static Hand hand;

static void hand_poll(HostInput* input, const HostInputRequest* request, void* user_data)
{
    (void)request;
    Hand* h = user_data;
    input->keyboard_present = 1;
    memcpy(input->keys_down, h->keys_down, sizeof(input->keys_down));
    if (h->pressed != PHYS_KEY_NONE) {
        raw_input_push_key(&input->text, h->pressed);
        h->pressed = PHYS_KEY_NONE;
    }
    input->fullscreen = h->fullscreen;
    input->fingers = pointer_contacts_take(&h->fingers);
}

static int hand_ticks(Hand* h, int count)
{
    for (int i = 0; i < count; i++) {
        h->now_ms += HAND_TICK_MS;
        int rendered = 0;
        if (!app_step_frame(&h->app, h->now_ms, hand_poll, h, &rendered)) return 0;
    }
    return 1;
}

// A key pressed as a person presses it: down for 80 ms, then up for 120 ms.
static int hand_key(Hand* h, PhysicalKey key)
{
    h->keys_down[key] = 1;
    h->pressed = key;
    const int held = hand_ticks(h, 4);
    h->keys_down[key] = 0;
    return held && hand_ticks(h, 6);
}

// A finger on the control that says `label` in the last picture, held as long as a key.
static int hand_tap(Hand* h, const char* label)
{
    UiRect r;
    if (!ui_target_find(label, &r)) return 0;
    float x = 0.0f;
    float y = 0.0f;
    app_frame_to_point(&h->app, r.x + 0.5f * r.w, r.y + 0.5f * r.h, &x, &y);
    pointer_contact_press(&h->fingers, 1, x, y);
    if (!hand_ticks(h, 4)) return 0;
    pointer_contact_release(&h->fingers, 1, x, y);
    return hand_ticks(h, 6);
}

static const char* hand_screen(const Hand* h)
{
    return app_host_view(&h->app).screen_title;
}

static char hand_prev_home[512];
static int hand_had_home;

static int hand_start(Hand* h, const AppConfig* config, ScreenSurface surface, HostFullscreen fullscreen)
{
    const char* prev = getenv("HOME");
    hand_had_home = prev != NULL;
    if (prev) snprintf(hand_prev_home, sizeof(hand_prev_home), "%s", prev);
    mkdir(HAND_HOME, 0755);
    setenv("HOME", HAND_HOME, 1);

    memset(h, 0, sizeof(*h));
    h->fullscreen = fullscreen;
    if (app_init_core(&h->app, config, surface) != 0 || app_init_game(&h->app, config) != 0) return 0;
    // A few ticks to settle and draw, as a window's first frames do.
    return hand_ticks(h, 10);
}

// The app opened on its front menu, in Finnish, on a 1080p desktop, under a home of its own.
static int hand_open(Hand* h)
{
    const AppConfig config = {.seed = 7u, .deck_use = DECK_NEVER, .has_language = 1, .language = LANG_FI};
    const ScreenSurface surface = {.width_px = 1920, .height_px = 1080, .px_per_reference = 1.0f};
    return hand_start(h, &config, surface, FULLSCREEN_NONE) && strcmp(hand_screen(h), "PNB: front") == 0;
}

// The app opened on a fixture's match, in Finnish, on a phone held in the hand, a person on one side.
static int hand_open_match(Hand* h, const char* fixture, ScreenSurface phone)
{
    AppConfig config = {
        .seed = 7u,
        .deck_use = DECK_ALWAYS,
        .has_language = 1,
        .language = LANG_FI,
        .debug_state_enabled = 1,
        .debug_state_path = HAND_DUMP,
        .fixture = {.enabled = 1, .team2 = 1, .team1_control = CONTROL_PLAYER_1, .team2_control = CONTROL_AI},
    };
    snprintf(config.fixture.name, sizeof(config.fixture.name), "%s", fixture);
    return hand_start(h, &config, phone, FULLSCREEN_ON);
}

static void hand_close(Hand* h)
{
    app_shutdown(&h->app);
    if (hand_had_home) {
        setenv("HOME", hand_prev_home, 1);
    } else {
        unsetenv("HOME");
    }
}

// The Escape that cancels a binding is still held as the binding closes; it stays the binding's until it lifts, and
// never also steps back out of Controls.
int test_app_the_escape_that_cancels_a_binding_stays_in_controls(void)
{
    ASSERT(hand_open(&hand), "the app opens on its front menu");
    ASSERT(hand_tap(&hand, "Ohjaimet"), "the front menu offers Controls");
    ASSERT_STR_EQ("PNB: controls", hand_screen(&hand), "Controls is open");
    ASSERT(hand_key(&hand, PHYS_KEY_ENTER), "Action 1 on the first row");
    ASSERT_EQ(1, controls_menu_is_capturing(&hand.app.menu_data.controls_menu), "the row listens for a key");
    ASSERT(hand_key(&hand, PHYS_KEY_ESCAPE), "Escape");
    ASSERT_EQ(0, controls_menu_is_capturing(&hand.app.menu_data.controls_menu), "Escape cancels the binding");
    ASSERT_STR_EQ("PNB: controls", hand_screen(&hand), "and Controls stays open");
    ASSERT(hand_key(&hand, PHYS_KEY_ESCAPE), "Escape again");
    ASSERT_STR_EQ("PNB: front", hand_screen(&hand), "a new Escape steps back");
    hand_close(&hand);
    return TEST_PASSED;
}

// The Enter that finishes a club's name is still held as the keyboard closes; it does not choose the name again and
// open the keyboard anew.
int test_app_the_enter_that_names_a_club_closes_its_keyboard(void)
{
    ASSERT(hand_open(&hand), "the app opens on its front menu");
    ASSERT(hand_tap(&hand, "Seurat"), "the front menu offers Clubs");
    ASSERT_STR_EQ("PNB: clubs", hand_screen(&hand), "Clubs is open");
    ASSERT(hand_key(&hand, PHYS_KEY_ENTER), "the club list hands focus to its name");
    ASSERT(hand_key(&hand, PHYS_KEY_ENTER), "Action 1 on the name");
    ASSERT_EQ(1, clubs_menu_is_capturing(&hand.app.menu_data.clubs_menu), "the name takes keys");
    ASSERT(hand_key(&hand, PHYS_KEY_ENTER), "Enter");
    ASSERT_EQ(0, clubs_menu_is_capturing(&hand.app.menu_data.clubs_menu), "Enter finishes the name");
    ASSERT(hand_ticks(&hand, 25), "half a second later");
    ASSERT_EQ(0, clubs_menu_is_capturing(&hand.app.menu_data.clubs_menu), "the keyboard stays closed");
    ASSERT_STR_EQ("PNB: clubs", hand_screen(&hand), "and Clubs stays open");
    hand_close(&hand);
    return TEST_PASSED;
}

// Where the last picture wrote the words that begin with `words`.
static int words_at(const char* words, TextAuditBox* out)
{
    const TextAudit* audit = font_audit();
    for (int i = 0; i < audit->listed; i++) {
        if (strncmp(audit->boxes[i].words, words, strlen(words)) == 0) {
            *out = audit->boxes[i];
            return 1;
        }
    }
    return 0;
}

// The break's card opens during the walk to the dugouts and stays after it, on phones held either way: Skip becomes
// Continue and Pause goes, and the card's words do not move or change size.
int test_app_the_result_card_stays_put_as_its_walk_ends(void)
{
    static const ScreenSurface PHONES[] = {
        {2424, 1080, 2.625f, {40.0f, 0.0f, 0.0f, 0.0f}},
        {1080, 2424, 2.625f, {0.0f, 40.0f, 0.0f, 0.0f}},
        {2280, 930, 3.0f, {0}},
        {1334, 750, 2.0f, {0}},
    };
    for (int p = 0; p < (int)(sizeof(PHONES) / sizeof(PHONES[0])); p++) {
        ASSERT(hand_open_match(&hand, "period-end", PHONES[p]), "the app opens on the period's last out");
        TextAuditBox walk = {0};
        for (int s = 0; s < 40 && !words_at("1. jakso", &walk); s++)
            ASSERT(hand_ticks(&hand, 25), "the walk goes on");
        UiRect way_on;
        ASSERT(walk.x1 > walk.x0 && ui_target_find("Ohita", &way_on), "the card opens while there is Skip");
        for (int s = 0; s < 100 && strcmp(hand_screen(&hand), "PNB: match") == 0; s++)
            ASSERT(hand_ticks(&hand, 25), "the walk goes on");
        ASSERT(hand_ticks(&hand, 2), "the match hands over without a picture");
        ASSERT_STR_EQ("PNB: period-summary", hand_screen(&hand), "the walk over, the card is a screen of its own");
        TextAuditBox after = {0};
        ASSERT(words_at("1. jakso", &after) && ui_target_find("Jatka", &way_on), "with the same words and Continue");
        ASSERT_FLOAT_EQ(walk.x0, after.x0, 0.01f, "which begin where they began");
        ASSERT_FLOAT_EQ(walk.x1, after.x1, 0.01f, "and end where they ended");
        ASSERT_FLOAT_EQ(walk.y0, after.y0, 0.01f, "on the same line");
        hand_close(&hand);
    }
    return TEST_PASSED;
}

static int dump_is_there(void)
{
    struct stat st;
    return stat(HAND_DUMP, &st) == 0;
}

// A broken state is dumped once and marks the match, and play goes on: no pause, and no report fifty times a second.
int test_app_a_broken_state_is_reported_once_and_play_goes_on(void)
{
    const ScreenSurface phone = {2424, 1080, 2.625f, {40.0f, 0.0f, 0.0f, 0.0f}};
    remove(HAND_DUMP);
    ASSERT(hand_open_match(&hand, "super-inning", phone), "the app opens on a match");
    ASSERT(hand.app.state_info.state_fault == 0 && !dump_is_there(), "a sound match has no fault");
    hand.app.rules.half_inning.balls = -1;
    const int began = hand.app.match.return_play.phase_ticks;
    ASSERT(hand_ticks(&hand, 2), "the next tick finds it");
    ASSERT(hand.app.state_info.state_fault == 1 && dump_is_there(), "marked, and dumped");
    remove(HAND_DUMP);
    ASSERT(hand_ticks(&hand, 25), "play goes on");
    ASSERT_STR_EQ("PNB: match", hand_screen(&hand), "with no pause card");
    ASSERT(hand.app.match.return_play.phase_ticks != began, "and the walk-out walks");
    ASSERT_EQ(0, dump_is_there(), "one report is enough");
    hand.app.rules.half_inning.balls = 0;
    hand.app.state_info.change_screen = 1;
    ASSERT(hand_ticks(&hand, 2), "a new half-inning begins");
    ASSERT_EQ(0, hand.app.state_info.state_fault, "with a clean sheet");
    hand_close(&hand);
    state_validator_init(NULL);
    return TEST_PASSED;
}

// Suspending an active human match writes a local recovery snapshot so rebooting the app lands
// straight back on the paused match, and quitting to Main Menu discards the snapshot cleanly.
int test_app_suspends_and_resumes_a_paused_match(void)
{
    const ScreenSurface phone = {2424, 1080, 2.625f, {40.0f, 0.0f, 0.0f, 0.0f}};
    ASSERT(hand_open_match(&hand, "super-inning", phone), "the app opens on a human match");
    // Enable resume as production does (fixture disabled it) and advance into play.
    hand.app.resume_enabled = 1;
    hand.app.rules.half_inning.strikes = 2;
    hand.app.rules.half_inning.balls = 1;
    app_on_suspend(&hand.app);
    ASSERT_EQ(1, hand.app.state_info.paused, "suspending pauses the active match");
    const MatchSession saved_match = hand.app.match;
    const GameRulesState saved_rules = hand.app.rules;
    hand_close(&hand);

    // Rebooting the app with no fixture restores the paused match directly.
    const AppConfig boot = {.seed = 99u, .deck_use = DECK_ALWAYS, .has_language = 1, .language = LANG_FI};
    ASSERT(hand_start(&hand, &boot, phone, FULLSCREEN_NONE), "app reboots cleanly");
    ASSERT_STR_EQ("PNB: pause", hand_screen(&hand), "resumes straight into the paused match");
    ASSERT_EQ(1, hand.app.state_info.paused, "starts paused so nothing moves before the player taps Resume");
    ASSERT(memcmp(&saved_match, &hand.app.match, sizeof(saved_match)) == 0, "MatchSession restored byte-for-byte");
    ASSERT(memcmp(&saved_rules, &hand.app.rules, sizeof(saved_rules)) == 0, "GameRulesState restored byte-for-byte");

    // Quitting to Main Menu clears the snapshot so the next boot opens the Front Menu.
    ASSERT(hand_tap(&hand, "Päävalikko"), "tap Main Menu on pause card");
    ASSERT_STR_EQ("PNB: front", hand_screen(&hand), "returned to front menu");
    hand_close(&hand);

    ASSERT(hand_start(&hand, &boot, phone, FULLSCREEN_NONE), "second reboot");
    ASSERT_STR_EQ("PNB: front", hand_screen(&hand), "snapshot was cleared on quit");
    hand_close(&hand);
    return TEST_PASSED;
}

// Suspending an active Season fixture persists both match state and season reference so rebooting
// restores the paused match with its Season attached, and leaving via the pause card opens the Season Hub.
int test_app_resumes_a_season_fixture_and_returns_to_season_hub(void)
{
    const ScreenSurface phone = {2424, 1080, 2.625f, {40.0f, 0.0f, 0.0f, 0.0f}};
    ASSERT(hand_open_match(&hand, "season-final-super-inning", phone), "opens a Season final fixture");
    ASSERT_NOT_NULL(hand.app.state_info.season, "fixture carries an active Season");
    ASSERT_EQ(1, hand.app.state_info.season_fixture.active, "fixture marks season_fixture active");

    char seasons_dir[PATH_MAX], season_path[PATH_MAX];
    ASSERT_EQ(0, platform_get_profile_seasons_dir(seasons_dir, sizeof(seasons_dir)), "seasons dir resolved");
    ASSERT_EQ(0, platform_ensure_dir(seasons_dir), "seasons dir created");
    ASSERT_EQ(
        0, season_record_path(season_path, sizeof(season_path), hand.app.state_info.season->id), "season path resolved"
    );
    ASSERT_EQ(0, season_save(hand.app.state_info.season, season_path), "season saved to profile");

    hand.app.resume_enabled = 1;
    app_on_suspend(&hand.app);
    hand_close(&hand);

    const AppConfig boot = {.seed = 99u, .deck_use = DECK_ALWAYS, .has_language = 1, .language = LANG_FI};
    ASSERT(hand_start(&hand, &boot, phone, FULLSCREEN_NONE), "app reboots into paused Season match");
    ASSERT_STR_EQ("PNB: pause", hand_screen(&hand), "lands directly on pause card");
    ASSERT_NOT_NULL(hand.app.state_info.season, "reloads the Season from disk");
    ASSERT_EQ(1, hand.app.state_info.season_fixture.active, "restores season_fixture flag");

    ASSERT(hand_tap(&hand, "Sarja"), "tap Season on pause card");
    ASSERT_STR_EQ("PNB: season-hub", hand_screen(&hand), "opens Season Hub cleanly");
    hand_close(&hand);

    ASSERT(hand_start(&hand, &boot, phone, FULLSCREEN_NONE), "next boot after leaving");
    ASSERT_STR_EQ("PNB: front", hand_screen(&hand), "resume snapshot cleared on return to Season");
    hand_close(&hand);
    return TEST_PASSED;
}

// Transitioning from a completed period into the inter-period break saves a break snapshot so closing during
// the period summary or next-period line-up reopens straight onto the period summary without replaying Period 1.
int test_app_resumes_a_period_break_without_replaying_period_one(void)
{
    const ScreenSurface phone = {2424, 1080, 2.625f, {40.0f, 0.0f, 0.0f, 0.0f}};
    ASSERT(hand_open_match(&hand, "period-end", phone), "opens on Period 1's closing walk");
    hand.app.resume_enabled = 1;
    // Wait for the walk-off into dugouts to hand over to the inter-period summary screen.
    for (int s = 0; s < 120 && strcmp(hand_screen(&hand), "PNB: match") == 0; s++)
        ASSERT(hand_ticks(&hand, 25), "period-end walk continues");
    ASSERT(hand_ticks(&hand, 2), "period summary renders");
    ASSERT_STR_EQ("PNB: period-summary", hand_screen(&hand), "reached Period 1 summary card");
    const int saved_period = hand.app.rules.scoreboard.period;

    // Step forward into Period 2's batting order, then close the app as if a phone tab was killed mid-break.
    ASSERT(hand_tap(&hand, "Jatka"), "continue to Period 2 batting order");
    ASSERT_STR_EQ("PNB: batting-order", hand_screen(&hand), "now on Period 2 batting order");
    hand_close(&hand);

    // Rebooting with no fixture lands directly on Period 1's summary card (Period 1 is finished, not replayed).
    const AppConfig boot = {.seed = 99u, .deck_use = DECK_ALWAYS, .has_language = 1, .language = LANG_FI};
    ASSERT(hand_start(&hand, &boot, phone, FULLSCREEN_NONE), "reboot during period break");
    ASSERT_STR_EQ("PNB: period-summary", hand_screen(&hand), "reopens cleanly at the period break card");
    ASSERT_EQ(saved_period, hand.app.rules.scoreboard.period, "period advancement is preserved");

    // Proceeding from the restored card enters Period 2's batting order normally.
    ASSERT(hand_tap(&hand, "Jatka"), "continue from restored period summary");
    ASSERT_STR_EQ("PNB: batting-order", hand_screen(&hand), "enters Period 2 batting order cleanly");
    match_resume_clear();
    hand_close(&hand);
    return TEST_PASSED;
}
