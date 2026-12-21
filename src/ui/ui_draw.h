#ifndef UI_DRAW_H
#define UI_DRAW_H

// Cohesive 2D UI drawing primitives in PNB's Finnish meadow-lime & black-ink visual language.
// All functions are strictly const over state and draw using the exact UiRect geometry shared
// with ui_layout.h so visuals and pointer hit-testing never drift.

#include "font.h"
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

// What could be pressed in the last picture, for tools (the app resets it as each picture begins): every enabled
// button, tab and list row drawn,
// where it is and what it says, so a tool can judge a picture's targets and press a control by its words, as a person
// reading the screen would (the screen matrix's `tap`). Written by those draws; read by nothing in play.
#define UI_AUDIT_CONTROLS_MAX 96
#define UI_AUDIT_LABEL_MAX 48
typedef struct {
    UiRect rect;
    char label[UI_AUDIT_LABEL_MAX]; // empty for a list row, whose words are drawn apart from it
} UiAuditedControl;
typedef struct {
    int drawn;
    float smallest; // the shorter side of the smallest, in virtual units; 0 when nothing was drawn
    int listed; // the first UI_AUDIT_CONTROLS_MAX drawn
    UiAuditedControl controls[UI_AUDIT_CONTROLS_MAX];
} UiTargetAudit;
void ui_target_audit_reset(void);
const UiTargetAudit* ui_target_audit(void);
// The first control drawn that says `label`, exactly; 0 when none.
int ui_target_find(const char* label, UiRect* out);

// A control drawn elsewhere than here, for the same audit.
void ui_audit_control(UiRect r, const char* label);

// Framed meadow card with subtle drop shadow and ink border.
void ui_draw_panel(UiRect r);

// Frosted sage-parchment card for ceremonial overlays floating over the sunlit 3D stadium.
void ui_draw_translucent_panel(UiRect r);

// A calm dark veil over the whole picture, behind a card that stands before it.
void ui_draw_veil(const ScreenGeometry* screen, float alpha);

// Sunlit keyboard/gamepad focus ring around a composite control (a list's chosen row, a scroll pane).
void ui_draw_focus_ring(UiRect r);

// Interactive list-row backdrop; returns 1 if foreground text should be drawn in light ink (pressed).
int ui_draw_row_bg(UiRect r, int focused, int marked, int hovered, int pressed, int disabled);

// Tactile button (Normal, Primary dark-forest CTA, or Subtle pill) with centered auto-fitted text.
void ui_draw_button(
    UiRect r, const char* label, UiTextSize font_size, UiButtonStyle style, int focused, int enabled,
    const PointerState* ptr
);

// Standard top-left "< Takaisin" / "< Back" button at ui_back_button_rect().
void ui_draw_back_button(const PointerState* ptr, const UiFrame* ui, Language lang);

// Crisp ink-framed club kit color swatch (jersey primary + stripe/sleeve accent).
void ui_draw_kit_swatch(UiRect r, const TeamKit* kit);

// Crisp ink-framed horizontal stat bar (is_power=0: forest-emerald speed; is_power=1: crimson power).
void ui_draw_rating_bar(float x, float y, float w, float h, float value, float max_value, int is_power);

// Scrollable, scissor-clipped club list with inline Speed/Power bars and scrollbar.
void ui_draw_team_list(
    const UiScrollListSpec* spec, const UiScrollState* scroll, const TeamData* teams, int selected,
    const PointerState* ptr, const ScreenGeometry* screen
);

// Vertical scrollbar matching ui_scroll_thumb_rect() exactly; no-op when content fits viewport.
void ui_draw_scrollbar(
    UiRect viewport, float content_height, float scrollbar_w, const UiScrollState* state, const PointerState* ptr
);

// Horizontal tab strip with active dark-forest tab and hoverable meadow tabs; `focused` rings the active
// tab in sunlight when keyboard/gamepad focus rests on the strip.
// The on-screen keyboard over a dimmed screen, with `text` (the name being typed) on its top line.
void ui_draw_keyboard(
    const UiKeyboard* kb, const char* text, const PointerState* ptr, const ScreenGeometry* screen, Language lang
);

void ui_draw_tab_strip(
    const UiTabStripSpec* spec, const char* const* labels, int active_index, UiTextSize font_size, int focused,
    const PointerState* ptr
);

// Single source of truth for human player identity colors (P1 Cobalt Blue, P2 Warm Amber-Gold).
void ui_player_identity_rgba(TeamControlMode control, float out_rgba[4]);

// Crisp framed P1/P2 identity badge pill; no-op for CONTROL_AI.
void ui_draw_player_badge(UiRect r, TeamControlMode control, UiTextSize font_size, Language lang);

// Crisp 2D ink border, line segment, and rotated diamond primitives for broadcast HUD widgets.
void ui_draw_border_2d(UiRect rect, float thickness, float r, float g, float b, float a);
void ui_draw_line_2d(float x0, float y0, float x1, float y1, float thickness, float r, float g, float b, float a);
// The area between two circles; a disc when `inner` is 0.
void ui_draw_ring_2d(float cx, float cy, float inner, float outer, float r, float g, float b, float a);
// Words centred on (cx, cy), shrunk to fit `max_w` as far as their floor.
void ui_draw_words_fitted(
    const char* text, float cx, float cy, float max_w, UiTextSize size, float r, float g, float b, float a
);
void ui_draw_diamond_2d(float cx, float cy, float radius, float r, float g, float b, float a);
// A five-pointed champion's star, point up, centred on (cx, cy): gold, ink-edged.
void ui_draw_star_2d(float cx, float cy, float radius);

#endif /* UI_DRAW_H */
