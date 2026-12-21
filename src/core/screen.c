#include "screen.h"

#include <math.h>
#include "display.h"

#define DEGREES (3.14159265358979323846f / 180.0f)

static int is_empty(const ScreenGeometry* screen)
{
    return screen->surface.width_px <= 0 || screen->surface.height_px <= 0;
}

// The surface with its missing facts filled in: a pixel ratio, and insets that leave some of the picture.
static ScreenSurface sane_surface(ScreenSurface surface)
{
    if (!(surface.px_per_reference > 0.0f)) surface.px_per_reference = 1.0f;
    const float w = (float)surface.width_px / surface.px_per_reference;
    const float h = (float)surface.height_px / surface.px_per_reference;
    const ScreenInsets in = surface.unsafe;
    const int sane = in.left >= 0.0f && in.top >= 0.0f && in.right >= 0.0f && in.bottom >= 0.0f &&
                     in.left + in.right < 0.5f * w && in.top + in.bottom < 0.5f * h;
    if (!sane) surface.unsafe = (ScreenInsets){0};
    return surface;
}

// The picture in units of `per_unit` reference pixels, its top-left corner at (x, y).
// In doubles, so a 16:9 picture of any size is exactly 1920 by 1080 units.
static ScreenGeometry in_units(const ScreenGeometry* screen, double per_unit, double x, double y)
{
    ScreenGeometry out = *screen;
    const double px_per_unit = (double)screen->surface.px_per_reference * per_unit;
    const double w = screen->surface.width_px / px_per_unit;
    const double h = screen->surface.height_px / px_per_unit;
    const ScreenInsets in = screen->surface.unsafe;
    out.reference_per_unit = (float)per_unit;
    out.frame = (ScreenRect){(float)x, (float)y, (float)w, (float)h};
    out.safe = (ScreenRect){
        (float)(x + in.left / per_unit),
        (float)(y + in.top / per_unit),
        (float)(w - (in.left + in.right) / per_unit),
        (float)(h - (in.top + in.bottom) / per_unit),
    };
    out.view = out.frame;
    return out;
}

ScreenGeometry screen_geometry(ScreenSurface surface)
{
    ScreenGeometry screen = {.surface = sane_surface(surface), .aspect = PERSPECTIVE_ASPECT_RATIO};
    if (is_empty(&screen)) {
        screen.frame = (ScreenRect){0.0f, 0.0f, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT};
        screen.safe = screen.frame;
        screen.view = screen.frame;
        return screen;
    }
    screen.aspect = (float)surface.width_px / (float)surface.height_px;

    const ScreenInsets in = screen.surface.unsafe;
    const double px_per_reference = screen.surface.px_per_reference;
    const double safe_w = surface.width_px / px_per_reference - in.left - in.right;
    const double safe_h = surface.height_px / px_per_reference - in.top - in.bottom;
    const double per_unit = fmin(safe_w / VIRTUAL_WIDTH, safe_h / VIRTUAL_HEIGHT);
    // The design's own corner is (0, 0), so the picture starts as far before it as the design stands into the picture.
    const double x = in.left / per_unit + 0.5 * (safe_w / per_unit - VIRTUAL_WIDTH);
    const double y = in.top / per_unit + 0.5 * (safe_h / per_unit - VIRTUAL_HEIGHT);
    return in_units(&screen, per_unit, -x, -y);
}

ScreenGeometry screen_readable(const ScreenGeometry* screen, float least_per_unit)
{
    if (is_empty(screen) || screen->reference_per_unit >= least_per_unit) return *screen;
    return in_units(screen, least_per_unit, 0.0, 0.0);
}

float screen_mark_scale(const ScreenGeometry* screen)
{
    const float tall = screen->view.h * screen->reference_per_unit;
    if (!(tall > 0.0f) || tall >= (float)VIRTUAL_HEIGHT) return 1.0f;
    return 0.5f + 0.5f * (float)VIRTUAL_HEIGHT / tall;
}

Mat4 screen_projection(const ScreenGeometry* screen, float z_near, float z_far)
{
    const ScreenRect frame = screen->frame;
    const ScreenRect view = screen->view;
    if (!(view.w > 0.0f) || !(view.h > 0.0f)) return mat4_identity();

    const float tall = tanf(0.5f * PERSPECTIVE_FOV_Y_DEGREES * DEGREES);
    const float widest = tanf(0.5f * PERSPECTIVE_WIDEST_FOV_Y_DEGREES * DEGREES);
    const float narrower = PERSPECTIVE_ASPECT_RATIO * view.h / view.w;
    float half_h = narrower > 1.0f ? tall * narrower : tall;
    if (half_h > widest) half_h = widest;

    // The angles are the view's; the picture around it continues the same plane.
    const float half_h_all = half_h * (frame.h / view.h);
    // Where the view's centre is in the picture, from -1 to 1 with up positive: the camera's axis goes there.
    const float centre_x = 2.0f * (view.x + 0.5f * view.w - frame.x) / frame.w - 1.0f;
    const float centre_y = 1.0f - 2.0f * (view.y + 0.5f * view.h - frame.y) / frame.h;
    return mat4_frustum(half_h_all, screen->aspect, centre_x, centre_y, z_near, z_far);
}

int screen_point_to_frame(const ScreenGeometry* screen, float norm_x, float norm_y, float* out_x, float* out_y)
{
    *out_x = 0.0f;
    *out_y = 0.0f;
    if (is_empty(screen)) return 0;
    *out_x = screen->frame.x + norm_x * screen->frame.w;
    *out_y = screen->frame.y + norm_y * screen->frame.h;
    return (norm_x >= 0.0f && norm_x <= 1.0f && norm_y >= 0.0f && norm_y <= 1.0f) ? 1 : 0;
}

void screen_frame_to_point(const ScreenGeometry* screen, float x, float y, float* out_norm_x, float* out_norm_y)
{
    *out_norm_x = is_empty(screen) ? 0.0f : (x - screen->frame.x) / screen->frame.w;
    *out_norm_y = is_empty(screen) ? 0.0f : (y - screen->frame.y) / screen->frame.h;
}

static int px_at(float norm, int size_px)
{
    const int px = (int)floorf(norm * (float)size_px + 0.5f);
    return px < 0 ? 0 : (px > size_px ? size_px : px);
}

ViewportRect screen_frame_to_scissor(const ScreenGeometry* screen, float x, float y, float w, float h)
{
    if (is_empty(screen) || w <= 0.0f || h <= 0.0f) return (ViewportRect){0, 0, 0, 0};
    float left, top, right, bottom;
    screen_frame_to_point(screen, x, y, &left, &top);
    screen_frame_to_point(screen, x + w, y + h, &right, &bottom);

    const int height_px = screen->surface.height_px;
    const int x0 = px_at(left, screen->surface.width_px);
    const int x1 = px_at(right, screen->surface.width_px);
    const int y0 = px_at(1.0f - bottom, height_px);
    const int y1 = px_at(1.0f - top, height_px);
    if (x1 <= x0 || y1 <= y0) return (ViewportRect){0, 0, 0, 0};
    return (ViewportRect){x0, y0, x1 - x0, y1 - y0};
}
