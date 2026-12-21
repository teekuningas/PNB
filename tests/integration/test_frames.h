#ifndef TEST_FRAMES_H
#define TEST_FRAMES_H

// Frames for the tiers that drive screens: the 1080p desktop most tests mean, and any screen a test names.

#include "ui_layout.h"

// A 1920x1080 window at scale 1, with a mouse: every design size as drawn today.
const UiFrame* test_desktop_frame(void);
// A screen of `width_px` by `height_px` framebuffer pixels, `px_per_reference` of them to a reference pixel.
UiFrame test_frame(int width_px, int height_px, float px_per_reference, UiPointerPrecision pointer);

#endif
