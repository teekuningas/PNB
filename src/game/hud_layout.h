#ifndef HUD_LAYOUT_H
#define HUD_LAYOUT_H

// Where the match's figures stand on the picture: a pure function of the frame and of what else is there. A compact
// evening-glass scorebug sits top-left (two rows normally, wrapping cleanly to three when long team names need the
// breadth). Directly beneath it lives the shared batter / decision slot (evening glass at the plate, sunlit gold when a
// choice is open). Referee words sit high in the sky beside the scorebug where the longest of them fits, and otherwise
// in a band of their own beneath that slot, clear of the base diamond, so every word is read whole on every screen.
// Timing ribbons float along the bottom edge, and the base diamond sits in its own corner, never hidden under a thumb.

#include "touch_deck.h"
#include "ui_layout.h"

// A team's name in the scorebug, designed at this size; its floor may stand higher on a small screen.
#define HUD_TEAM_NAME_SIZE 20.0f

// The breadth of a referee's word: room for the longest, in either language, at the least size a small window reads.
// With less than this beside the scorebug, the words stand beneath it.
#define HUD_WORD_W 520.0f

// What the match screen lays out in. `deck` is NULL when no deck is shown.
typedef struct {
    UiFrame frame;
    const DeckPicture* deck;
    int fullscreen_available; // host offers a fullscreen toggle even without a touch deck
    int fullscreen_on; // host is currently in fullscreen
    int fullscreen_held; // mouse/touch currently pressing the fullscreen toggle
    float nudge; // how brightly the deck's fullscreen button asks to be pressed (touch_deck.h)
    // Measured width in reference units needed by the wider of the two team cells in the scorebug (kit, badge, name,
    // runs). Zero uses the default two-row width; a larger value widens the bug or wraps it cleanly to three rows.
    float score_team_need;
} HudSpace;

typedef struct {
    UiRect score;
    int score_stacked; // 0 = two rows (teams side-by-side + meta), 1 = three rows (team 1, team 2, meta)
    UiRect batter; // quiet at-the-plate batter strip directly beneath the scorebug (mutually exclusive with choice)
    UiRect banner; // an open choice with its two clickable buttons (desktop/keyboard/mouse)
    UiRect banner_line; // the same choice without buttons when the touch deck carries them
    UiRect word; // referee word or hint
    UiRect word_beside; // referee word or hint while an open choice is visible
    UiRect skip; // Skip on a walk (ui_way_on_rect), where no deck carries it
    UiRect meters; // bottom timing ribbon(s); empty on a walk in the hand
    UiRect bases; // independent base diamond card; empty on a walk in the hand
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
