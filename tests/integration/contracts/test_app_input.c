#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "all_contracts.h"
#include "app.h"
#include "clubs_menu.h"
#include "controls_menu.h"
#include "pointer.h"
#include "test_helpers.h"
#include "ui_draw.h"

// The whole app, headless, driven through its host edge as a window drives it: a key is held for a few ticks and
// latched as raw input on the tick it goes down, and a finger presses a control by what it says. What lives between
// the host and the screens (the bindings, the seats, the deck, the keys a field took) is held here and nowhere else
// below the screen matrix.

#define HAND_TICK_MS 20u
#define HAND_HOME "/tmp/pnb_test_app_home"

typedef struct {
    AppContext app;
    unsigned int now_ms;
    unsigned char keys_down[PHYS_KEY_COUNT];
    PhysicalKey pressed;
    PointerContacts fingers;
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

// The app opened on its front menu, in Finnish, on a 1080p desktop, under a home of its own.
static int hand_open(Hand* h)
{
    const char* prev = getenv("HOME");
    hand_had_home = prev != NULL;
    if (prev) snprintf(hand_prev_home, sizeof(hand_prev_home), "%s", prev);
    mkdir(HAND_HOME, 0755);
    setenv("HOME", HAND_HOME, 1);

    AppConfig config = {0};
    config.seed = 7u;
    config.deck_use = DECK_NEVER;
    config.has_language = 1;
    config.language = LANG_FI;
    const ScreenSurface surface = {.width_px = 1920, .height_px = 1080, .px_per_reference = 1.0f};
    memset(h, 0, sizeof(*h));
    if (app_init_core(&h->app, &config, surface) != 0 || app_init_game(&h->app, &config) != 0) return 0;
    // A few ticks to settle and draw, as a window's first frames do.
    return hand_ticks(h, 10) && strcmp(hand_screen(h), "PNB: front") == 0;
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
