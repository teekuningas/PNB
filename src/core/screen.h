#ifndef SCREEN_H
#define SCREEN_H

// The screen the client draws on: what its host reports, and everything the client derives from that once, when it
// changes. Pure and GL-free, client-only: nothing in the engine reads it and nothing headless needs it.

#include "mat4.h"

// What a host knows about its screen. A reference pixel is the platform's unit for the eye (a CSS pixel, Android's dp,
// a logical pixel under Wayland or macOS, Windows' effective pixel): one of them looks about the same size on a phone
// held close as on a monitor further away. Hosts report how many framebuffer pixels make one.
typedef struct {
    int width_px;
    int height_px;
    float px_per_reference;
} ScreenSurface;

// The picture keeps the aspect of its surface between MIN_ASPECT_RATIO and PERSPECTIVE_ASPECT_RATIO (display.h), and
// sits centred in the framebuffer, with black bars outside that range. The 2D frame is always VIRTUAL_WIDTH units wide;
// a picture narrower than 16:9 shows more of it above and below [0, VIRTUAL_HEIGHT], so nothing ever stretches.
typedef struct {
    ScreenSurface surface;
    float aspect;
    ViewportRect viewport; // the picture, in framebuffer pixels, bottom-left origin
    float frame_top; // the 2D frame's vertical span in virtual units, top-left origin
    float frame_bottom;
    // How big a virtual unit looks, in reference pixels: 1.0 on a 1080p desktop, about 0.29 on a phone held sideways.
    float reference_per_unit;
} ScreenGeometry;

// A surface of zero size is a 16:9 picture of zero pixels; a missing pixel ratio counts as 1.
ScreenGeometry screen_geometry(ScreenSurface surface);

// Normalized top-left-origin surface coordinates ([0..1], [0..1]) to the 2D frame. Returns 1 inside the picture, 0 in
// the bars outside it or on a degenerate screen.
int screen_point_to_frame(const ScreenGeometry* screen, float norm_x, float norm_y, float* out_x, float* out_y);

// A point of the 2D frame back to normalized surface coordinates: where on the screen a tool must press to touch it.
void screen_frame_to_point(const ScreenGeometry* screen, float x, float y, float* out_norm_x, float* out_norm_y);

// A rectangle of the 2D frame (top-left origin, Y down) as a framebuffer scissor (bottom-left origin), clipped to the
// picture.
ViewportRect screen_frame_to_scissor(const ScreenGeometry* screen, float x, float y, float w, float h);

#endif /* SCREEN_H */
