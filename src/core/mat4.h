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

// Compute the vertical FOV (degrees) at actual_aspect that preserves the exact horizontal FOV
// of (base_fovy_deg, base_aspect). Equal to base_fovy_deg when actual_aspect == base_aspect.
float render_fovy_for_aspect(float base_fovy_deg, float base_aspect, float actual_aspect);

#endif /* MAT4_H */
