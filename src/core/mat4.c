#include "mat4.h"

#include <math.h>

#define MAT4_DEG_TO_RAD (3.14159265358979323846f / 180.0f)

static Vector3D vec3_sub_local(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x - b.x, a.y - b.y, a.z - b.z};
}

static Vector3D vec3_cross_local(Vector3D a, Vector3D b)
{
    return (Vector3D){
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}

static float vec3_dot_local(Vector3D a, Vector3D b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static Vector3D vec3_normalize_local(Vector3D v)
{
    float len = sqrtf(vec3_dot_local(v, v));
    if (len <= 1e-8f) {
        return (Vector3D){0.0f, 0.0f, 0.0f};
    }
    float inv = 1.0f / len;
    return (Vector3D){v.x * inv, v.y * inv, v.z * inv};
}

Mat4 mat4_identity(void)
{
    Mat4 out = {{0}};
    out.m[0] = 1.0f;
    out.m[5] = 1.0f;
    out.m[10] = 1.0f;
    out.m[15] = 1.0f;
    return out;
}

Mat4 mat4_mul(Mat4 a, Mat4 b)
{
    Mat4 out = {{0}};
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++) {
                sum += a.m[k * 4 + row] * b.m[col * 4 + k];
            }
            out.m[col * 4 + row] = sum;
        }
    }
    return out;
}

Mat4 mat4_translate(float x, float y, float z)
{
    Mat4 out = mat4_identity();
    out.m[12] = x;
    out.m[13] = y;
    out.m[14] = z;
    return out;
}

Mat4 mat4_scale(float x, float y, float z)
{
    Mat4 out = {{0}};
    out.m[0] = x;
    out.m[5] = y;
    out.m[10] = z;
    out.m[15] = 1.0f;
    return out;
}

Mat4 mat4_rotate_x(float degrees)
{
    float rad = degrees * MAT4_DEG_TO_RAD;
    float c = cosf(rad);
    float s = sinf(rad);
    Mat4 out = mat4_identity();
    out.m[5] = c;
    out.m[6] = s;
    out.m[9] = -s;
    out.m[10] = c;
    return out;
}

Mat4 mat4_rotate_y(float degrees)
{
    float rad = degrees * MAT4_DEG_TO_RAD;
    float c = cosf(rad);
    float s = sinf(rad);
    Mat4 out = mat4_identity();
    out.m[0] = c;
    out.m[2] = -s;
    out.m[8] = s;
    out.m[10] = c;
    return out;
}

Mat4 mat4_rotate_z(float degrees)
{
    float rad = degrees * MAT4_DEG_TO_RAD;
    float c = cosf(rad);
    float s = sinf(rad);
    Mat4 out = mat4_identity();
    out.m[0] = c;
    out.m[1] = s;
    out.m[4] = -s;
    out.m[5] = c;
    return out;
}

Mat4 mat4_perspective(float fovy_degrees, float aspect, float z_near, float z_far)
{
    Mat4 out = {{0}};
    if (aspect <= 0.0f || z_near <= 0.0f || z_far <= z_near || fovy_degrees <= 0.0f || fovy_degrees >= 180.0f) {
        return mat4_identity();
    }

    float f = 1.0f / tanf(fovy_degrees * 0.5f * MAT4_DEG_TO_RAD);
    float inv_depth = 1.0f / (z_near - z_far);

    out.m[0] = f / aspect;
    out.m[5] = f;
    out.m[10] = (z_far + z_near) * inv_depth;
    out.m[11] = -1.0f;
    out.m[14] = (2.0f * z_far * z_near) * inv_depth;
    return out;
}

Mat4 mat4_ortho(float left, float right, float bottom, float top, float z_near, float z_far)
{
    Mat4 out = {{0}};
    float rl = right - left;
    float tb = top - bottom;
    float fn = z_far - z_near;
    if (fabsf(rl) <= 1e-8f || fabsf(tb) <= 1e-8f || fabsf(fn) <= 1e-8f) {
        return mat4_identity();
    }

    out.m[0] = 2.0f / rl;
    out.m[5] = 2.0f / tb;
    out.m[10] = -2.0f / fn;
    out.m[12] = -(right + left) / rl;
    out.m[13] = -(top + bottom) / tb;
    out.m[14] = -(z_far + z_near) / fn;
    out.m[15] = 1.0f;
    return out;
}

Mat4 mat4_look_at(Vector3D eye, Vector3D target, Vector3D up)
{
    Vector3D f = vec3_normalize_local(vec3_sub_local(target, eye));
    Vector3D s = vec3_normalize_local(vec3_cross_local(f, up));
    Vector3D u = vec3_cross_local(s, f);

    Mat4 out = mat4_identity();
    out.m[0] = s.x;
    out.m[4] = s.y;
    out.m[8] = s.z;
    out.m[1] = u.x;
    out.m[5] = u.y;
    out.m[9] = u.z;
    out.m[2] = -f.x;
    out.m[6] = -f.y;
    out.m[10] = -f.z;
    out.m[12] = -vec3_dot_local(s, eye);
    out.m[13] = -vec3_dot_local(u, eye);
    out.m[14] = vec3_dot_local(f, eye);
    return out;
}

Mat3 mat4_normal_matrix(Mat4 model)
{
    // Upper-left 3x3 entries a[row][col] = model.m[col * 4 + row]
    float a00 = model.m[0], a01 = model.m[4], a02 = model.m[8];
    float a10 = model.m[1], a11 = model.m[5], a12 = model.m[9];
    float a20 = model.m[2], a21 = model.m[6], a22 = model.m[10];

    float c00 = a11 * a22 - a12 * a21;
    float c01 = -(a10 * a22 - a12 * a20);
    float c02 = a10 * a21 - a11 * a20;

    float c10 = -(a01 * a22 - a02 * a21);
    float c11 = a00 * a22 - a02 * a20;
    float c12 = -(a00 * a21 - a01 * a20);

    float c20 = a01 * a12 - a02 * a11;
    float c21 = -(a00 * a12 - a02 * a10);
    float c22 = a00 * a11 - a01 * a10;

    float det = a00 * c00 + a01 * c01 + a02 * c02;
    if (fabsf(det) <= 1e-12f) {
        Mat3 id = {{1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}};
        return id;
    }

    float inv_det = 1.0f / det;
    // Column-major storage of cofactor matrix divided by det equals (A^-1)^T
    Mat3 out = {{
        c00 * inv_det,
        c10 * inv_det,
        c20 * inv_det,
        c01 * inv_det,
        c11 * inv_det,
        c21 * inv_det,
        c02 * inv_det,
        c12 * inv_det,
        c22 * inv_det,
    }};
    return out;
}

Vector3D mat4_transform_point(Mat4 m, Vector3D p)
{
    return (Vector3D){
        m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
        m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
        m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14],
    };
}

Vector3D mat3_transform_vec(Mat3 m, Vector3D v)
{
    return (Vector3D){
        m.m[0] * v.x + m.m[3] * v.y + m.m[6] * v.z,
        m.m[1] * v.x + m.m[4] * v.y + m.m[7] * v.z,
        m.m[2] * v.x + m.m[5] * v.y + m.m[8] * v.z,
    };
}

ViewportRect render_compute_viewport(int fb_width, int fb_height, float target_aspect)
{
    if (fb_width <= 0 || fb_height <= 0 || target_aspect <= 0.0f) {
        return (ViewportRect){0, 0, 0, 0};
    }

    float fb_aspect = (float)fb_width / (float)fb_height;
    ViewportRect vp;

    if (fb_aspect > target_aspect) {
        vp.height = fb_height;
        vp.width = (int)floorf((float)fb_height * target_aspect + 0.5f);
        if (vp.width > fb_width) vp.width = fb_width;
        if (vp.width < 1) vp.width = 1;
        vp.x = (fb_width - vp.width) / 2;
        vp.y = 0;
    } else {
        vp.width = fb_width;
        vp.height = (int)floorf((float)fb_width / target_aspect + 0.5f);
        if (vp.height > fb_height) vp.height = fb_height;
        if (vp.height < 1) vp.height = 1;
        vp.x = 0;
        vp.y = (fb_height - vp.height) / 2;
    }
    return vp;
}

float render_clamp_aspect(int fb_width, int fb_height, float min_aspect, float max_aspect)
{
    if (max_aspect <= 0.0f) return 1.0f;
    if (min_aspect <= 0.0f || min_aspect > max_aspect) min_aspect = max_aspect;
    if (fb_width <= 0 || fb_height <= 0) return max_aspect;

    float aspect = (float)fb_width / (float)fb_height;
    if (aspect < min_aspect) return min_aspect;
    if (aspect > max_aspect) return max_aspect;
    return aspect;
}

float render_fovy_for_aspect(float base_fovy_deg, float base_aspect, float actual_aspect)
{
    if (base_fovy_deg <= 0.0f || base_fovy_deg >= 180.0f || base_aspect <= 0.0f || actual_aspect <= 0.0f) {
        return base_fovy_deg;
    }
    if (fabsf(actual_aspect - base_aspect) <= 1e-6f) {
        return base_fovy_deg;
    }
    float tan_half = tanf(base_fovy_deg * 0.5f * MAT4_DEG_TO_RAD) * (base_aspect / actual_aspect);
    return 2.0f * atanf(tan_half) / MAT4_DEG_TO_RAD;
}

void render_compute_2d_bounds(
    float virtual_width, float virtual_height, float aspect, float* out_top, float* out_bottom
)
{
    float top = 0.0f;
    float bottom = virtual_height;
    if (virtual_width > 0.0f && virtual_height > 0.0f && aspect > 0.0f) {
        float visible_height = virtual_width / aspect;
        if (visible_height > virtual_height + 1e-3f) {
            float pad = (visible_height - virtual_height) * 0.5f;
            top = -pad;
            bottom = virtual_height + pad;
        }
    }
    if (out_top) *out_top = top;
    if (out_bottom) *out_bottom = bottom;
}

int render_surface_to_virtual_2d(
    float norm_x, float norm_y, int fb_width, int fb_height, float virtual_width, float virtual_height,
    float min_aspect, float max_aspect, float* out_x, float* out_y
)
{
    if (out_x) *out_x = 0.0f;
    if (out_y) *out_y = 0.0f;
    if (fb_width <= 0 || fb_height <= 0 || virtual_width <= 0.0f || virtual_height <= 0.0f) {
        return 0;
    }

    float aspect = render_clamp_aspect(fb_width, fb_height, min_aspect, max_aspect);
    ViewportRect vp = render_compute_viewport(fb_width, fb_height, aspect);
    if (vp.width <= 0 || vp.height <= 0) {
        return 0;
    }

    float top = 0.0f;
    float bottom = virtual_height;
    render_compute_2d_bounds(virtual_width, virtual_height, aspect, &top, &bottom);

    float px = norm_x * (float)fb_width;
    float py_top = norm_y * (float)fb_height;
    float vp_top = (float)(fb_height - (vp.y + vp.height));

    float u = (px - (float)vp.x) / (float)vp.width;
    float v = (py_top - vp_top) / (float)vp.height;

    if (out_x) *out_x = u * virtual_width;
    if (out_y) *out_y = top + v * (bottom - top);

    return (u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f) ? 1 : 0;
}

ViewportRect render_virtual_to_scissor(
    float x, float y, float w, float h, int fb_width, int fb_height, float virtual_width, float virtual_height,
    float min_aspect, float max_aspect
)
{
    if (fb_width <= 0 || fb_height <= 0 || w <= 0.0f || h <= 0.0f || virtual_width <= 0.0f || virtual_height <= 0.0f) {
        return (ViewportRect){0, 0, 0, 0};
    }

    float aspect = render_clamp_aspect(fb_width, fb_height, min_aspect, max_aspect);
    ViewportRect vp = render_compute_viewport(fb_width, fb_height, aspect);
    if (vp.width <= 0 || vp.height <= 0) {
        return (ViewportRect){0, 0, 0, 0};
    }

    float top = 0.0f;
    float bottom = virtual_height;
    render_compute_2d_bounds(virtual_width, virtual_height, aspect, &top, &bottom);
    float span_y = bottom - top;
    if (span_y <= 0.0f) {
        return (ViewportRect){0, 0, 0, 0};
    }

    float vp_top = (float)(fb_height - (vp.y + vp.height));
    float px0 = (float)vp.x + (x / virtual_width) * (float)vp.width;
    float px1 = (float)vp.x + ((x + w) / virtual_width) * (float)vp.width;
    float py0_top = vp_top + ((y - top) / span_y) * (float)vp.height;
    float py1_top = vp_top + ((y + h - top) / span_y) * (float)vp.height;

    int ix0 = (int)floorf(px0 + 0.5f);
    int ix1 = (int)floorf(px1 + 0.5f);
    int iy0 = fb_height - (int)floorf(py1_top + 0.5f);
    int iy1 = fb_height - (int)floorf(py0_top + 0.5f);

    int vp_x1 = vp.x + vp.width;
    int vp_y1 = vp.y + vp.height;
    if (ix0 < vp.x) ix0 = vp.x;
    if (ix1 > vp_x1) ix1 = vp_x1;
    if (iy0 < vp.y) iy0 = vp.y;
    if (iy1 > vp_y1) iy1 = vp_y1;

    if (ix1 <= ix0 || iy1 <= iy0) {
        return (ViewportRect){0, 0, 0, 0};
    }
    return (ViewportRect){ix0, iy0, ix1 - ix0, iy1 - iy0};
}
