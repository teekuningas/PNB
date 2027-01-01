#include "test_helpers.h"
#include "all_unit.h"
#include "hud_layout.h"
#include "pointer.h"
#include "touch_deck.h"

#include <math.h>
#include <string.h>

// Screens held in the hand, both ways: a Pixel 9a with its camera hole, a phone in browser bars, a small phone, a
// tablet.
static const ScreenSurface HANDS[] = {
    {2424, 1080, 2.625f, {40.0f, 0.0f, 0.0f, 0.0f}},
    {1080, 2424, 2.625f, {0.0f, 40.0f, 0.0f, 0.0f}},
    {2280, 930, 3.0f, {0}},
    {1080, 1800, 3.0f, {0}},
    {1334, 750, 2.0f, {0}},
    {750, 1334, 2.0f, {0}},
    {2112, 1320, 1.65f, {0}},
    {1320, 2112, 1.65f, {0}},
};
#define HAND_COUNT (int)(sizeof(HANDS) / sizeof(HANDS[0]))

static const AppUiContext PLAY[] = {
    APP_UI_CTX_BATTING,        APP_UI_CTX_BATTING_SELECT, APP_UI_CTX_BATTING_WALK,
    APP_UI_CTX_FIELDING_PITCH, APP_UI_CTX_FIELDING_THROW, APP_UI_CTX_FIELDING_DROP,
};
#define PLAY_COUNT (int)(sizeof(PLAY) / sizeof(PLAY[0]))

typedef struct {
    ScreenGeometry screen;
    UiFrame ui;
    DeckLayout layout;
    TouchDeck deck;
    PointerContacts fingers;
    PointerInputBuffer pointer;
} Hand;

static Hand hand_on(ScreenSurface surface)
{
    Hand h;
    memset(&h, 0, sizeof(h));
    const ScreenGeometry design = screen_geometry(surface);
    h.screen = screen_readable(&design, ui_least_unit(UI_POINTER_COARSE));
    h.ui = ui_frame(&h.screen, UI_POINTER_COARSE);
    h.layout = touch_deck_layout(&h.ui, 1);
    return h;
}

static void norm_of(const Hand* h, float x, float y, float* nx, float* ny)
{
    screen_frame_to_point(&h->screen, x, y, nx, ny);
}

// A finger on a control, `dx` and `dy` of its half size from its middle.
static void press(Hand* h, int id, DeckControl control, float dx, float dy)
{
    const UiRect r = h->layout.control[control];
    float nx, ny;
    norm_of(h, r.x + 0.5f * r.w * (1.0f + dx), r.y + 0.5f * r.h * (1.0f + dy), &nx, &ny);
    pointer_contact_press(&h->fingers, id, nx, ny);
}

static void slide(Hand* h, int id, DeckControl control, float dx, float dy)
{
    const UiRect r = h->layout.control[control];
    float nx, ny;
    norm_of(h, r.x + 0.5f * r.w * (1.0f + dx), r.y + 0.5f * r.h * (1.0f + dy), &nx, &ny);
    pointer_contact_move(&h->fingers, id, nx, ny);
}

static void lift(Hand* h, int id)
{
    for (int i = 0; i < POINTER_CONTACTS_MAX; i++) {
        const PointerContact* c = &h->fingers.contact[i];
        if (c->id == id) pointer_contact_release(&h->fingers, id, c->events.norm_x, c->events.norm_y);
    }
}

static DeckKeys tick(Hand* h, AppUiContext context)
{
    const DeckOffer offer = touch_deck_offer(context, 1);
    const PointerContacts taken = pointer_contacts_take(&h->fingers);
    h->pointer = (PointerInputBuffer){0};
    return touch_deck_step(&h->deck, &offer, &h->layout, &h->screen, &taken, &h->pointer);
}

static int only(const unsigned char keys[KEY_COUNT], unsigned int wanted)
{
    for (int k = 0; k < KEY_COUNT; k++) {
        if ((keys[k] != 0) != ((wanted >> k & 1u) != 0u)) return 0;
    }
    return 1;
}
#define BIT(key) (1u << (key))

int test_deck_offers_what_the_moment_allows(void)
{
    for (int i = 0; i < PLAY_COUNT; i++) {
        const DeckOffer offer = touch_deck_offer(PLAY[i], 0);
        ASSERT(offer.shown[DECK_PAD] && offer.shown[DECK_ACTION] && offer.shown[DECK_PAUSE], "play has pad and action");
        ASSERT(offer.label[DECK_ACTION] != STR_COUNT, "the action says what it does");
        ASSERT_EQ(
            offer.shown[DECK_SECOND], offer.label[DECK_SECOND] != STR_COUNT, "a second choice says so or is not there"
        );
        ASSERT_EQ(0, offer.shown[DECK_SKIP], "nothing is skipped in play");
        ASSERT_EQ(PLAY[i] == APP_UI_CTX_BATTING, offer.shown[DECK_AIM_LEFT], "only a batter at the plate aims");
        ASSERT_EQ(0, offer.shown[DECK_FULLSCREEN], "a host with no fullscreen gets no button");
    }
    const DeckOffer leave = touch_deck_offer(APP_UI_CTX_FIELDING_LEAVE, 1);
    ASSERT(
        leave.shown[DECK_PAD] && !leave.pad_rests && leave.shown[DECK_ACTION] &&
            leave.label[DECK_ACTION] == STR_DECK_LEAVE,
        "airborne hit offers Leave action alongside active pad for preemptive throw chords"
    );
    const DeckOffer chase = touch_deck_offer(APP_UI_CTX_FIELDING_CHASE, 1);
    ASSERT(
        chase.shown[DECK_PAD] && !chase.pad_rests && chase.shown[DECK_ACTION] &&
            chase.label[DECK_ACTION] == STR_DECK_THROW && chase.eight_way,
        "loose ball keeps pad and Throw action active for preemptive throws"
    );
    const DeckOffer walk = touch_deck_offer(APP_UI_CTX_RETURN, 1);
    ASSERT(walk.shown[DECK_SKIP] && !walk.shown[DECK_PAD] && !walk.shown[DECK_ACTION], "a walk has its skip alone");
    const DeckOffer watching = touch_deck_offer(APP_UI_CTX_WATCHING, 1);
    ASSERT(
        watching.shown[DECK_PAUSE] && watching.shown[DECK_FULLSCREEN] && !watching.shown[DECK_PAD], "a watcher pauses"
    );
    const AppUiContext screens[] = {APP_UI_CTX_MENU, APP_UI_CTX_PAUSED};
    for (int i = 0; i < 2; i++) {
        const DeckOffer none = touch_deck_offer(screens[i], 1);
        ASSERT_EQ(1, touch_deck_is_empty(&none), "a screen with its own buttons needs no deck");
    }
    const AppUiContext toss_screens[] = {APP_UI_CTX_HUTUNKEITTO_GRIP, APP_UI_CTX_HUTUNKEITTO_CHOICE};
    for (int i = 0; i < 2; i++) {
        const DeckOffer toss = touch_deck_offer(toss_screens[i], 1);
        ASSERT(
            toss.shown[DECK_PAUSE] && toss.shown[DECK_FULLSCREEN] && !toss.shown[DECK_PAD] && !toss.shown[DECK_ACTION],
            "hutunkeitto offers corner Pause and Fullscreen without a gameplay pad"
        );
    }
    return TEST_PASSED;
}

static int inside(UiRect r, UiRect room)
{
    const float e = 0.01f;
    return r.x >= room.x - e && r.y >= room.y - e && r.x + r.w <= room.x + room.w + e &&
           r.y + r.h <= room.y + room.h + e;
}

static int overlap(UiRect a, UiRect b)
{
    if (a.w <= 0.0f || a.h <= 0.0f || b.w <= 0.0f || b.h <= 0.0f) return 0;
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

int test_deck_controls_fit_a_finger_on_every_hand_held_screen(void)
{
    for (int s = 0; s < HAND_COUNT; s++) {
        const Hand h = hand_on(HANDS[s]);
        for (int c = DECK_NONE + 1; c < DECK_CONTROL_COUNT; c++) {
            const UiRect r = h.layout.control[c];
            ASSERT(fminf(r.w, r.h) * h.screen.reference_per_unit >= 44.0f, "every control is a finger's size");
            ASSERT(inside(r, h.ui.safe), "and clear of what the device covers");
        }
        for (int i = 0; i < PLAY_COUNT; i++) {
            const DeckOffer offer = touch_deck_offer(PLAY[i], 1);
            for (int a = 1; a < DECK_CONTROL_COUNT; a++) {
                for (int b = a + 1; b < DECK_CONTROL_COUNT; b++) {
                    if (!offer.shown[a] || !offer.shown[b]) continue;
                    ASSERT(!overlap(h.layout.control[a], h.layout.control[b]), "no control covers another");
                }
            }
        }
        UiFrame in_match = h.ui;
        in_match.corner = h.layout.corner;
        const UiRect card = ui_result_card_rect(&in_match, 200.0f);
        ASSERT(
            inside(card, h.ui.safe) && !overlap(card, h.layout.corner), "a result's card keeps off the corner buttons"
        );
        const DeckLayout no_fullscreen = touch_deck_layout(&h.ui, 0);
        ASSERT(
            no_fullscreen.control[DECK_PAUSE].x == h.layout.control[DECK_FULLSCREEN].x,
            "with no fullscreen to offer, the corner is Pause's"
        );
        const UiRect view = touch_deck_view(&h.ui, &h.layout);
        const int upright = HANDS[s].height_px > HANDS[s].width_px;
        if (!upright) ASSERT_FLOAT_EQ(h.ui.rect.h, view.h, 1e-3f, "sideways, the view is the whole picture");
        if (h.ui.rect.w < 700.0f) ASSERT(view.y + view.h <= h.layout.left.y, "upright, it is what the thumbs leave");
    }
    return TEST_PASSED;
}

int test_deck_a_finger_holds_what_it_pressed(void)
{
    Hand h = hand_on(HANDS[0]);

    // Press, hold, lift: a level while it is held, and gone without a word of cancelling.
    press(&h, 7, DECK_ACTION, 0.0f, 0.0f);
    DeckKeys keys = tick(&h, APP_UI_CTX_BATTING);
    ASSERT(only(keys.down, BIT(KEY_2)), "a finger on the action holds Action 1");
    ASSERT_EQ(1, touch_deck_holds(&h.deck, DECK_ACTION), "and the picture knows");
    keys = tick(&h, APP_UI_CTX_BATTING);
    ASSERT(only(keys.down, BIT(KEY_2)), "for as long as it stays");
    lift(&h, 7);
    keys = tick(&h, APP_UI_CTX_BATTING);
    ASSERT(only(keys.down, 0u) && only(keys.cancelled, 0u), "lifting is a release, not a cancelled hold");

    // A tap shorter than a tick is held for one.
    press(&h, 8, DECK_SECOND, 0.0f, 0.0f);
    lift(&h, 8);
    keys = tick(&h, APP_UI_CTX_BATTING);
    ASSERT(only(keys.down, BIT(KEY_1)), "a quick tap is held for one tick");
    keys = tick(&h, APP_UI_CTX_BATTING);
    ASSERT(only(keys.down, 0u) && only(keys.cancelled, 0u), "and then released");

    // A finger that slides off a button still holds it, and one that slides onto a button does not press it.
    press(&h, 9, DECK_ACTION, 0.0f, 0.0f);
    tick(&h, APP_UI_CTX_BATTING);
    slide(&h, 9, DECK_PAD, 0.0f, -0.6f);
    keys = tick(&h, APP_UI_CTX_BATTING);
    ASSERT(only(keys.down, BIT(KEY_2)), "a finger keeps its control wherever it goes");

    // The control becomes another under the finger: the walk's skip takes the action's place.
    keys = tick(&h, APP_UI_CTX_RETURN);
    ASSERT(only(keys.down, 0u), "a held swing never presses the skip that took its place");
    ASSERT(only(keys.cancelled, BIT(KEY_2)), "and ends without a release");
    keys = tick(&h, APP_UI_CTX_BATTING);
    ASSERT(only(keys.down, 0u) && only(keys.cancelled, 0u), "the finger does nothing when the action is back");
    lift(&h, 9);
    tick(&h, APP_UI_CTX_BATTING);
    press(&h, 10, DECK_ACTION, 0.0f, 0.0f);
    keys = tick(&h, APP_UI_CTX_BATTING);
    ASSERT(only(keys.down, BIT(KEY_2)), "until it lifts and lands again");

    // The page takes a finger away: no release.
    pointer_contact_cancel(&h.fingers, 10);
    keys = tick(&h, APP_UI_CTX_BATTING);
    ASSERT(only(keys.down, 0u) && only(keys.cancelled, BIT(KEY_2)), "a cancelled finger releases nothing");

    // Two fingers on the two aims, then one key held by two fingers: it goes up with the last.
    press(&h, 11, DECK_AIM_LEFT, 0.0f, 0.0f);
    press(&h, 12, DECK_AIM_LEFT, 0.3f, 0.0f);
    tick(&h, APP_UI_CTX_BATTING);
    pointer_contact_cancel(&h.fingers, 11);
    keys = tick(&h, APP_UI_CTX_BATTING);
    // Preemptive throw holds survive loose-ball -> ball-in-hand transitions without dropping either thumb.
    press(&h, 13, DECK_PAD, 0.7f, 0.0f);
    press(&h, 14, DECK_ACTION, 0.0f, 0.0f);
    keys = tick(&h, APP_UI_CTX_FIELDING_CHASE);
    ASSERT(only(keys.down, BIT(KEY_RIGHT) | BIT(KEY_2)), "preemptive throw chord registers while ball is in flight");
    keys = tick(&h, APP_UI_CTX_FIELDING_THROW);
    ASSERT(
        only(keys.down, BIT(KEY_RIGHT) | BIT(KEY_2)) && only(keys.cancelled, 0u),
        "both thumbs stay held without cancellation when the ball is caught"
    );
    keys = tick(&h, APP_UI_CTX_FIELDING_LEAVE);
    ASSERT(
        only(keys.down, BIT(KEY_RIGHT) | BIT(KEY_2)) && only(keys.cancelled, 0u),
        "preemptive throw chord also survives airborne-hit Leave context"
    );
    lift(&h, 13);
    lift(&h, 14);
    tick(&h, APP_UI_CTX_FIELDING_THROW);
    return TEST_PASSED;
}

int test_deck_pad_points_at_bases_and_runs_eight_ways(void)
{
    Hand h = hand_on(HANDS[1]);
    static const struct {
        float x;
        float y;
        unsigned int four;
        unsigned int eight;
    } AT[] = {
        {0.0f, -0.7f, BIT(KEY_UP), BIT(KEY_UP)},
        {0.0f, 0.7f, BIT(KEY_DOWN), BIT(KEY_DOWN)},
        {-0.7f, 0.0f, BIT(KEY_LEFT), BIT(KEY_LEFT)},
        {0.7f, 0.0f, BIT(KEY_RIGHT), BIT(KEY_RIGHT)},
        {0.6f, -0.5f, BIT(KEY_RIGHT), BIT(KEY_RIGHT) | BIT(KEY_UP)},
        {-0.5f, 0.6f, BIT(KEY_DOWN), BIT(KEY_DOWN) | BIT(KEY_LEFT)},
        {0.05f, 0.05f, 0u, 0u},
    };
    for (size_t i = 0; i < sizeof(AT) / sizeof(AT[0]); i++) {
        press(&h, 1, DECK_PAD, AT[i].x, AT[i].y);
        ASSERT(only(tick(&h, APP_UI_CTX_BATTING).down, AT[i].four), "a batter's pad names one base");
        ASSERT(only(tick(&h, APP_UI_CTX_FIELDING_THROW).down, AT[i].eight), "a ball-holder's pad has diagonals");
        lift(&h, 1);
        tick(&h, APP_UI_CTX_FIELDING_THROW);
    }

    // Sliding round the pad lets go of one way as it takes the next, and that is a release.
    press(&h, 1, DECK_PAD, 0.0f, -0.7f);
    tick(&h, APP_UI_CTX_FIELDING_THROW);
    slide(&h, 1, DECK_PAD, 0.7f, 0.0f);
    DeckKeys keys = tick(&h, APP_UI_CTX_FIELDING_THROW);
    ASSERT(only(keys.down, BIT(KEY_RIGHT)) && only(keys.cancelled, 0u), "a slide turns without cancelling");

    // While the action is held the pad names one base, up to and on the tick the throw is let go.
    slide(&h, 1, DECK_PAD, 0.6f, -0.5f);
    ASSERT(only(tick(&h, APP_UI_CTX_FIELDING_THROW).down, BIT(KEY_RIGHT) | BIT(KEY_UP)), "running, a diagonal");
    press(&h, 2, DECK_ACTION, 0.0f, 0.0f);
    ASSERT(only(tick(&h, APP_UI_CTX_FIELDING_THROW).down, BIT(KEY_RIGHT) | BIT(KEY_2)), "throwing, one base");
    lift(&h, 2);
    ASSERT(only(tick(&h, APP_UI_CTX_FIELDING_THROW).down, BIT(KEY_RIGHT)), "still one base as the throw is let go");
    ASSERT(only(tick(&h, APP_UI_CTX_FIELDING_THROW).down, BIT(KEY_RIGHT) | BIT(KEY_UP)), "then a diagonal again");
    return TEST_PASSED;
}

int test_deck_leaves_other_fingers_to_the_screen(void)
{
    Hand h = hand_on(HANDS[0]);
    // The middle of the picture is the screen's: one finger at a time, and a thumb on the deck does not take it away.
    press(&h, 1, DECK_PAD, 0.0f, -0.7f);
    pointer_contact_press(&h.fingers, 2, 0.5f, 0.4f);
    pointer_contact_press(&h.fingers, 3, 0.6f, 0.4f);
    DeckKeys keys = tick(&h, APP_UI_CTX_BATTING);
    ASSERT(only(keys.down, BIT(KEY_UP)), "the thumb holds the pad");
    ASSERT(h.pointer.latched_press && h.pointer.norm_x == 0.5f, "the first finger beside it points at the screen");
    pointer_contact_release(&h.fingers, 2, 0.5f, 0.4f);
    tick(&h, APP_UI_CTX_BATTING);
    ASSERT(h.pointer.latched_release && h.pointer.kind == POINTER_KIND_TOUCH, "and its lifting is heard");
    tick(&h, APP_UI_CTX_BATTING);
    ASSERT_EQ(0, h.pointer.has_position, "a finger that landed second never becomes the pointer");

    // With nothing offered every finger is the screen's, wherever the deck would stand.
    h = hand_on(HANDS[0]);
    press(&h, 1, DECK_ACTION, 0.0f, 0.0f);
    keys = tick(&h, APP_UI_CTX_MENU);
    ASSERT(only(keys.down, 0u) && h.pointer.latched_press, "a menu hears a finger where the action would be");

    // More fingers than there are places: the last is not heard, and nothing else is disturbed.
    PointerContacts many = {0};
    for (int id = 1; id <= POINTER_CONTACTS_MAX + 1; id++)
        pointer_contact_press(&many, id, 0.5f, 0.5f);
    const PointerContacts taken = pointer_contacts_take(&many);
    ASSERT_EQ(POINTER_CONTACTS_MAX, taken.contact[POINTER_CONTACTS_MAX - 1].id, "eight fingers have a place");
    return TEST_PASSED;
}

int test_hud_layout_keeps_every_figure_clear_on_every_screen(void)
{
    // A 1080p desktop: universal 2-row Evening-Glass scorebug, shared batter/decision slot beneath it, referee word in
    // the clear sky beside it, floating timing ribbon bottom-center, and independent base diamond bottom-right.
    const ScreenGeometry desk = screen_geometry((ScreenSurface){1920, 1080, 1.0f, {0}});
    const HudSpace at_desk = {.frame = ui_frame(&desk, UI_POINTER_FINE)};
    const HudLayout d = hud_layout(&at_desk);
    ASSERT(
        d.score.x == 20.0f && d.score.y == 16.0f && d.score.w == 476.0f && d.score.h == 76.0f && !d.score_stacked,
        "desktop scorebug"
    );
    ASSERT(d.batter.x == d.score.x && d.batter.w == d.score.w && d.batter.h == 36.0f, "desktop batter matches score");
    ASSERT(d.banner.x == d.score.x && d.banner.w == d.score.w && d.banner.h == 108.0f, "desktop unified choice");
    ASSERT(d.word.y == d.score.y && d.word.x >= d.score.x + d.score.w, "desktop referee word in sky beside score");
    ASSERT(d.word_beside.x == d.word.x && d.word_beside.y == d.word.y, "choice beneath score leaves sky word clear");
    ASSERT(d.bases.x == 1748.0f && d.bases.y == 964.0f && d.bases.w == 152.0f && d.bases.h == 96.0f, "desktop bases");
    ASSERT(d.meters.w == 600.0f && d.meters.h == 80.0f && !overlap(d.meters, d.bases), "desktop meters clear of bases");
    const UiRect pause_card = hud_pause_card(&at_desk.frame);
    const UiRect resume = hud_pause_item(&at_desk.frame, 0);
    const UiRect leave = hud_pause_item(&at_desk.frame, 1);
    ASSERT(
        inside(pause_card, at_desk.frame.safe) && inside(resume, pause_card) && inside(leave, pause_card) &&
            !overlap(resume, leave),
        "desktop pause card"
    );

    // Long team names ("W" * 18) wrap the scorebug cleanly to three rows on desktop and narrow screens alike.
    const HudSpace wide_names = {.frame = ui_frame(&desk, UI_POINTER_FINE), .score_team_need = 420.0f};
    const HudLayout dw = hud_layout(&wide_names);
    ASSERT(dw.score_stacked == 1 && dw.score.h == 108.0f, "long names wrap scorebug to three rows");
    ASSERT(dw.batter.y == dw.score.y + dw.score.h + 6.0f && dw.batter.w == dw.score.w, "batter tracks 3-row scorebug");

    // Every other window and every hand: inside the safe area, clear of each other and of the thumbs — both for normal
    // names (2 rows) and for worst-case 18-character names (3 rows).
    const ScreenSurface windows[] = {
        {1366, 768, 1.0f, {0}}, {2560, 1080, 1.0f, {0}}, {1024, 768, 1.0f, {0}},
        {800, 600, 1.0f, {0}},  {600, 900, 1.0f, {0}},
    };
    const int window_count = (int)(sizeof(windows) / sizeof(windows[0]));
    const AppUiContext moments[] = {
        APP_UI_CTX_BATTING, APP_UI_CTX_BATTING_SELECT, APP_UI_CTX_FIELDING_CHASE, APP_UI_CTX_RETURN, APP_UI_CTX_WATCHING
    };
    const float team_needs[2] = {0.0f, 420.0f};
    for (int s = 0; s < window_count + HAND_COUNT; s++) {
        const int in_hand = s >= window_count;
        const ScreenGeometry design = screen_geometry(in_hand ? HANDS[s - window_count] : windows[s]);
        const UiPointerPrecision pointer = in_hand ? UI_POINTER_COARSE : UI_POINTER_FINE;
        const ScreenGeometry screen = screen_readable(&design, ui_least_unit(pointer));
        for (int n = 0; n < 2; n++) {
            for (int m = 0; m < 5; m++) {
                DeckPicture deck = {0};
                HudSpace space = {
                    .frame = ui_frame(&screen, pointer),
                    .fullscreen_available = 1,
                    .score_team_need = team_needs[n],
                };
                if (in_hand) {
                    deck.offer = touch_deck_offer(moments[m], 1);
                    deck.layout = touch_deck_layout(&space.frame, 1);
                    space.deck = &deck;
                }
                const HudLayout at = hud_layout(&space);
                const int deck_choice = hud_deck_carries_choice(&space);
                ASSERT_EQ(
                    in_hand && moments[m] == APP_UI_CTX_BATTING_SELECT, deck_choice, "only choice offers live on deck"
                );
                ASSERT_EQ(
                    in_hand && moments[m] == APP_UI_CTX_RETURN, hud_deck_carries_skip(&space),
                    "only walk skip lives on deck"
                );
                if (n == 1) ASSERT_EQ(1, at.score_stacked, "worst-case long names wrap to 3 rows");

                // Normal play: scorebug, batter strip, timing ribbon(s), base diamond, and word below/beside batter.
                const UiRect play_cards[] = {at.score, at.batter, at.meters, at.bases, at.word};
                for (int a = 0; a < 5; a++) {
                    if (play_cards[a].h <= 0.0f) continue;
                    ASSERT(inside(play_cards[a], space.frame.safe), "every play card is inside safe");
                    for (int b = a + 1; b < 5; b++) {
                        if (play_cards[b].h <= 0.0f) continue;
                        ASSERT(!overlap(play_cards[a], play_cards[b]), "no play card covers another");
                    }
                    for (int c = 1; in_hand && c < DECK_CONTROL_COUNT; c++) {
                        if (deck.offer.shown[c])
                            ASSERT(!overlap(play_cards[a], deck.layout.control[c]), "nor a thumb's control");
                    }
                    if (in_hand && moments[m] == APP_UI_CTX_BATTING) {
                        ASSERT(!overlap(play_cards[a], deck.layout.right), "nor the aim caption above the right thumb");
                    }
                    if (in_hand) {
                        ASSERT(!overlap(play_cards[a], deck.layout.corner), "nor the top-right corner buttons");
                    }
                }

                // Decision open (choice replaces batter strip in the exact same slot; on touch, a choice only opens
                // while the deck offers its buttons or when watching without a pad).
                if (!in_hand || deck_choice || moments[m] == APP_UI_CTX_WATCHING) {
                    const UiRect choice = deck_choice ? at.banner_line : at.banner;
                    const UiRect choice_cards[] = {at.score, choice, at.meters, at.bases, at.word_beside};
                    for (int a = 0; a < 5; a++) {
                        if (choice_cards[a].h <= 0.0f) continue;
                        ASSERT(inside(choice_cards[a], space.frame.safe), "every choice card is inside safe");
                        for (int b = a + 1; b < 5; b++) {
                            if (choice_cards[b].h <= 0.0f) continue;
                            ASSERT(!overlap(choice_cards[a], choice_cards[b]), "no choice card covers another");
                        }
                        for (int c = 1; in_hand && c < DECK_CONTROL_COUNT; c++) {
                            if (deck.offer.shown[c])
                                ASSERT(
                                    !overlap(choice_cards[a], deck.layout.control[c]), "choice clears thumb controls"
                                );
                        }
                    }
                }

                // One place for every word of a moment, on a walk too, where the diamond is away.
                HudSpace in_play = space;
                DeckPicture playing = deck;
                if (in_hand) {
                    playing.offer = touch_deck_offer(APP_UI_CTX_BATTING, 1);
                    in_play.deck = &playing;
                }
                if (at.word.y > at.score.y) {
                    ASSERT_FLOAT_EQ(hud_layout(&in_play).word.y, at.word.y, 1e-3f, "a word stands where words stand");
                }
                ASSERT(inside(at.word, space.frame.safe) && !overlap(at.word, at.score), "word is clear of score");
                if (at.bases.h > 0.0f) ASSERT(!overlap(at.word, at.bases), "word is clear of bases");

                if (!in_hand) {
                    const UiRect fs = touch_deck_layout(&space.frame, 1).control[DECK_FULLSCREEN];
                    ASSERT(
                        inside(at.skip, space.frame.safe) && !overlap(at.skip, at.score), "Skip is clear of the score"
                    );
                    ASSERT(!overlap(at.skip, fs), "desktop Skip clears the fullscreen corner button");
                    ASSERT(!overlap(at.skip, at.word), "and the referee's word");
                    const UiRect way_on = ui_way_on_rect(&space.frame);
                    ASSERT(at.skip.x == way_on.x && at.skip.y == way_on.y, "Skip stands where every way on does");
                    ASSERT(inside(hud_choice_button(&space, &at, 1), at.banner), "the answers stand on their card");
                }
                const int meters_needed = !in_hand || moments[m] != APP_UI_CTX_RETURN;
                if (meters_needed) ASSERT(at.meters.w >= 200.0f, "a meter long enough to time by");
            }
        }
        UiFrame ui = ui_frame(&screen, pointer);
        ui.corner = touch_deck_layout(&ui, 1).control[DECK_FULLSCREEN];
        const UiRect pcard = hud_pause_card(&ui);
        ASSERT(inside(pcard, ui.safe), "the pause card fits");
        ASSERT(!overlap(pcard, ui.corner), "the pause card clears the corner button");
        ASSERT(inside(hud_pause_item(&ui, 1), pcard), "with its ways out on it");

        // Fullscreen hit rect on touch matches touch_deck_step's slack and stops at midpoint to Pause.
        Hand h = hand_on(in_hand ? HANDS[s - window_count] : windows[s]);
        const DeckOffer offer = touch_deck_offer(APP_UI_CTX_BATTING, 1);
        const UiRect hit_touch = touch_deck_control_hit_rect(&offer, &h.layout, DECK_FULLSCREEN, 1);
        const UiRect hit_mouse = touch_deck_control_hit_rect(&offer, &h.layout, DECK_FULLSCREEN, 0);
        ASSERT_FLOAT_EQ(h.layout.control[DECK_FULLSCREEN].w, hit_mouse.w, 1e-3f, "mouse hit matches visual rect");
        ASSERT(hit_touch.w > hit_mouse.w, "touch hit includes slack");
        ASSERT(
            hit_touch.x >= h.layout.control[DECK_PAUSE].x + h.layout.control[DECK_PAUSE].w,
            "touch fullscreen slack never crosses onto Pause"
        );
        // Pressing just inside touch hit rect (outside visual rect) holds DECK_FULLSCREEN in touch_deck_step.
        float nx, ny;
        norm_of(&h, hit_touch.x + 1.0f, hit_touch.y + hit_touch.h - 2.0f, &nx, &ny);
        pointer_contact_press(&h.fingers, 7, nx, ny);
        tick(&h, APP_UI_CTX_BATTING);
        ASSERT_EQ(1, touch_deck_holds(&h.deck, DECK_FULLSCREEN), "slack-edge press holds fullscreen in C too");
        lift(&h, 7);
        tick(&h, APP_UI_CTX_BATTING);
    }
    return TEST_PASSED;
}
