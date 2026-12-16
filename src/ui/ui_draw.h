#ifndef UI_DRAW_H
#define UI_DRAW_H

// Cohesive 2D UI drawing primitives in PNB's Finnish meadow-lime & black-ink visual language.
// All functions are strictly const over state and draw using the exact UiRect geometry shared
// with ui_layout.h so visuals and pointer hit-testing never drift.

#include "pointer_state.h"
#include "render.h"
#include "team_data.h"
#include "ui_keyboard.h"
#include "ui_layout.h"

typedef enum {
    UI_BTN_NORMAL = 0,
    UI_BTN_PRIMARY = 1,
    UI_BTN_SUBTLE = 2,
} UiButtonStyle;

// Framed meadow card with subtle drop shadow and ink border.
void ui_draw_panel(UiRect r);

// Frosted sage-parchment card for ceremonial overlays floating over the sunlit 3D stadium.
void ui_draw_translucent_panel(UiRect r);

// Sunlit keyboard/gamepad focus ring around a composite control (a list's chosen row, a scroll pane).
void ui_draw_focus_ring(UiRect r);

// Interactive list-row backdrop; returns 1 if foreground text should be drawn in light ink (pressed).
int ui_draw_row_bg(UiRect r, int focused, int marked, int hovered, int pressed, int disabled);

// Tactile button (Normal, Primary dark-forest CTA, or Subtle pill) with centered auto-fitted text.
void ui_draw_button(
    UiRect r, const char* label, float font_size, UiButtonStyle style, int focused, int enabled, const PointerState* ptr
);

// Standard top-left "< Takaisin" / "< Back" button at ui_back_button_rect().
void ui_draw_back_button(const PointerState* ptr);

// Crisp ink-framed club kit color swatch (jersey primary + stripe/sleeve accent).
void ui_draw_kit_swatch(UiRect r, const TeamKit* kit);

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

// Horizontal tab strip with active dark-forest tab and hoverable meadow tabs; `focused` rings the active
// tab in sunlight when keyboard/gamepad focus rests on the strip.
// The on-screen keyboard over a dimmed screen, with `text` (the name being typed) on its top line.
void ui_draw_keyboard(const UiKeyboard* kb, const char* text, const PointerState* ptr);

void ui_draw_tab_strip(
    const UiTabStripSpec* spec, const char* const* labels, int active_index, float font_size, int focused,
    const PointerState* ptr
);

// Single source of truth for human player identity colors (P1 Cobalt Blue, P2 Warm Amber-Gold).
void ui_player_identity_rgba(TeamControlMode control, float out_rgba[4]);

// Crisp framed P1/P2 identity badge pill; no-op for CONTROL_AI.
void ui_draw_player_badge(UiRect r, TeamControlMode control, float font_size);

// Crisp 2D ink border, line segment, and rotated diamond primitives for broadcast HUD widgets.
void ui_draw_border_2d(UiRect rect, float thickness, float r, float g, float b, float a);
void ui_draw_line_2d(float x0, float y0, float x1, float y1, float thickness, float r, float g, float b, float a);
void ui_draw_diamond_2d(float cx, float cy, float radius, float r, float g, float b, float a);
// A five-pointed champion's star, point up, centred on (cx, cy): gold, ink-edged.
void ui_draw_star_2d(float cx, float cy, float radius);
// A club's titles as a row of stars from x, centred on cy: one star per title, up to five. Returns the row's width.
float ui_draw_title_stars(float x, float cy, float radius, int titles);

#endif /* UI_DRAW_H */
