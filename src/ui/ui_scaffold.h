#ifndef UI_SCAFFOLD_H
#define UI_SCAFFOLD_H

// What every menu screen stands in: a bar along the top with Back and the screen's title or tabs, a body, and a dock
// that ends in the way on. A screen says what it needs and gets named rects. The way back is at the left and the way on
// at the right, on every screen and every device; nothing here asks which device it is. What the frame alone decides
// never moves with a screen's words, so the title and the body stand at one height from screen to screen. Pure and
// GL-free.

#include "text_layout.h"
#include "ui_layout.h"

// A screen's tabs, which say what page is shown and so stand in the title's place. Beneath the bar they fold into as
// few rows as hold their words.
typedef struct {
    int count;
    float least_w; // all of them in one row, their words shrunk as far as they may
    int columns_beneath;
    float beneath_h;
} UiTabs;
UiTabs ui_tabs(const UiFrame* ui, const FontAtlas* atlas, const char* const* labels, int count);

// The widest of `labels` at `size.least` plus `inset`, so buttons or pills keep every word readable without cutting.
float ui_labels_least_width(const FontAtlas* atlas, const char* const* labels, int count, UiTextSize size, float inset);

typedef struct {
    const UiTabs* tabs; // NULL for a screen with a title
    float most_w; // the body grows no wider than this, centred; 0 for the whole frame
    float body_h; // the height the body should have before the dock keeps a row of its own; 0 when it can do with any
    int dock_rows; // 0 for a screen without a way on, 2 where a row of choices stands over the way on
    float beside_w; // the least width of what a screen puts beside the way on; 0 for nothing but help
} UiScaffoldNeeds;

typedef struct {
    UiRect heading; // the title's place, or the tabs'
    int tabs_beneath; // the tabs stand beneath the bar, not in it
    UiRect body;
    int dock_in_bar; // a one-row dock moves up into the bar's right end where a short frame's body needs its height
    UiRect upper; // the dock's first row of two
    UiRect way_on; // ui_way_on_rect, or its place in the bar
    UiRect beside; // the rest of the way on's row
    UiRect hint; // room for a line of help, when nothing else stands beside the way on
} UiScaffold;
UiScaffold ui_scaffold(const UiFrame* ui, const UiScaffoldNeeds* needs);
UiTabStripSpec ui_tabs_spec(const UiTabs* tabs, const UiScaffold* at);

#endif /* UI_SCAFFOLD_H */
