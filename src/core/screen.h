#ifndef SCREEN_H
#define SCREEN_H

// The screen the client draws on: what its host reports, and everything the client derives from that once, when it
// changes. Pure and GL-free, client-only: nothing in the engine reads it and nothing headless needs it.

#include "mat4.h"

// Room taken at each edge.
typedef struct {
    float left;
    float top;
    float right;
    float bottom;
} ScreenInsets;

// What a host knows about its screen. A reference pixel is the platform's unit for the eye (a CSS pixel, Android's dp,
// a logical pixel under Wayland or macOS, Windows' effective pixel): one of them looks about the same size on a phone
// held close as on a monitor further away. Hosts report how many framebuffer pixels make one.
typedef struct {
    int width_px;
    int height_px;
    float px_per_reference;
    ScreenInsets unsafe; // in reference pixels: a camera hole, rounded corners, a system bar over the picture
} ScreenSurface;

typedef struct {
    float x;
    float y;
    float w;
    float h;
} ScreenRect;

// The picture is the whole surface. The 2D frame says how many units it is and where they start: top-left origin, Y
// down, square on every screen, so nothing ever stretches.
typedef struct {
    ScreenSurface surface;
    float aspect;
    ScreenRect frame; // the whole picture, in units
    ScreenRect safe; // the part of it nothing of the device covers
    ScreenRect view; // the part a 3D view is composed for; the rest of the picture shows what lies beyond it
    // How big a unit looks, in reference pixels: 1.0 on a 1080p desktop.
    float reference_per_unit;
} ScreenGeometry;

// The design frame: VIRTUAL_WIDTH by VIRTUAL_HEIGHT units fitted whole into the safe area and centred there, starting
// at (0, 0); the picture's other room lies outside that. A surface of zero size is a 16:9 picture of zero pixels; a
// missing pixel ratio counts as 1.
ScreenGeometry screen_geometry(ScreenSurface surface);

// The readable frame: a unit never looks smaller than `least_per_unit` reference pixels. Where the design frame already
// holds that, it is the design frame; on a smaller screen a unit keeps that size and there are fewer of them, counted
// from the picture's top-left corner, and a layout answers to how many it has.
ScreenGeometry screen_readable(const ScreenGeometry* screen, float least_per_unit);

// How much a mark on the field must grow to be found as easily as on a 1080p desktop, where the 3D view stands 1080
// reference pixels tall: half of what the view has shrunk, since the players it marks shrink as well. Never under 1.
float screen_mark_scale(const ScreenGeometry* screen);

// The projection of a 3D view (column-major, for GL). `view` keeps the breadth of a 16:9 picture where it is narrower
// and the height where it is wider, up to a widest angle, and the camera looks at its centre.
Mat4 screen_projection(const ScreenGeometry* screen, float z_near, float z_far);

// Normalized top-left-origin surface coordinates ([0..1], [0..1]) to the 2D frame. Returns 1 inside the picture, 0
// outside it or on a degenerate screen.
int screen_point_to_frame(const ScreenGeometry* screen, float norm_x, float norm_y, float* out_x, float* out_y);

// A point of the 2D frame back to normalized surface coordinates: where on the screen a tool must press to touch it.
void screen_frame_to_point(const ScreenGeometry* screen, float x, float y, float* out_norm_x, float* out_norm_y);

// A rectangle of the 2D frame (top-left origin, Y down) as a framebuffer scissor (bottom-left origin), clipped to the
// picture.
ViewportRect screen_frame_to_scissor(const ScreenGeometry* screen, float x, float y, float w, float h);

#endif /* SCREEN_H */
