#include "ui_metrics.h"

// Each role's floor in em, as platforms state text sizes: 11 for small print (Apple's and Material's smallest), 12 for
// labels, 14 for body text (Material's body), 18 and 24 for headings and titles, so they stay above the body.
static const float TEXT_FLOOR_EM[UI_TEXT_ROLE_COUNT] = {
    [UI_TEXT_CAPTION] = 11.0f, [UI_TEXT_LABEL] = 12.0f, [UI_TEXT_BODY] = 14.0f,
    [UI_TEXT_HEADING] = 18.0f, [UI_TEXT_TITLE] = 24.0f,
};

// A finger needs 44 reference pixels (Apple 44 pt, Material 48 dp, WCAG's enhanced target); a mouse 24 (WCAG's
// minimum).
#define UI_TARGET_FLOOR_COARSE 44.0f
#define UI_TARGET_FLOOR_FINE 24.0f

UiMetrics ui_metrics(const ScreenGeometry* screen, UiPointerPrecision pointer)
{
    // An empty screen has no size for the eye; its floors stay at zero and every design passes unchanged.
    UiMetrics metrics = {{0}, 0.0f};
    const float per_unit = screen->reference_per_unit;
    if (!(per_unit > 0.0f)) return metrics;
    for (int role = 0; role < UI_TEXT_ROLE_COUNT; role++) {
        metrics.text_floor[role] = TEXT_FLOOR_EM[role] * UI_FONT_HEIGHT_PER_EM / per_unit;
    }
    metrics.target_floor = (pointer == UI_POINTER_COARSE ? UI_TARGET_FLOOR_COARSE : UI_TARGET_FLOOR_FINE) / per_unit;
    return metrics;
}

float ui_least_unit(UiPointerPrecision pointer)
{
    return pointer == UI_POINTER_COARSE ? UI_TARGET_FLOOR_COARSE / 64.0f
                                        : TEXT_FLOOR_EM[UI_TEXT_CAPTION] * UI_FONT_HEIGHT_PER_EM / 20.0f;
}

UiTextSize ui_text_size(const UiMetrics* metrics, UiTextRole role, float design)
{
    const float floor = metrics->text_floor[role];
    return (UiTextSize){design < floor ? floor : design, floor};
}

float ui_target_size(const UiMetrics* metrics, float design)
{
    return design < metrics->target_floor ? metrics->target_floor : design;
}
