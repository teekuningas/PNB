#ifndef HUD_LAYOUT_H
#define HUD_LAYOUT_H

// Where the match's figures stand on the picture: a pure function of the frame and of what else is there. The score
// stands in the top left corner, the referee's word and the choices to its right, and the dock along the bottom: who is
// at bat, the meters, the bases. What has no room beside its neighbour goes beneath it. Whose turn it is to be small is
// never asked of the device, only of the units there are.

#include "touch_deck.h"
#include "ui_layout.h"

// What the match screen lays out in. `deck` is NULL when no deck is shown.
typedef struct {
    UiFrame frame;
    const DeckPicture* deck;
    int fullscreen_available; // host offers a fullscreen toggle even without a touch deck
    int fullscreen_on; // host is currently in fullscreen
    int fullscreen_held; // mouse/touch currently pressing the fullscreen toggle
    float nudge; // how brightly the deck's fullscreen button asks to be pressed (touch_deck.h)
} HudSpace;

typedef struct {
    UiRect score;
    UiRect batter; // who is at bat and the count
    UiRect banner; // an open choice: its words over its two buttons
    UiRect banner_line; // the same question alone, when the deck carries its answers
    UiRect word; // the room for the referee's word or a hint, centred in it
    UiRect word_beside; // the same while a choice is open
    UiRect skip; // the picture's own Skip on a walk
    UiRect dock; // the strip along the bottom; no height when the thumbs stand there
    UiRect meters; // empty on a walk in the hand: nothing is timed
    UiRect bases; // the base map: a card in the dock, or the deck's pad; empty where neither has a use for it
    int bases_on_pad;
} HudLayout;

HudLayout hud_layout(const HudSpace* space);
// Whether the touch deck itself currently offers Skip or an open batting choice (not merely present in
// watching/fielding).
int hud_deck_carries_skip(const HudSpace* space);
int hud_deck_carries_choice(const HudSpace* space);
// The two buttons of an open choice.
UiRect hud_choice_button(const HudSpace* space, const HudLayout* layout, int index);

// The pause card and its two ways out, over any frame.
UiRect hud_pause_card(const UiFrame* ui);
UiRect hud_pause_item(const UiFrame* ui, int index);

#endif /* HUD_LAYOUT_H */
