#include "screen.h"

#include <math.h>
#include "display.h"

static float clamp_aspect(int width_px, int height_px)
{
    if (width_px <= 0 || height_px <= 0) return PERSPECTIVE_ASPECT_RATIO;
    const float aspect = (float)width_px / (float)height_px;
    if (aspect < MIN_ASPECT_RATIO) return MIN_ASPECT_RATIO;
    if (aspect > PERSPECTIVE_ASPECT_RATIO) return PERSPECTIVE_ASPECT_RATIO;
    return aspect;
}

// The largest rectangle of `aspect` centred in the framebuffer.
static ViewportRect centred_viewport(int width_px, int height_px, float aspect)
{
    if (width_px <= 0 || height_px <= 0) return (ViewportRect){0, 0, 0, 0};

    ViewportRect vp;
    if ((float)width_px / (float)height_px > aspect) {
        vp.height = height_px;
        vp.width = (int)floorf((float)height_px * aspect + 0.5f);
        if (vp.width > width_px) vp.width = width_px;
        if (vp.width < 1) vp.width = 1;
        vp.x = (width_px - vp.width) / 2;
        vp.y = 0;
    } else {
        vp.width = width_px;
        vp.height = (int)floorf((float)width_px / aspect + 0.5f);
        if (vp.height > height_px) vp.height = height_px;
        if (vp.height < 1) vp.height = 1;
        vp.x = 0;
        vp.y = (height_px - vp.height) / 2;
    }
    return vp;
}

ScreenGeometry screen_geometry(ScreenSurface surface)
{
    if (!(surface.px_per_reference > 0.0f)) surface.px_per_reference = 1.0f;

    ScreenGeometry screen = {0};
    screen.surface = surface;
    screen.aspect = clamp_aspect(surface.width_px, surface.height_px);
    screen.viewport = centred_viewport(surface.width_px, surface.height_px, screen.aspect);

    const float visible_height = (float)VIRTUAL_WIDTH / screen.aspect;
    const float pad =
        (visible_height > (float)VIRTUAL_HEIGHT + 1e-3f) ? (visible_height - (float)VIRTUAL_HEIGHT) * 0.5f : 0.0f;
    screen.frame_top = -pad;
    screen.frame_bottom = (float)VIRTUAL_HEIGHT + pad;
    screen.reference_per_unit = (float)screen.viewport.width / surface.px_per_reference / (float)VIRTUAL_WIDTH;
    return screen;
}

int screen_point_to_frame(const ScreenGeometry* screen, float norm_x, float norm_y, float* out_x, float* out_y)
{
    *out_x = 0.0f;
    *out_y = 0.0f;
    const ViewportRect vp = screen->viewport;
    if (vp.width <= 0 || vp.height <= 0) return 0;

    const float px = norm_x * (float)screen->surface.width_px;
    const float py_top = norm_y * (float)screen->surface.height_px;
    const float vp_top = (float)(screen->surface.height_px - (vp.y + vp.height));
    const float u = (px - (float)vp.x) / (float)vp.width;
    const float v = (py_top - vp_top) / (float)vp.height;

    *out_x = u * (float)VIRTUAL_WIDTH;
    *out_y = screen->frame_top + v * (screen->frame_bottom - screen->frame_top);
    return (u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f) ? 1 : 0;
}

void screen_frame_to_point(const ScreenGeometry* screen, float x, float y, float* out_norm_x, float* out_norm_y)
{
    const ViewportRect vp = screen->viewport;
    const float span_y = screen->frame_bottom - screen->frame_top;
    if (screen->surface.width_px <= 0 || screen->surface.height_px <= 0 || span_y <= 0.0f) {
        *out_norm_x = 0.0f;
        *out_norm_y = 0.0f;
        return;
    }
    const float vp_top = (float)(screen->surface.height_px - (vp.y + vp.height));
    const float px = (float)vp.x + x / (float)VIRTUAL_WIDTH * (float)vp.width;
    const float py_top = vp_top + (y - screen->frame_top) / span_y * (float)vp.height;
    *out_norm_x = px / (float)screen->surface.width_px;
    *out_norm_y = py_top / (float)screen->surface.height_px;
}

ViewportRect screen_frame_to_scissor(const ScreenGeometry* screen, float x, float y, float w, float h)
{
    const ViewportRect vp = screen->viewport;
    const float span_y = screen->frame_bottom - screen->frame_top;
    if (vp.width <= 0 || vp.height <= 0 || w <= 0.0f || h <= 0.0f || span_y <= 0.0f) {
        return (ViewportRect){0, 0, 0, 0};
    }

    const int height_px = screen->surface.height_px;
    const float vp_top = (float)(height_px - (vp.y + vp.height));
    const float px0 = (float)vp.x + (x / (float)VIRTUAL_WIDTH) * (float)vp.width;
    const float px1 = (float)vp.x + ((x + w) / (float)VIRTUAL_WIDTH) * (float)vp.width;
    const float py0_top = vp_top + ((y - screen->frame_top) / span_y) * (float)vp.height;
    const float py1_top = vp_top + ((y + h - screen->frame_top) / span_y) * (float)vp.height;

    int ix0 = (int)floorf(px0 + 0.5f);
    int ix1 = (int)floorf(px1 + 0.5f);
    int iy0 = height_px - (int)floorf(py1_top + 0.5f);
    int iy1 = height_px - (int)floorf(py0_top + 0.5f);

    const int vp_x1 = vp.x + vp.width;
    const int vp_y1 = vp.y + vp.height;
    if (ix0 < vp.x) ix0 = vp.x;
    if (ix1 > vp_x1) ix1 = vp_x1;
    if (iy0 < vp.y) iy0 = vp.y;
    if (iy1 > vp_y1) iy1 = vp_y1;
    if (ix1 <= ix0 || iy1 <= iy0) return (ViewportRect){0, 0, 0, 0};
    return (ViewportRect){ix0, iy0, ix1 - ix0, iy1 - iy0};
}
