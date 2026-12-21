#ifndef UI_METRICS_H
#define UI_METRICS_H

// How big text and controls are on this screen. Every text has a role and every control a target; a size is designed
// for the desktop and never falls under its role's floor, which is set in reference pixels (screen.h) for the eye and
// the finger. Floors, not multipliers: on a 1080p desktop nothing is under its floor, so nothing changes there, and
// on a phone the small roles rise most, tightening the type scale as mobile design does. Pure and GL-free.

#include "font.h"
#include "screen.h"

typedef enum {
    UI_TEXT_CAPTION, // small print beside a value: a unit, a hint, a column header
    UI_TEXT_LABEL, // names and values in rows, cards and the HUD
    UI_TEXT_BODY, // reading text and the words on buttons
    UI_TEXT_HEADING, // a card's or a page's title
    UI_TEXT_TITLE, // a screen's one large title
    UI_TEXT_ROLE_COUNT,
} UiTextRole;

typedef enum {
    UI_POINTER_FINE, // a mouse, or a keyboard or gamepad moving focus
    UI_POINTER_COARSE, // a finger
} UiPointerPrecision;

// A text size is the font's full height, ascent to descent: 1.107 em for Liberation Serif, so a platform's 14 sp body
// text is 15.5 here.
#define UI_FONT_HEIGHT_PER_EM 1.107f

// The floors in virtual units on one screen, for one kind of pointer.
typedef struct {
    float text_floor[UI_TEXT_ROLE_COUNT];
    float target_floor;
} UiMetrics;

UiMetrics ui_metrics(const ScreenGeometry* screen, UiPointerPrecision pointer);

// The least a unit may look, in reference pixels, for a screen laid out in the readable frame (screen.h): a 64-unit
// button is a finger's target, a 20-unit caption is small print under a mouse.
float ui_least_unit(UiPointerPrecision pointer);

// The one scale menu screens draw from: each role has one size, and each kind of control one height.
UiTextSize ui_text(const UiMetrics* metrics, UiTextRole role);
float ui_control_height(const UiMetrics* metrics); // a button, a tab, a stepper
float ui_row_height(const UiMetrics* metrics); // a row in a list or a table

// The size to draw a text of `role` designed at `design` units: the design, raised to the role's floor if under it,
// and allowed to shrink to fit no further than that floor.
UiTextSize ui_text_size(const UiMetrics* metrics, UiTextRole role, float design);

// The size of a control's shorter side designed at `design` units, raised to the pointer's target floor.
float ui_target_size(const UiMetrics* metrics, float design);

#endif /* UI_METRICS_H */
