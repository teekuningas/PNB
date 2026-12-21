#include "test_frames.h"

UiFrame test_frame(int width_px, int height_px, float px_per_reference, UiPointerPrecision pointer)
{
    const ScreenGeometry screen = screen_geometry((ScreenSurface){width_px, height_px, px_per_reference});
    return ui_frame(&screen, pointer);
}

const UiFrame* test_desktop_frame(void)
{
    static UiFrame desktop;
    static int made;
    if (!made) {
        desktop = test_frame(1920, 1080, 1.0f, UI_POINTER_FINE);
        made = 1;
    }
    return &desktop;
}
