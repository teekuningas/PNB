#ifndef UI_DRAW_H
#define UI_DRAW_H

// Cohesive 2D UI drawing primitives in PNB's Finnish meadow-lime & black-ink visual language.
// All functions are strictly const over state and draw using the exact UiRect geometry shared
// with ui_layout.h so visuals and pointer hit-testing never drift.

#include "pointer_state.h"
#include "render.h"
#include "team_data.h"
#include "ui_layout.h"

typedef enum {
    UI_BTN_NORMAL = 0,
    UI_BTN_PRIMARY = 1,
    UI_BTN_SUBTLE = 2,
} UiButtonStyle;

// Framed meadow card with subtle drop shadow and ink border.
void ui_draw_panel(UiRect r);

// Interactive list-row backdrop; returns 1 if foreground text should be drawn in light ink (pressed).
int ui_draw_row_bg(UiRect r, int focused, int marked, int hovered, int pressed, int disabled);

// Tactile button (Normal, Primary dark-forest CTA, or Subtle pill) with centered auto-fitted text.
void ui_draw_button(
    UiRect r, const char* label, float font_size, UiButtonStyle style, int focused, int enabled, const PointerState* ptr
);

// Standard top-left "< Takaisin" / "< Back" button at ui_back_button_rect().
void ui_draw_back_button(const PointerState* ptr);

// Crisp ink-framed horizontal stat bar (is_power=0: forest-emerald speed; is_power=1: crimson power).
void ui_draw_rating_bar(float x, float y, float w, float h, float value, float max_value, int is_power);

// Team Scout Card showing club name, visual Speed/Power rating bars, and club standout leaders.
void ui_draw_team_scout_card(UiRect r, const TeamData* team);

// Scrollable, scissor-clipped club list with inline Speed/Power bars and scrollbar.
void ui_draw_team_list(
    const UiScrollListSpec* spec, const UiScrollState* scroll, const TeamData* teams, int selected,
    const PointerState* ptr, const RenderState* rs
);

// Vertical scrollbar matching ui_scroll_thumb_rect() exactly; no-op when content fits viewport.
void ui_draw_scrollbar(
    UiRect viewport, float content_height, float scrollbar_w, const UiScrollState* state, const PointerState* ptr
);

// Horizontal tab strip with active dark-forest tab and hoverable meadow tabs.
void ui_draw_tab_strip(
    const UiTabStripSpec* spec, const char* const* labels, int active_index, float font_size, const PointerState* ptr
);

#endif /* UI_DRAW_H */
