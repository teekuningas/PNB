#ifndef TOUCH_DECK_H
#define TOUCH_DECK_H

// The controls drawn over the picture for a hand that holds the screen: a direction pad under the left thumb, the
// actions under the right, and two small buttons in the corner. Pure and GL-free but for its picture. What a control
// does now is an offer; where it stands is a layout, which never moves with the offer, so a thumb finds it without
// looking; and one step turns the fingers on the screen into the same logical keys a gamepad gives.
//
// The one rule of gestures: a finger holds the control it landed on. A control that goes away, or becomes another (the
// action and the walk's skip share a place), ends the hold without a release, and the finger does nothing until it
// lifts.

#include "i18n.h"
#include "key_states.h"
#include "pointer_state.h"
#include "ui_layout.h"

// What the hands on the controls can do now, as the app sees the screen shown.
typedef enum {
    APP_UI_CTX_MENU = 0,
    APP_UI_CTX_HUTUNKEITTO_GRIP = 1,
    APP_UI_CTX_HUTUNKEITTO_CHOICE = 2,
    APP_UI_CTX_BATTING = 3,
    APP_UI_CTX_BATTING_SELECT = 4,
    APP_UI_CTX_BATTING_WALK = 5,
    APP_UI_CTX_FIELDING_PITCH = 6,
    APP_UI_CTX_FIELDING_THROW = 7,
    APP_UI_CTX_FIELDING_CHASE = 8,
    APP_UI_CTX_WATCHING = 9,
    APP_UI_CTX_PAUSED = 10,
    APP_UI_CTX_FIELDING_DROP = 11,
    APP_UI_CTX_RETURN = 12,
} AppUiContext;

typedef enum {
    DECK_NONE = 0,
    DECK_PAD,
    DECK_ACTION, // Action 1
    DECK_SKIP, // Action 1 on a walk, in the action's place: a control of its own, so no hold carries over
    DECK_SECOND, // Action 2
    DECK_AIM_LEFT,
    DECK_AIM_RIGHT,
    DECK_PAUSE,
    DECK_FULLSCREEN, // the host's to act on, inside the finger's own event; it presses no key
    DECK_CONTROL_COUNT,
} DeckControl;

typedef struct {
    unsigned char shown[DECK_CONTROL_COUNT];
    StringId label[DECK_CONTROL_COUNT]; // STR_COUNT for a control that wears a sign instead of a word
    int eight_way; // the pad gives diagonals, except while the action is held: a throw names one base
} DeckOffer;

typedef struct {
    UiRect control[DECK_CONTROL_COUNT];
    float gap; // between a cluster and the edge or the next thing
    UiRect left; // the room each thumb's cluster takes
    UiRect right;
    UiRect corner; // the room the corner buttons take
    UiRect aim_caption; // the aim's name over its two buttons
} DeckLayout;

// One finger, from its landing to its lifting.
typedef struct {
    int finger; // its PointerContact id; 0 when this place is free
    DeckControl control; // DECK_NONE: it landed on the screen, or what it held went away
    int on_screen; // it is the screen's pointer
    unsigned int keys; // the keys it held on the last tick, one bit each
} DeckHold;

typedef struct {
    DeckHold hold[POINTER_CONTACTS_MAX];
} TouchDeck;

// The deck's keys for one tick: held, and forgotten (a hold that ended without a release).
typedef struct {
    unsigned char down[KEY_COUNT];
    unsigned char cancelled[KEY_COUNT];
} DeckKeys;

// The deck as one picture shows it: what it offers, where that stands, and what the fingers hold.
typedef struct {
    DeckOffer offer;
    DeckLayout layout;
    TouchDeck held;
} DeckPicture;

DeckOffer touch_deck_offer(AppUiContext context, int fullscreen_available);
// How brightly the fullscreen button asks to be pressed, `seconds` into the game: two slow pulses every half minute.
float touch_deck_nudge(double seconds);
int touch_deck_is_empty(const DeckOffer* offer);
// The corner is the fullscreen button's where the host can give one, and Pause stands beside it; else it is Pause's.
DeckLayout touch_deck_layout(const UiFrame* ui, int fullscreen_available);

// The hit area of one control, matching touch_deck_step (visual rect for a mouse, slack-padded for a finger).
UiRect touch_deck_control_hit_rect(const DeckOffer* offer, const DeckLayout* layout, DeckControl control, int touch);

// The room a card at the top has beside or beneath the corner buttons.
UiFrame touch_deck_clear_of_corner(const UiFrame* ui, const DeckLayout* layout);
// The part of the picture a 3D view is composed for: all of it where the thumbs stand in its corners, and what is above
// them where they fill its breadth.
UiRect touch_deck_view(const UiFrame* ui, const DeckLayout* layout);
// Whether what stands between the thumbs is wide enough to use.
int touch_deck_leaves_middle(const DeckLayout* layout);

// One tick. A finger that lands off the deck becomes the screen's pointer, one at a time: its events replace `pointer`.
DeckKeys touch_deck_step(
    TouchDeck* deck, const DeckOffer* offer, const DeckLayout* layout, const ScreenGeometry* screen,
    const PointerContacts* fingers, PointerInputBuffer* pointer
);

// Whether a finger holds `control` now, for its picture.
int touch_deck_holds(const TouchDeck* deck, DeckControl control);
// The keys the pad's finger holds now, as KEY_UP..KEY_RIGHT bits.
int touch_deck_pad_points(const TouchDeck* deck, int key);

// Drawn before what stands on it (touch_deck_draw.c, the one part that is not pure).
// `fullscreen_on` switches the fullscreen icon from outward (enter) to inward (exit); `nudge` lights it from 0 to 1.
void touch_deck_draw(const DeckPicture* deck, const UiFrame* ui, int fullscreen_on, float nudge, Language lang);
// Standalone fullscreen toggle for screens without a full touch deck (Pause, menus, desktop web).
void touch_deck_draw_fullscreen_button(UiRect r, int held, int fullscreen_on, float nudge);

#endif /* TOUCH_DECK_H */
