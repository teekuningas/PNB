#ifndef MAT4_H
#define MAT4_H

// Pure, GL-free column-major 4x4/3x3 matrix math and aspect-ratio viewport calculation.
// Replaces fixed-function OpenGL matrix stacks and libGLU (gluPerspective, gluLookAt) so
// transforms are deterministic, unit-testable, and shared across desktop OpenGL and WebGL.

#include "foundation.h"

typedef struct {
    float m[16]; // Column-major: element (row, col) is m[col * 4 + row]
} Mat4;

typedef struct {
    float m[9]; // Column-major: element (row, col) is m[col * 3 + row]
} Mat3;

typedef struct {
    int x;
    int y;
    int width;
    int height;
} ViewportRect;

Mat4 mat4_identity(void);
Mat4 mat4_mul(Mat4 a, Mat4 b);
Mat4 mat4_translate(float x, float y, float z);
Mat4 mat4_scale(float x, float y, float z);
Mat4 mat4_rotate_x(float degrees);
Mat4 mat4_rotate_y(float degrees);
Mat4 mat4_rotate_z(float degrees);

Mat4 mat4_perspective(float fovy_degrees, float aspect, float z_near, float z_far);
Mat4 mat4_ortho(float left, float right, float bottom, float top, float z_near, float z_far);
Mat4 mat4_look_at(Vector3D eye, Vector3D target, Vector3D up);

// Inverse transpose of the upper-left 3x3 of model (matches OpenGL's gl_NormalMatrix).
// Returns the 3x3 identity if the upper-left 3x3 is singular.
Mat3 mat4_normal_matrix(Mat4 model);

Vector3D mat4_transform_point(Mat4 m, Vector3D p);
Vector3D mat3_transform_vec(Mat3 m, Vector3D v);

// Centered aspect-ratio-preserving viewport inside a physical framebuffer (letterbox/pillarbox).
ViewportRect render_compute_viewport(int fb_width, int fb_height, float target_aspect);

// Clamp a physical framebuffer's aspect ratio to [min_aspect, max_aspect] so wider displays
// pillarbox cleanly at max_aspect while narrower/4:3 displays and mobile viewports fill the
// frame down to min_aspect without cropping horizontal field coverage.
float render_clamp_aspect(int fb_width, int fb_height, float min_aspect, float max_aspect);

// Compute the vertical FOV (degrees) at actual_aspect that preserves the exact horizontal FOV
// of (base_fovy_deg, base_aspect). Equal to base_fovy_deg when actual_aspect == base_aspect.
float render_fovy_for_aspect(float base_fovy_deg, float base_aspect, float actual_aspect);

// Square-pixel 2D orthographic vertical bounds [out_top, out_bottom] for a viewport of aspect
// ratio `aspect` whose horizontal span is [0, virtual_width]. Centers [0, virtual_height] when
// `aspect` is narrower than virtual_width / virtual_height, so 2D art and fonts never stretch.
void render_compute_2d_bounds(
    float virtual_width, float virtual_height, float aspect, float* out_top, float* out_bottom
);

// Map normalized top-left-origin surface coordinates ([0..1], [0..1]) into the 2D virtual coordinate
// space (X in [0..virtual_width], Y in [top..bottom]). Returns 1 when inside the active viewport,
// 0 when outside (in letterbox/pillarbox bars) or when dimensions are degenerate.
int render_surface_to_virtual_2d(
    float norm_x, float norm_y, int fb_width, int fb_height, float virtual_width, float virtual_height,
    float min_aspect, float max_aspect, float* out_x, float* out_y
);

// Convert a 2D virtual-space rectangle (top-left origin, Y down) into bottom-left-origin OpenGL
// framebuffer scissor coordinates, clamped to the active viewport.
ViewportRect render_virtual_to_scissor(
    float x, float y, float w, float h, int fb_width, int fb_height, float virtual_width, float virtual_height,
    float min_aspect, float max_aspect
);

#endif /* MAT4_H */
