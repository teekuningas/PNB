#include "render.h"

#ifdef NO_RENDER

int render_init(void)
{
    return 0;
}

void render_shutdown(void)
{
}

void render_begin_frame(const ScreenGeometry* screen)
{
    (void)screen;
}

void render_end_frame(void)
{
}

void render_clear_depth(void)
{
}

void render_blur_screen(const ScreenGeometry* screen, float radius)
{
    (void)screen;
    (void)radius;
}

RenderTexture render_create_texture(
    int width, int height, RenderTextureFormat format, const unsigned char* pixels, RenderTextureParams params
)
{
    (void)width;
    (void)height;
    (void)format;
    (void)pixels;
    (void)params;
    // Every texture is accepted, as the GL build accepts it, so a headless app takes the paths a window does.
    static RenderTexture next_texture = RENDER_INVALID_TEXTURE;
    if (++next_texture == RENDER_INVALID_TEXTURE) ++next_texture;
    return next_texture;
}

void render_update_texture(
    RenderTexture texture, int width, int height, RenderTextureFormat format, const unsigned char* pixels,
    int generate_mipmaps
)
{
    (void)texture;
    (void)width;
    (void)height;
    (void)format;
    (void)pixels;
    (void)generate_mipmaps;
}

void render_destroy_texture(RenderTexture texture)
{
    (void)texture;
}

RenderMesh render_create_mesh(const MeshObject* mesh)
{
    (void)mesh;
    return RENDER_INVALID_MESH;
}

void render_destroy_mesh(RenderMesh mesh)
{
    (void)mesh;
}

RenderMesh render_create_moving_mesh(
    int corner_count, const float* corner_uvs, int triangle_count, const unsigned short* triangles
)
{
    (void)corner_count;
    (void)corner_uvs;
    (void)triangle_count;
    (void)triangles;
    return RENDER_INVALID_MESH;
}

void render_move_mesh(RenderMesh mesh, const float* corner_points, const float* corner_normals)
{
    (void)mesh;
    (void)corner_points;
    (void)corner_normals;
}

RenderCrowdMesh render_create_crowd_mesh(const RenderCrowdVertex* verts, int vertex_count)
{
    (void)verts;
    (void)vertex_count;
    return RENDER_INVALID_CROWD_MESH;
}

void render_destroy_crowd_mesh(RenderCrowdMesh mesh)
{
    (void)mesh;
}

void begin_3d_render(const ScreenGeometry* screen)
{
    (void)screen;
}

void render_set_3d_camera(Vector3D eye, Vector3D target, Vector3D up)
{
    (void)eye;
    (void)target;
    (void)up;
}

void render_set_scene_light(const SceneLight* light)
{
    (void)light;
}

void render_draw_sky_dome(float time_seconds)
{
    (void)time_seconds;
}

void render_set_depth_write(int enabled)
{
    (void)enabled;
}

void render_draw_mesh(RenderMesh mesh, RenderTexture texture, Mat4 model, RenderShadingMode shading)
{
    (void)mesh;
    (void)texture;
    (void)model;
    (void)shading;
}

void render_draw_mesh_color(RenderMesh mesh, Mat4 model, float r, float g, float b, float a)
{
    (void)mesh;
    (void)model;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
}

void render_draw_crowd(RenderCrowdMesh mesh, const RenderCrowdParams* params)
{
    (void)mesh;
    (void)params;
}

void render_draw_effects(const RenderEffectVertex* verts, int vertex_count)
{
    (void)verts;
    (void)vertex_count;
}

void begin_2d_render(const ScreenGeometry* screen)
{
    (void)screen;
}

void render_set_scissor_2d(const ScreenGeometry* screen, float x, float y, float width, float height)
{
    (void)screen;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
}

void render_clear_scissor_2d(void)
{
}

int render_scissor_2d(ScreenRect* out)
{
    (void)out;
    return 0;
}

void draw_texture_2d(RenderTexture texture, float x, float y, float width, float height)
{
    (void)texture;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
}

void render_draw_rect_2d(float x, float y, float width, float height, float r, float g, float b, float a)
{
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
}

void render_draw_quad_2d(
    float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float r, float g, float b, float a
)
{
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    (void)x2;
    (void)y2;
    (void)x3;
    (void)y3;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
}

void render_draw_font_quads_2d(
    RenderTexture font_texture, const FontQuad* quads, int count, float r, float g, float b, float a
)
{
    (void)font_texture;
    (void)quads;
    (void)count;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
}

#else /* !NO_RENDER */

#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "log.h"

#ifdef __EMSCRIPTEN__
#include <GLES2/gl2.h>
// Keep WebGL 1 vertex shaders at GLSL ES 1.00's mandatory highp default (for 2D coords > 1024
// and 3D depth precision), while matching varying precision to what the fragment stage supports.
#define VERT_SHADER_HEADER                                                                                             \
    "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"                                                                              \
    "#define PNB_VARYING_PREC highp\n"                                                                                 \
    "#else\n"                                                                                                          \
    "#define PNB_VARYING_PREC mediump\n"                                                                               \
    "#endif\n"
#define FRAG_SHADER_HEADER                                                                                             \
    "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"                                                                              \
    "precision highp float;\n"                                                                                         \
    "#define PNB_VARYING_PREC highp\n"                                                                                 \
    "#else\n"                                                                                                          \
    "precision mediump float;\n"                                                                                       \
    "#define PNB_VARYING_PREC mediump\n"                                                                               \
    "#endif\n"
#else
#include <GL/glew.h>
#define VERT_SHADER_HEADER "#version 120\n#define PNB_VARYING_PREC\n"
#define FRAG_SHADER_HEADER "#version 120\n#define PNB_VARYING_PREC\n"
#endif

#include "display.h"

#define MAX_RENDER_MESHES 512
#define MAX_CROWD_MESHES 8
#define BATCH_2D_MAX_QUADS 256
#define BATCH_2D_MAX_VERTS (BATCH_2D_MAX_QUADS * 4)
#define BATCH_2D_MAX_INDICES (BATCH_2D_MAX_QUADS * 6)
#define EFFECT_MAX_VERTS 4096

#define ATTR_POS 0
#define ATTR_UV 1
#define ATTR_NORMAL 2
#define ATTR_COLOR 3
#define ATTR_ANIM 4

typedef struct {
    float pos[3];
    float normal[3];
    float uv[2];
} RenderVertex3D;

typedef struct {
    float pos[2];
    float uv[2];
} RenderVertex2D;

typedef struct {
    GLuint vbo;
    GLsizei vertex_count;
    int in_use;
    // A moving mesh's: its triangles over its corners, and its corners as last moved (their places in the texture
    // kept).
    GLuint ibo;
    GLsizei index_count;
    RenderVertex3D* corners;
} MeshSlot;

typedef enum {
    PASS_NONE = 0,
    PASS_3D = 1,
    PASS_SKY = 2,
    PASS_SHADOW = 3,
    PASS_CROWD = 4,
    PASS_2D = 5,
    PASS_EFFECT = 6,
} RenderPass;

typedef struct {
    int initialized;
    int has_stencil;

    // 3D lit/unlit shader program and uniform locations
    GLuint prog_3d;
    GLint u3d_mvp;
    GLint u3d_model;
    GLint u3d_normal_mat;
    GLint u3d_camera_pos;
    GLint u3d_sun_dir;
    GLint u3d_sun_color;
    GLint u3d_sky_ambient;
    GLint u3d_ground_ambient;
    GLint u3d_sky_horizon;
    GLint u3d_sun_glow;
    GLint u3d_haze_params; // (start, end, max, mix)
    GLint u3d_lit;
    GLint u3d_use_tex;
    GLint u3d_color;
    GLint u3d_tex;

    // Procedural sky dome shader program and uniform locations
    GLuint prog_sky;
    GLint usky_cam_right;
    GLint usky_cam_up;
    GLint usky_cam_forward;
    GLint usky_tan_half_fov;
    GLint usky_sun_dir;
    GLint usky_zenith;
    GLint usky_horizon;
    GLint usky_sun_glow;
    GLint usky_time;

    // Planar shadow projection shader program and uniform locations
    GLuint prog_shadow;
    GLint ush_view_proj;
    GLint ush_model;
    GLint ush_sun_dir;
    GLint ush_shadow_y;
    GLint ush_camera_pos;
    GLint ush_shadow_color;
    GLint ush_haze_params; // (start, end, max)

    // GPU-animated stadium crowd shader program and uniform locations
    GLuint prog_crowd;
    GLint ucr_view_proj;
    GLint ucr_camera_pos;
    GLint ucr_sun_dir;
    GLint ucr_sun_color;
    GLint ucr_sky_ambient;
    GLint ucr_ground_ambient;
    GLint ucr_sky_horizon;
    GLint ucr_sun_glow;
    GLint ucr_haze_params;
    GLint ucr_mood; // (time_seconds, liveliness)
    GLint ucr_applause; // (level, envelope)
    GLint ucr_clap_groups; // (home, away, neutral)
    GLint ucr_home_primary;
    GLint ucr_home_accent;
    GLint ucr_away_primary;
    GLint ucr_away_accent;

    // Soft effects (the ball's marks): straight-alpha coloured triangles, faded into the haze
    GLuint prog_effect;
    GLint ufx_view_proj;
    GLint ufx_camera_pos;
    GLint ufx_haze_params;
    GLint ufx_sky_horizon;
    GLuint effect_vbo;

    // 2D shader program and uniform locations
    GLuint prog_2d;
    GLint u2d_proj;
    GLint u2d_tex;
    GLint u2d_color;

    // Separable Gaussian screen blur pass (half-res FBO + viewport copy texture)
    GLuint prog_blur;
    GLint ublur_tex;
    GLint ublur_step;
    GLuint blur_src_tex;
    GLuint blur_tmp_tex;
    GLuint blur_fbo;
    int blur_src_w;
    int blur_src_h;
    int blur_tmp_w;
    int blur_tmp_h;

    // Shared GPU helpers
    GLuint white_texture;
    GLuint sky_vbo;
    GLuint batch_vbo;
    GLuint batch_ibo;

    // 3D mesh VBO table (1-based RenderMesh handle -> meshes[handle - 1])
    MeshSlot meshes[MAX_RENDER_MESHES];
    MeshSlot crowd_meshes[MAX_CROWD_MESHES];

    // Cached matrices, camera basis, & single scene light
    Mat4 proj_3d;
    Mat4 view_3d;
    Mat4 view_proj_3d;
    Mat4 proj_2d;
    ScreenRect projected_frame; // the frame and view the projections below were made for
    ScreenRect projected_view;
    int proj_2d_dirty;
    Vector3D camera_pos;
    Vector3D cam_right;
    Vector3D cam_up;
    Vector3D cam_forward;
    SceneLight light;
    int light_dirty_3d;
    int light_dirty_shadow;
    int light_dirty_crowd;
    int light_dirty_effect;
    int camera_dirty_3d;
    int camera_dirty_shadow;
    int camera_dirty_crowd;
    int camera_dirty_effect;

    // Cached GL state (avoids redundant driver calls)
    RenderPass active_pass;
    GLuint bound_vbo;
    GLuint bound_texture;
    int depth_write_enabled;
    int blend_enabled;
    int scissor_enabled;
    ScreenRect scissor_frame; // the clip as the 2D pass set it, in frame units
    int last_shading;
    ViewportRect viewport;

    // 2D dynamic quad batch
    RenderVertex2D batch_verts[BATCH_2D_MAX_VERTS];
    int batch_quad_count;
    GLuint batch_texture;
    int batch_blend;
    float batch_color[4];
} RenderBackend;

static RenderBackend rb;

static const char* VERT_3D_SRC = VERT_SHADER_HEADER "attribute vec3 a_pos;\n"
                                                    "attribute vec2 a_uv;\n"
                                                    "attribute vec3 a_normal;\n"
                                                    "uniform mat4 u_mvp;\n"
                                                    "uniform mat4 u_model;\n"
                                                    "uniform mat3 u_normal_mat;\n"
                                                    "varying PNB_VARYING_PREC vec2 v_uv;\n"
                                                    "varying PNB_VARYING_PREC vec3 v_world_pos;\n"
                                                    "varying PNB_VARYING_PREC vec3 v_normal;\n"
                                                    "void main() {\n"
                                                    "    gl_Position = u_mvp * vec4(a_pos, 1.0);\n"
                                                    "    v_uv = a_uv;\n"
                                                    "    v_world_pos = (u_model * vec4(a_pos, 1.0)).xyz;\n"
                                                    "    v_normal = u_normal_mat * a_normal;\n"
                                                    "}\n";

static const char* FRAG_3D_SRC =
    FRAG_SHADER_HEADER "uniform sampler2D u_tex;\n"
                       "uniform vec4 u_color;\n"
                       "uniform float u_use_tex;\n"
                       "uniform float u_lit;\n"
                       "uniform vec3 u_camera_pos;\n"
                       "uniform vec3 u_sun_dir;\n"
                       "uniform vec3 u_sun_color;\n"
                       "uniform vec3 u_sky_ambient;\n"
                       "uniform vec3 u_ground_ambient;\n"
                       "uniform vec3 u_sky_horizon;\n"
                       "uniform vec3 u_sun_glow;\n"
                       "uniform vec4 u_haze_params;\n"
                       "varying PNB_VARYING_PREC vec2 v_uv;\n"
                       "varying PNB_VARYING_PREC vec3 v_world_pos;\n"
                       "varying PNB_VARYING_PREC vec3 v_normal;\n"
                       "void main() {\n"
                       "    vec4 texel = mix(vec4(1.0), texture2D(u_tex, v_uv), u_use_tex);\n"
                       "    vec3 n = normalize(v_normal);\n"
                       "    float ndotl = max(dot(n, u_sun_dir), 0.0);\n"
                       "    vec3 ambient = mix(u_ground_ambient, u_sky_ambient, n.y * 0.5 + 0.5);\n"
                       "    vec3 light = ambient + u_sun_color * ndotl;\n"
                       "    vec3 base = texel.rgb * u_color.rgb;\n"
                       "    vec3 shaded = base * mix(vec3(1.0), light, u_lit);\n"
                       "    vec3 over = max(shaded - vec3(0.85), vec3(0.0));\n"
                       "    shaded = min(shaded, vec3(0.85)) + over / (vec3(1.0) + over * 3.0);\n"
                       "    vec3 to_frag = v_world_pos - u_camera_pos;\n"
                       "    float dist = length(to_frag);\n"
                       "    float haze_span = max(u_haze_params.y - u_haze_params.x, 1.0);\n"
                       "    float ht = clamp((dist - u_haze_params.x) / haze_span, 0.0, 1.0);\n"
                       "    ht = ht * ht * (3.0 - 2.0 * ht) * u_haze_params.z * u_haze_params.w;\n"
                       "    vec2 vxz = to_frag.xz;\n"
                       "    float vxz_len = max(length(vxz), 0.0001);\n"
                       "    vec2 sxz = u_sun_dir.xz;\n"
                       "    float sxz_len = max(length(sxz), 0.0001);\n"
                       "    float sun_az = max(dot(vxz / vxz_len, sxz / sxz_len), 0.0);\n"
                       "    float sun_az3 = sun_az * sun_az * sun_az;\n"
                       "    vec3 haze_col = u_sky_horizon + u_sun_glow * (0.18 * sun_az3);\n"
                       "    shaded = mix(shaded, haze_col, ht);\n"
                       "    gl_FragColor = vec4(shaded, texel.a * u_color.a);\n"
                       "}\n";

static const char* VERT_SKY_SRC =
    VERT_SHADER_HEADER "attribute vec2 a_pos;\n"
                       "uniform vec3 u_cam_right;\n"
                       "uniform vec3 u_cam_up;\n"
                       "uniform vec3 u_cam_forward;\n"
                       "uniform vec2 u_tan_half_fov;\n"
                       "varying PNB_VARYING_PREC vec3 v_ray_dir;\n"
                       "void main() {\n"
                       "    gl_Position = vec4(a_pos, 1.0, 1.0);\n"
                       "    v_ray_dir = u_cam_forward + a_pos.x * u_tan_half_fov.x * u_cam_right +\n"
                       "                a_pos.y * u_tan_half_fov.y * u_cam_up;\n"
                       "}\n";

static const char* FRAG_SKY_SRC =
    FRAG_SHADER_HEADER "uniform vec3 u_sun_dir;\n"
                       "uniform vec3 u_sky_zenith;\n"
                       "uniform vec3 u_sky_horizon;\n"
                       "uniform vec3 u_sun_glow;\n"
                       "uniform float u_sky_time;\n"
                       "varying PNB_VARYING_PREC vec3 v_ray_dir;\n"
                       "float hash21(vec2 p) {\n"
                       "    p = mod(p, 64.0);\n"
                       "    vec3 p3 = fract(vec3(p.xyx) * 0.1031);\n"
                       "    p3 += dot(p3, p3.yzx + 33.33);\n"
                       "    return fract((p3.x + p3.y) * p3.z);\n"
                       "}\n"
                       "float vnoise(vec2 p) {\n"
                       "    vec2 i = floor(p);\n"
                       "    vec2 f = fract(p);\n"
                       "    vec2 u = f * f * (3.0 - 2.0 * f);\n"
                       "    float a = hash21(i);\n"
                       "    float b = hash21(i + vec2(1.0, 0.0));\n"
                       "    float c = hash21(i + vec2(0.0, 1.0));\n"
                       "    float d = hash21(i + vec2(1.0, 1.0));\n"
                       "    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);\n"
                       "}\n"
                       "float cloud_fbm(vec2 p) {\n"
                       "    float v = 0.0;\n"
                       "    float amp = 0.52;\n"
                       "    mat2 rot = mat2(0.8, 0.6, -0.6, 0.8);\n"
                       "    for (int i = 0; i < 4; i++) {\n"
                       "        v += amp * vnoise(p);\n"
                       "        p = rot * p * 2.03 + vec2(7.3, 13.1);\n"
                       "        amp *= 0.5;\n"
                       "    }\n"
                       "    return v;\n"
                       "}\n"
                       "void main() {\n"
                       "    vec3 d = normalize(v_ray_dir);\n"
                       "    float h = clamp(d.y, 0.0, 1.0);\n"
                       "    float grad = pow(max(h, 0.0001), 0.48);\n"
                       "    vec3 mid_sky = mix(u_sky_horizon, u_sky_zenith, 0.42) + vec3(-0.04, 0.05, 0.11);\n"
                       "    vec3 low_band = mix(u_sky_horizon, mid_sky, smoothstep(0.0, 0.24, h));\n"
                       "    vec3 sky = mix(low_band, u_sky_zenith, smoothstep(0.14, 0.85, grad));\n"
                       "    float sun_dot = max(dot(d, u_sun_dir), 0.0);\n"
                       "    vec2 dxz = d.xz;\n"
                       "    float dxz_len = max(length(dxz), 0.0001);\n"
                       "    vec2 sxz = u_sun_dir.xz;\n"
                       "    float sxz_len = max(length(sxz), 0.0001);\n"
                       "    float sun_az = max(dot(dxz / dxz_len, sxz / sxz_len), 0.0);\n"
                       "    float sun_az3 = sun_az * sun_az * sun_az;\n"
                       "    float horiz_band = (1.0 - grad) * (1.0 - grad * 0.35);\n"
                       "    sky += u_sun_glow * (0.20 * sun_az3 * horiz_band);\n"
                       "    float halo = pow(max(sun_dot, 0.0001), 20.0);\n"
                       "    float disc = smoothstep(0.9982, 0.9992, sun_dot);\n"
                       "    sky += u_sun_glow * (0.45 * halo) + vec3(1.0, 0.97, 0.88) * (0.95 * disc);\n"
                       "    float cloud_mask = smoothstep(0.03, 0.16, h);\n"
                       "    if (cloud_mask > 0.001) {\n"
                       "        vec2 cuv = d.xz / (h + 0.22) * 0.95 + vec2(0.007, 0.003) * u_sky_time;\n"
                       "        float c0 = cloud_fbm(cuv);\n"
                       "        float c1 = cloud_fbm(cuv + (sxz / sxz_len) * 0.14);\n"
                       "        float puff = smoothstep(0.49, 0.68, c0) * cloud_mask;\n"
                       "        float shade = clamp((c0 - c1) * 3.0 + 0.60, 0.0, 1.0);\n"
                       "        vec3 cloud_dark = mix(u_sky_zenith, u_sky_horizon, 0.50);\n"
                       "        vec3 cloud_lit = vec3(1.0, 0.98, 0.92) + u_sun_glow * (0.22 * sun_dot * sun_dot);\n"
                       "        vec3 cloud_col = mix(cloud_dark, cloud_lit, shade);\n"
                       "        sky = mix(sky, cloud_col, puff * 0.84);\n"
                       "    }\n"
                       "    float below = smoothstep(0.0, -0.08, d.y);\n"
                       "    sky = mix(sky, u_sky_horizon * 0.88, below);\n"
                       "    gl_FragColor = vec4(min(sky, vec3(1.0)), 1.0);\n"
                       "}\n";

static const char* VERT_SHADOW_SRC = VERT_SHADER_HEADER "attribute vec3 a_pos;\n"
                                                        "uniform mat4 u_view_proj;\n"
                                                        "uniform mat4 u_model;\n"
                                                        "uniform vec3 u_sun_dir;\n"
                                                        "uniform float u_shadow_y;\n"
                                                        "varying PNB_VARYING_PREC vec3 v_world_pos;\n"
                                                        "void main() {\n"
                                                        "    vec3 wp = (u_model * vec4(a_pos, 1.0)).xyz;\n"
                                                        "    float h = max(wp.y - u_shadow_y, 0.0);\n"
                                                        "    float sy = max(u_sun_dir.y, 0.05);\n"
                                                        "    vec2 xz = wp.xz - (u_sun_dir.xz / sy) * h;\n"
                                                        "    v_world_pos = vec3(xz.x, u_shadow_y, xz.y);\n"
                                                        "    gl_Position = u_view_proj * vec4(v_world_pos, 1.0);\n"
                                                        "}\n";

static const char* FRAG_SHADOW_SRC =
    FRAG_SHADER_HEADER "uniform vec3 u_camera_pos;\n"
                       "uniform vec4 u_shadow_color;\n"
                       "uniform vec3 u_haze_params;\n"
                       "varying PNB_VARYING_PREC vec3 v_world_pos;\n"
                       "void main() {\n"
                       "    float dist = length(v_world_pos - u_camera_pos);\n"
                       "    float haze_span = max(u_haze_params.y - u_haze_params.x, 1.0);\n"
                       "    float ht = clamp((dist - u_haze_params.x) / haze_span, 0.0, 1.0);\n"
                       "    ht = ht * ht * (3.0 - 2.0 * ht) * u_haze_params.z;\n"
                       "    gl_FragColor = vec4(u_shadow_color.rgb, u_shadow_color.a * (1.0 - ht));\n"
                       "}\n";

static const char* VERT_CROWD_SRC = VERT_SHADER_HEADER
    "attribute vec3 a_pos;\n"
    "attribute vec3 a_normal;\n"
    "attribute vec3 a_color;\n"
    "attribute vec4 a_anim;\n"
    "uniform mat4 u_view_proj;\n"
    "uniform vec2 u_mood;\n"
    "uniform vec2 u_applause;\n"
    "uniform vec3 u_clap_groups;\n"
    "uniform vec3 u_home_primary;\n"
    "uniform vec3 u_home_accent;\n"
    "uniform vec3 u_away_primary;\n"
    "uniform vec3 u_away_accent;\n"
    "varying PNB_VARYING_PREC vec3 v_world_pos;\n"
    "varying PNB_VARYING_PREC vec3 v_normal;\n"
    "varying PNB_VARYING_PREC vec3 v_color;\n"
    "void main() {\n"
    "    float seed = a_anim.x;\n"
    "    float part = a_anim.y;\n"
    "    float alleg = a_anim.z;\n"
    "    float role = a_anim.w;\n"
    "    float t = u_mood.x;\n"
    "    float lively = u_mood.y;\n"
    "    float level = u_applause.x;\n"
    "    float env = u_applause.y;\n"
    "    float phase = seed * 6.2831853;\n"
    "    float idle = sin(t * (1.7 + seed * 0.6) + phase);\n"
    "    bool cheer = level > 1.5;\n"
    "    float joins = alleg > 0.5 ? u_clap_groups.x : (alleg < -0.5 ? u_clap_groups.y : u_clap_groups.z);\n"
    "    float clapping = joins * smoothstep(seed * 0.35, seed * 0.35 + 0.25, env);\n"
    "    float standing = cheer ? clapping : 0.0;\n"
    "    float beat = max(sin(t * (10.5 + seed * 3.0) + phase), 0.0);\n"
    "    vec3 p = a_pos;\n"
    "    if (part > 0.25) {\n"
    "        p.y += standing * 0.36;\n"
    "        p.x += idle * 0.045 * lively;\n"
    "        p.z += cos(t * 1.5 + phase) * 0.025 * lively;\n"
    "    }\n"
    "    if (part > 0.75) {\n"
    "        float arm_sign = (part > 1.5) ? 1.0 : -1.0;\n"
    "        float hands = clapping * (0.16 + 0.26 * step(1.5, level));\n"
    "        p.y += hands;\n"
    "        p.x -= arm_sign * 0.09 * clapping * beat;\n"
    "    }\n"
    "    vec3 col = a_color;\n"
    "    if (role > 0.5 && role < 1.5) col = u_home_primary;\n"
    "    else if (role >= 1.5 && role < 2.5) col = u_home_accent;\n"
    "    else if (role >= 2.5 && role < 3.5) col = u_away_primary;\n"
    "    else if (role >= 3.5) col = u_away_accent;\n"
    "    v_world_pos = p;\n"
    "    v_normal = a_normal;\n"
    "    v_color = col;\n"
    "    gl_Position = u_view_proj * vec4(p, 1.0);\n"
    "}\n";

static const char* FRAG_CROWD_SRC =
    FRAG_SHADER_HEADER "uniform vec3 u_camera_pos;\n"
                       "uniform vec3 u_sun_dir;\n"
                       "uniform vec3 u_sun_color;\n"
                       "uniform vec3 u_sky_ambient;\n"
                       "uniform vec3 u_ground_ambient;\n"
                       "uniform vec3 u_sky_horizon;\n"
                       "uniform vec3 u_sun_glow;\n"
                       "uniform vec3 u_haze_params;\n"
                       "varying PNB_VARYING_PREC vec3 v_world_pos;\n"
                       "varying PNB_VARYING_PREC vec3 v_normal;\n"
                       "varying PNB_VARYING_PREC vec3 v_color;\n"
                       "void main() {\n"
                       "    vec3 n = normalize(v_normal);\n"
                       "    float ndotl = max(dot(n, u_sun_dir), 0.0);\n"
                       "    vec3 ambient = mix(u_ground_ambient, u_sky_ambient, n.y * 0.5 + 0.5);\n"
                       "    vec3 shaded = v_color * (ambient + u_sun_color * ndotl);\n"
                       "    vec3 over = max(shaded - vec3(0.85), vec3(0.0));\n"
                       "    shaded = min(shaded, vec3(0.85)) + over / (vec3(1.0) + over * 3.0);\n"
                       "    vec3 to_frag = v_world_pos - u_camera_pos;\n"
                       "    float dist = length(to_frag);\n"
                       "    float haze_span = max(u_haze_params.y - u_haze_params.x, 1.0);\n"
                       "    float ht = clamp((dist - u_haze_params.x) / haze_span, 0.0, 1.0);\n"
                       "    ht = ht * ht * (3.0 - 2.0 * ht) * u_haze_params.z;\n"
                       "    vec2 vxz = to_frag.xz;\n"
                       "    float vxz_len = max(length(vxz), 0.0001);\n"
                       "    vec2 sxz = u_sun_dir.xz;\n"
                       "    float sxz_len = max(length(sxz), 0.0001);\n"
                       "    float sun_az = max(dot(vxz / vxz_len, sxz / sxz_len), 0.0);\n"
                       "    float sun_az3 = sun_az * sun_az * sun_az;\n"
                       "    vec3 haze_col = u_sky_horizon + u_sun_glow * (0.18 * sun_az3);\n"
                       "    shaded = mix(shaded, haze_col, ht);\n"
                       "    gl_FragColor = vec4(shaded, 1.0);\n"
                       "}\n";

static const char* VERT_EFFECT_SRC = VERT_SHADER_HEADER "attribute vec3 a_pos;\n"
                                                        "attribute vec4 a_color;\n"
                                                        "uniform mat4 u_view_proj;\n"
                                                        "varying PNB_VARYING_PREC vec3 v_world_pos;\n"
                                                        "varying PNB_VARYING_PREC vec4 v_color;\n"
                                                        "void main() {\n"
                                                        "    v_world_pos = a_pos;\n"
                                                        "    v_color = a_color;\n"
                                                        "    gl_Position = u_view_proj * vec4(a_pos, 1.0);\n"
                                                        "}\n";

static const char* FRAG_EFFECT_SRC =
    FRAG_SHADER_HEADER "uniform vec3 u_camera_pos;\n"
                       "uniform vec3 u_haze_params;\n"
                       "uniform vec3 u_sky_horizon;\n"
                       "varying PNB_VARYING_PREC vec3 v_world_pos;\n"
                       "varying PNB_VARYING_PREC vec4 v_color;\n"
                       "void main() {\n"
                       "    float dist = length(v_world_pos - u_camera_pos);\n"
                       "    float haze_span = max(u_haze_params.y - u_haze_params.x, 1.0);\n"
                       "    float ht = clamp((dist - u_haze_params.x) / haze_span, 0.0, 1.0);\n"
                       "    ht = ht * ht * (3.0 - 2.0 * ht) * u_haze_params.z;\n"
                       "    gl_FragColor = vec4(mix(v_color.rgb, u_sky_horizon, ht), v_color.a);\n"
                       "}\n";

static const char* VERT_2D_SRC = VERT_SHADER_HEADER "attribute vec2 a_pos;\n"
                                                    "attribute vec2 a_uv;\n"
                                                    "uniform mat4 u_proj;\n"
                                                    "varying PNB_VARYING_PREC vec2 v_uv;\n"
                                                    "void main() {\n"
                                                    "    gl_Position = u_proj * vec4(a_pos, 0.0, 1.0);\n"
                                                    "    v_uv = a_uv;\n"
                                                    "}\n";

static const char* FRAG_2D_SRC = FRAG_SHADER_HEADER "uniform sampler2D u_tex;\n"
                                                    "uniform vec4 u_color;\n"
                                                    "varying PNB_VARYING_PREC vec2 v_uv;\n"
                                                    "void main() {\n"
                                                    "    gl_FragColor = texture2D(u_tex, v_uv) * u_color;\n"
                                                    "}\n";

static const char* VERT_BLUR_SRC = VERT_SHADER_HEADER "attribute vec2 a_pos;\n"
                                                      "varying PNB_VARYING_PREC vec2 v_uv;\n"
                                                      "void main() {\n"
                                                      "    gl_Position = vec4(a_pos, 0.0, 1.0);\n"
                                                      "    v_uv = a_pos * 0.5 + 0.5;\n"
                                                      "}\n";

static const char* FRAG_BLUR_SRC = FRAG_SHADER_HEADER
    "uniform sampler2D u_tex;\n"
    "uniform vec2 u_step;\n"
    "varying PNB_VARYING_PREC vec2 v_uv;\n"
    "void main() {\n"
    "    vec4 sum = texture2D(u_tex, v_uv) * 0.227027;\n"
    "    sum += texture2D(u_tex, clamp(v_uv + u_step * 1.384615, vec2(0.0), vec2(1.0))) * 0.316216;\n"
    "    sum += texture2D(u_tex, clamp(v_uv - u_step * 1.384615, vec2(0.0), vec2(1.0))) * 0.316216;\n"
    "    sum += texture2D(u_tex, clamp(v_uv + u_step * 3.230769, vec2(0.0), vec2(1.0))) * 0.070270;\n"
    "    sum += texture2D(u_tex, clamp(v_uv - u_step * 3.230769, vec2(0.0), vec2(1.0))) * 0.070270;\n"
    "    gl_FragColor = vec4(sum.rgb, 1.0);\n"
    "}\n";

static GLuint compile_shader(GLenum type, const char* source, const char* label)
{
    GLuint shader = glCreateShader(type);
    if (shader == 0) {
        pnb_log(LOG_ERROR, "render: glCreateShader failed for %s", label);
        return 0;
    }
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[512];
        glGetShaderInfoLog(shader, (GLsizei)sizeof(log), NULL, log);
        pnb_log(LOG_ERROR, "render: %s shader compile error: %s", label, log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static GLuint link_program(
    const char* vert_src, const char* frag_src, const char* label, int bind_uv, int bind_normal, int bind_crowd
)
{
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vert_src, label);
    if (vs == 0) return 0;

    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, frag_src, label);
    if (fs == 0) {
        glDeleteShader(vs);
        return 0;
    }

    GLuint prog = glCreateProgram();
    if (prog == 0) {
        glDeleteShader(vs);
        glDeleteShader(fs);
        return 0;
    }

    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glBindAttribLocation(prog, ATTR_POS, "a_pos");
    if (bind_uv) {
        glBindAttribLocation(prog, ATTR_UV, "a_uv");
    }
    if (bind_normal) {
        glBindAttribLocation(prog, ATTR_NORMAL, "a_normal");
    }
    if (bind_crowd) {
        glBindAttribLocation(prog, ATTR_COLOR, "a_color");
        glBindAttribLocation(prog, ATTR_ANIM, "a_anim");
    }
    glLinkProgram(prog);

    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[512];
        glGetProgramInfoLog(prog, (GLsizei)sizeof(log), NULL, log);
        pnb_log(LOG_ERROR, "render: %s program link error: %s", label, log);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

static void bind_texture_cached(GLuint tex)
{
    GLuint effective = (tex != 0) ? tex : rb.white_texture;
    if (rb.bound_texture != effective) {
        glBindTexture(GL_TEXTURE_2D, effective);
        rb.bound_texture = effective;
    }
}

static void set_blend_cached(int enabled)
{
    if (rb.blend_enabled != enabled) {
        if (enabled) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        } else {
            glDisable(GL_BLEND);
        }
        rb.blend_enabled = enabled;
    }
}

static int same_rect(ScreenRect a, ScreenRect b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static void apply_viewport(const ScreenGeometry* screen)
{
    const ViewportRect vp = {0, 0, screen->surface.width_px, screen->surface.height_px};
    if (vp.x != rb.viewport.x || vp.y != rb.viewport.y || vp.width != rb.viewport.width ||
        vp.height != rb.viewport.height) {
        glViewport(vp.x, vp.y, vp.width, vp.height);
        rb.viewport = vp;
    }
    if (!same_rect(screen->frame, rb.projected_frame) || !same_rect(screen->view, rb.projected_view)) {
        const ScreenRect frame = screen->frame;
        rb.proj_3d = screen_projection(screen, 0.231f, 577.5f);
        rb.view_proj_3d = mat4_mul(rb.proj_3d, rb.view_3d);
        rb.camera_dirty_shadow = 1;
        rb.camera_dirty_crowd = 1;
        rb.camera_dirty_effect = 1;
        rb.proj_2d = mat4_ortho(frame.x, frame.x + frame.w, frame.y + frame.h, frame.y, -1.0f, 1.0f);
        rb.projected_frame = frame;
        rb.projected_view = screen->view;
        rb.proj_2d_dirty = 1;
    }
}

static void flush_2d_batch(void)
{
    if (rb.batch_quad_count == 0) {
        return;
    }

    bind_texture_cached(rb.batch_texture);
    set_blend_cached(rb.batch_blend);
    glUniform4f(rb.u2d_color, rb.batch_color[0], rb.batch_color[1], rb.batch_color[2], rb.batch_color[3]);

    if (rb.bound_vbo != rb.batch_vbo) {
        glBindBuffer(GL_ARRAY_BUFFER, rb.batch_vbo);
        glVertexAttribPointer(
            ATTR_POS, 2, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderVertex2D), (const void*)offsetof(RenderVertex2D, pos)
        );
        glVertexAttribPointer(
            ATTR_UV, 2, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderVertex2D), (const void*)offsetof(RenderVertex2D, uv)
        );
        rb.bound_vbo = rb.batch_vbo;
    }

    GLsizeiptr byte_size = (GLsizeiptr)((size_t)rb.batch_quad_count * 4u * sizeof(RenderVertex2D));
    // Orphan previous storage before uploading to avoid implicit CPU/GPU sync stalls.
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(BATCH_2D_MAX_VERTS * sizeof(RenderVertex2D)), NULL, GL_DYNAMIC_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, byte_size, rb.batch_verts);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, rb.batch_ibo);
    glDrawElements(GL_TRIANGLES, rb.batch_quad_count * 6, GL_UNSIGNED_SHORT, (const void*)0);
    rb.batch_quad_count = 0;
}

typedef struct {
    GLuint tex;
    int blend;
    float color[4];
    float x0, y0, x1, y1;
    float u0, v0, u1, v1;
} Quad2D;

static void push_2d_quad(const Quad2D* q)
{
    if (rb.batch_quad_count > 0 &&
        (rb.batch_quad_count >= BATCH_2D_MAX_QUADS || rb.batch_texture != q->tex || rb.batch_blend != q->blend ||
         rb.batch_color[0] != q->color[0] || rb.batch_color[1] != q->color[1] || rb.batch_color[2] != q->color[2] ||
         rb.batch_color[3] != q->color[3])) {
        flush_2d_batch();
    }

    if (rb.batch_quad_count == 0) {
        rb.batch_texture = q->tex;
        rb.batch_blend = q->blend;
        rb.batch_color[0] = q->color[0];
        rb.batch_color[1] = q->color[1];
        rb.batch_color[2] = q->color[2];
        rb.batch_color[3] = q->color[3];
    }

    int base = rb.batch_quad_count * 4;
    // Order: TL -> BL -> BR -> TR (CCW front-facing under Y-down ortho).
    rb.batch_verts[base + 0] = (RenderVertex2D){{q->x0, q->y0}, {q->u0, q->v0}};
    rb.batch_verts[base + 1] = (RenderVertex2D){{q->x0, q->y1}, {q->u0, q->v1}};
    rb.batch_verts[base + 2] = (RenderVertex2D){{q->x1, q->y1}, {q->u1, q->v1}};
    rb.batch_verts[base + 3] = (RenderVertex2D){{q->x1, q->y0}, {q->u1, q->v0}};
    rb.batch_quad_count++;
}

// A mesh's triangles: drawn from its corners by index when it moves, straight from its vertices when it does not.
static void draw_triangles(const MeshSlot* slot)
{
    if (slot->ibo != 0) {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, slot->ibo);
        glDrawElements(GL_TRIANGLES, slot->index_count, GL_UNSIGNED_SHORT, (const void*)0);
    } else {
        glDrawArrays(GL_TRIANGLES, 0, slot->vertex_count);
    }
}

static RenderMesh upload_vbo_3d(const RenderVertex3D* verts, GLsizei vertex_count)
{
    int slot_idx = -1;
    for (int i = 0; i < MAX_RENDER_MESHES; i++) {
        if (!rb.meshes[i].in_use) {
            slot_idx = i;
            break;
        }
    }
    if (slot_idx < 0) {
        pnb_log(LOG_ERROR, "render: mesh slot table full (%d)", MAX_RENDER_MESHES);
        return RENDER_INVALID_MESH;
    }

    GLuint vbo = 0;
    glGenBuffers(1, &vbo);
    if (vbo == 0) {
        return RENDER_INVALID_MESH;
    }
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)vertex_count * sizeof(RenderVertex3D)), verts, GL_STATIC_DRAW);
    // Invalidate cached VBO so the next draw re-binds vertex attribute pointers for this buffer.
    rb.bound_vbo = 0;

    rb.meshes[slot_idx].vbo = vbo;
    rb.meshes[slot_idx].vertex_count = vertex_count;
    rb.meshes[slot_idx].in_use = 1;
    return (RenderMesh)(slot_idx + 1);
}

static void unpack_mesh_vertices(const MeshObject* mesh, RenderVertex3D* out)
{
    unsigned int total_entries = mesh->face_count * 12;
    unsigned int out_idx = 0;
    for (unsigned int i = 0; i < total_entries; i += 4) {
        int pos_i = mesh->face_list[i];
        int norm_i = mesh->face_list[i + 1];
        int uv_i = mesh->face_list[i + 3];

        Vector3D p = {0.0f, 0.0f, 0.0f};
        if (pos_i >= 0 && (unsigned int)pos_i < mesh->position_count) {
            p.x = mesh->positions[3 * pos_i + 0];
            p.y = mesh->positions[3 * pos_i + 1];
            p.z = mesh->positions[3 * pos_i + 2];
        }

        Vector3D n = {0.0f, 1.0f, 0.0f};
        if (norm_i >= 0 && (unsigned int)norm_i < mesh->normal_count) {
            n.x = mesh->normals[3 * norm_i + 0];
            n.y = mesh->normals[3 * norm_i + 1];
            n.z = mesh->normals[3 * norm_i + 2];
        }

        float u = 0.0f;
        float v = 0.0f;
        if (uv_i >= 0 && (unsigned int)uv_i < mesh->tex_coord_count) {
            u = mesh->tex_coords[2 * uv_i + 0];
            v = mesh->tex_coords[2 * uv_i + 1];
        }

        out[out_idx++] = (RenderVertex3D){{p.x, p.y, p.z}, {n.x, n.y, n.z}, {u, v}};
    }
}

static void upload_3d_scene_uniforms(void)
{
    if (rb.light_dirty_3d) {
        glUniform3f(rb.u3d_sun_dir, rb.light.sun_dir.x, rb.light.sun_dir.y, rb.light.sun_dir.z);
        glUniform3f(rb.u3d_sun_color, rb.light.sun_color.r, rb.light.sun_color.g, rb.light.sun_color.b);
        glUniform3f(rb.u3d_sky_ambient, rb.light.sky_ambient.r, rb.light.sky_ambient.g, rb.light.sky_ambient.b);
        glUniform3f(
            rb.u3d_ground_ambient, rb.light.ground_ambient.r, rb.light.ground_ambient.g, rb.light.ground_ambient.b
        );
        glUniform3f(rb.u3d_sky_horizon, rb.light.sky_horizon.r, rb.light.sky_horizon.g, rb.light.sky_horizon.b);
        glUniform3f(rb.u3d_sun_glow, rb.light.sun_glow.r, rb.light.sun_glow.g, rb.light.sun_glow.b);
        rb.light_dirty_3d = 0;
        rb.last_shading = -1;
    }
    if (rb.camera_dirty_3d) {
        glUniform3f(rb.u3d_camera_pos, rb.camera_pos.x, rb.camera_pos.y, rb.camera_pos.z);
        rb.camera_dirty_3d = 0;
    }
}

static void upload_shadow_scene_uniforms(void)
{
    if (rb.light_dirty_shadow) {
        glUniform3f(rb.ush_sun_dir, rb.light.sun_dir.x, rb.light.sun_dir.y, rb.light.sun_dir.z);
        glUniform1f(rb.ush_shadow_y, SHADOW_HEIGHT);
        glUniform4f(
            rb.ush_shadow_color, rb.light.shadow_color.r, rb.light.shadow_color.g, rb.light.shadow_color.b,
            rb.light.shadow_opacity
        );
        glUniform3f(rb.ush_haze_params, rb.light.haze_start, rb.light.haze_end, rb.light.haze_max);
        rb.light_dirty_shadow = 0;
    }
    if (rb.camera_dirty_shadow) {
        glUniformMatrix4fv(rb.ush_view_proj, 1, GL_FALSE, rb.view_proj_3d.m);
        glUniform3f(rb.ush_camera_pos, rb.camera_pos.x, rb.camera_pos.y, rb.camera_pos.z);
        rb.camera_dirty_shadow = 0;
    }
}

static void upload_crowd_scene_uniforms(void)
{
    if (rb.light_dirty_crowd) {
        glUniform3f(rb.ucr_sun_dir, rb.light.sun_dir.x, rb.light.sun_dir.y, rb.light.sun_dir.z);
        glUniform3f(rb.ucr_sun_color, rb.light.sun_color.r, rb.light.sun_color.g, rb.light.sun_color.b);
        glUniform3f(rb.ucr_sky_ambient, rb.light.sky_ambient.r, rb.light.sky_ambient.g, rb.light.sky_ambient.b);
        glUniform3f(
            rb.ucr_ground_ambient, rb.light.ground_ambient.r, rb.light.ground_ambient.g, rb.light.ground_ambient.b
        );
        glUniform3f(rb.ucr_sky_horizon, rb.light.sky_horizon.r, rb.light.sky_horizon.g, rb.light.sky_horizon.b);
        glUniform3f(rb.ucr_sun_glow, rb.light.sun_glow.r, rb.light.sun_glow.g, rb.light.sun_glow.b);
        glUniform3f(rb.ucr_haze_params, rb.light.haze_start, rb.light.haze_end, rb.light.haze_max);
        rb.light_dirty_crowd = 0;
    }
    if (rb.camera_dirty_crowd) {
        glUniformMatrix4fv(rb.ucr_view_proj, 1, GL_FALSE, rb.view_proj_3d.m);
        glUniform3f(rb.ucr_camera_pos, rb.camera_pos.x, rb.camera_pos.y, rb.camera_pos.z);
        rb.camera_dirty_crowd = 0;
    }
}

static void upload_effect_scene_uniforms(void)
{
    if (rb.light_dirty_effect) {
        glUniform3f(rb.ufx_haze_params, rb.light.haze_start, rb.light.haze_end, rb.light.haze_max);
        glUniform3f(rb.ufx_sky_horizon, rb.light.sky_horizon.r, rb.light.sky_horizon.g, rb.light.sky_horizon.b);
        rb.light_dirty_effect = 0;
    }
    if (rb.camera_dirty_effect) {
        glUniformMatrix4fv(rb.ufx_view_proj, 1, GL_FALSE, rb.view_proj_3d.m);
        glUniform3f(rb.ufx_camera_pos, rb.camera_pos.x, rb.camera_pos.y, rb.camera_pos.z);
        rb.camera_dirty_effect = 0;
    }
}

static void switch_pass(RenderPass next)
{
    if (rb.active_pass == next) {
        return;
    }

    if (rb.active_pass == PASS_SHADOW) {
        if (rb.has_stencil) {
            glDisable(GL_STENCIL_TEST);
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
    } else if (rb.active_pass == PASS_CROWD) {
        glDisableVertexAttribArray(ATTR_COLOR);
        glDisableVertexAttribArray(ATTR_ANIM);
    } else if (rb.active_pass == PASS_EFFECT) {
        glDisableVertexAttribArray(ATTR_COLOR);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }

    switch (next) {
    case PASS_3D:
        glUseProgram(rb.prog_3d);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(rb.depth_write_enabled ? GL_TRUE : GL_FALSE);
        glEnable(GL_CULL_FACE);
        glEnableVertexAttribArray(ATTR_UV);
        glEnableVertexAttribArray(ATTR_NORMAL);
        rb.bound_vbo = 0;
        rb.last_shading = -1;
        rb.active_pass = PASS_3D;
        upload_3d_scene_uniforms();
        break;
    case PASS_SKY:
        glUseProgram(rb.prog_sky);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        set_blend_cached(0);
        glDisableVertexAttribArray(ATTR_UV);
        glDisableVertexAttribArray(ATTR_NORMAL);
        rb.bound_vbo = 0;
        rb.active_pass = PASS_SKY;
        break;
    case PASS_SHADOW:
        glUseProgram(rb.prog_shadow);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-2.0f, -2.0f);
        if (rb.has_stencil) {
            glEnable(GL_STENCIL_TEST);
            glStencilFunc(GL_EQUAL, 0, 0xFF);
            glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
        }
        set_blend_cached(1);
        glDisableVertexAttribArray(ATTR_UV);
        glDisableVertexAttribArray(ATTR_NORMAL);
        rb.bound_vbo = 0;
        rb.active_pass = PASS_SHADOW;
        upload_shadow_scene_uniforms();
        break;
    case PASS_CROWD:
        glUseProgram(rb.prog_crowd);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);
        set_blend_cached(0);
        glDisableVertexAttribArray(ATTR_UV);
        glEnableVertexAttribArray(ATTR_NORMAL);
        glEnableVertexAttribArray(ATTR_COLOR);
        glEnableVertexAttribArray(ATTR_ANIM);
        rb.bound_vbo = 0;
        rb.active_pass = PASS_CROWD;
        upload_crowd_scene_uniforms();
        break;
    case PASS_EFFECT:
        // Drawn over the scene and tested against it, but writing no depth, so an effect never hides another one or
        // anything drawn after it. A small offset keeps a mark lying on the sand above the sand.
        glUseProgram(rb.prog_effect);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-1.0f, -1.0f);
        set_blend_cached(1);
        glDisableVertexAttribArray(ATTR_UV);
        glDisableVertexAttribArray(ATTR_NORMAL);
        glEnableVertexAttribArray(ATTR_COLOR);
        rb.bound_vbo = 0;
        rb.active_pass = PASS_EFFECT;
        upload_effect_scene_uniforms();
        break;
    case PASS_2D:
        glUseProgram(rb.prog_2d);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE);
        glEnableVertexAttribArray(ATTR_UV);
        glDisableVertexAttribArray(ATTR_NORMAL);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, rb.batch_ibo);
        rb.bound_vbo = 0;
        rb.active_pass = PASS_2D;
        break;
    case PASS_NONE:
    default:
        rb.active_pass = PASS_NONE;
        break;
    }
}

int render_init(void)
{
    memset(&rb, 0, sizeof(rb));

#ifndef __EMSCRIPTEN__
    GLenum glew_err = glewInit();
    if (glew_err != GLEW_OK) {
        pnb_log(LOG_ERROR, "render: failed to initialize GLEW: %s", (const char*)glewGetErrorString(glew_err));
        return -1;
    }
    if (!GLEW_VERSION_2_0) {
        pnb_log(LOG_ERROR, "render: OpenGL 2.0+ is required");
        return -1;
    }
#endif

    GLint stencil_bits = 0;
    glGetIntegerv(GL_STENCIL_BITS, &stencil_bits);
    rb.has_stencil = (stencil_bits > 0) ? 1 : 0;

    rb.prog_3d = link_program(VERT_3D_SRC, FRAG_3D_SRC, "3D", 1, 1, 0);
    rb.prog_sky = link_program(VERT_SKY_SRC, FRAG_SKY_SRC, "Sky", 0, 0, 0);
    rb.prog_shadow = link_program(VERT_SHADOW_SRC, FRAG_SHADOW_SRC, "Shadow", 0, 0, 0);
    rb.prog_crowd = link_program(VERT_CROWD_SRC, FRAG_CROWD_SRC, "Crowd", 0, 1, 1);
    rb.prog_effect = link_program(VERT_EFFECT_SRC, FRAG_EFFECT_SRC, "Effect", 0, 0, 1);
    rb.prog_2d = link_program(VERT_2D_SRC, FRAG_2D_SRC, "2D", 1, 0, 0);
    rb.prog_blur = link_program(VERT_BLUR_SRC, FRAG_BLUR_SRC, "Blur", 0, 0, 0);
    if (rb.prog_3d == 0 || rb.prog_sky == 0 || rb.prog_shadow == 0 || rb.prog_crowd == 0 || rb.prog_effect == 0 ||
        rb.prog_2d == 0 || rb.prog_blur == 0) {
        render_shutdown();
        return -1;
    }

    rb.u3d_mvp = glGetUniformLocation(rb.prog_3d, "u_mvp");
    rb.u3d_model = glGetUniformLocation(rb.prog_3d, "u_model");
    rb.u3d_normal_mat = glGetUniformLocation(rb.prog_3d, "u_normal_mat");
    rb.u3d_camera_pos = glGetUniformLocation(rb.prog_3d, "u_camera_pos");
    rb.u3d_sun_dir = glGetUniformLocation(rb.prog_3d, "u_sun_dir");
    rb.u3d_sun_color = glGetUniformLocation(rb.prog_3d, "u_sun_color");
    rb.u3d_sky_ambient = glGetUniformLocation(rb.prog_3d, "u_sky_ambient");
    rb.u3d_ground_ambient = glGetUniformLocation(rb.prog_3d, "u_ground_ambient");
    rb.u3d_sky_horizon = glGetUniformLocation(rb.prog_3d, "u_sky_horizon");
    rb.u3d_sun_glow = glGetUniformLocation(rb.prog_3d, "u_sun_glow");
    rb.u3d_haze_params = glGetUniformLocation(rb.prog_3d, "u_haze_params");
    rb.u3d_lit = glGetUniformLocation(rb.prog_3d, "u_lit");
    rb.u3d_use_tex = glGetUniformLocation(rb.prog_3d, "u_use_tex");
    rb.u3d_color = glGetUniformLocation(rb.prog_3d, "u_color");
    rb.u3d_tex = glGetUniformLocation(rb.prog_3d, "u_tex");

    rb.usky_cam_right = glGetUniformLocation(rb.prog_sky, "u_cam_right");
    rb.usky_cam_up = glGetUniformLocation(rb.prog_sky, "u_cam_up");
    rb.usky_cam_forward = glGetUniformLocation(rb.prog_sky, "u_cam_forward");
    rb.usky_tan_half_fov = glGetUniformLocation(rb.prog_sky, "u_tan_half_fov");
    rb.usky_sun_dir = glGetUniformLocation(rb.prog_sky, "u_sun_dir");
    rb.usky_zenith = glGetUniformLocation(rb.prog_sky, "u_sky_zenith");
    rb.usky_horizon = glGetUniformLocation(rb.prog_sky, "u_sky_horizon");
    rb.usky_sun_glow = glGetUniformLocation(rb.prog_sky, "u_sun_glow");
    rb.usky_time = glGetUniformLocation(rb.prog_sky, "u_sky_time");

    rb.ush_view_proj = glGetUniformLocation(rb.prog_shadow, "u_view_proj");
    rb.ush_model = glGetUniformLocation(rb.prog_shadow, "u_model");
    rb.ush_sun_dir = glGetUniformLocation(rb.prog_shadow, "u_sun_dir");
    rb.ush_shadow_y = glGetUniformLocation(rb.prog_shadow, "u_shadow_y");
    rb.ush_camera_pos = glGetUniformLocation(rb.prog_shadow, "u_camera_pos");
    rb.ush_shadow_color = glGetUniformLocation(rb.prog_shadow, "u_shadow_color");
    rb.ush_haze_params = glGetUniformLocation(rb.prog_shadow, "u_haze_params");

    rb.ufx_view_proj = glGetUniformLocation(rb.prog_effect, "u_view_proj");
    rb.ufx_camera_pos = glGetUniformLocation(rb.prog_effect, "u_camera_pos");
    rb.ufx_haze_params = glGetUniformLocation(rb.prog_effect, "u_haze_params");
    rb.ufx_sky_horizon = glGetUniformLocation(rb.prog_effect, "u_sky_horizon");
    rb.ucr_view_proj = glGetUniformLocation(rb.prog_crowd, "u_view_proj");
    rb.ucr_camera_pos = glGetUniformLocation(rb.prog_crowd, "u_camera_pos");
    rb.ucr_sun_dir = glGetUniformLocation(rb.prog_crowd, "u_sun_dir");
    rb.ucr_sun_color = glGetUniformLocation(rb.prog_crowd, "u_sun_color");
    rb.ucr_sky_ambient = glGetUniformLocation(rb.prog_crowd, "u_sky_ambient");
    rb.ucr_ground_ambient = glGetUniformLocation(rb.prog_crowd, "u_ground_ambient");
    rb.ucr_sky_horizon = glGetUniformLocation(rb.prog_crowd, "u_sky_horizon");
    rb.ucr_sun_glow = glGetUniformLocation(rb.prog_crowd, "u_sun_glow");
    rb.ucr_haze_params = glGetUniformLocation(rb.prog_crowd, "u_haze_params");
    rb.ucr_mood = glGetUniformLocation(rb.prog_crowd, "u_mood");
    rb.ucr_applause = glGetUniformLocation(rb.prog_crowd, "u_applause");
    rb.ucr_clap_groups = glGetUniformLocation(rb.prog_crowd, "u_clap_groups");
    rb.ucr_home_primary = glGetUniformLocation(rb.prog_crowd, "u_home_primary");
    rb.ucr_home_accent = glGetUniformLocation(rb.prog_crowd, "u_home_accent");
    rb.ucr_away_primary = glGetUniformLocation(rb.prog_crowd, "u_away_primary");
    rb.ucr_away_accent = glGetUniformLocation(rb.prog_crowd, "u_away_accent");

    rb.u2d_proj = glGetUniformLocation(rb.prog_2d, "u_proj");
    rb.u2d_tex = glGetUniformLocation(rb.prog_2d, "u_tex");
    rb.u2d_color = glGetUniformLocation(rb.prog_2d, "u_color");
    rb.ublur_tex = glGetUniformLocation(rb.prog_blur, "u_tex");
    rb.ublur_step = glGetUniformLocation(rb.prog_blur, "u_step");

    // 1x1 opaque white fallback texture (avoids unbound-sampler warnings in WebGL 1).
    static const unsigned char white_px[4] = {255, 255, 255, 255};
    glGenTextures(1, &rb.white_texture);
    glBindTexture(GL_TEXTURE_2D, rb.white_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white_px);

    // Full-screen NDC quad for the procedural sky dome.
    static const float sky_verts[12] = {
        -1.0f, -1.0f, 1.0f, -1.0f, 1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, -1.0f, 1.0f,
    };
    glGenBuffers(1, &rb.sky_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, rb.sky_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(sky_verts), sky_verts, GL_STATIC_DRAW);

    // A streaming buffer for the soft effects, refilled on every draw.
    glGenBuffers(1, &rb.effect_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, rb.effect_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(EFFECT_MAX_VERTS * sizeof(RenderEffectVertex)), NULL, GL_STREAM_DRAW);

    // Pre-allocate dynamic 2D quad VBO and static uint16 index buffer.
    glGenBuffers(1, &rb.batch_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, rb.batch_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(BATCH_2D_MAX_VERTS * sizeof(RenderVertex2D)), NULL, GL_DYNAMIC_DRAW);

    uint16_t indices[BATCH_2D_MAX_INDICES];
    for (int q = 0; q < BATCH_2D_MAX_QUADS; q++) {
        uint16_t v = (uint16_t)(q * 4);
        indices[q * 6 + 0] = (uint16_t)(v + 0);
        indices[q * 6 + 1] = (uint16_t)(v + 1);
        indices[q * 6 + 2] = (uint16_t)(v + 2);
        indices[q * 6 + 3] = (uint16_t)(v + 0);
        indices[q * 6 + 4] = (uint16_t)(v + 2);
        indices[q * 6 + 5] = (uint16_t)(v + 3);
    }
    glGenBuffers(1, &rb.batch_ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, rb.batch_ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)sizeof(indices), indices, GL_STATIC_DRAW);

    if (rb.white_texture == 0 || rb.sky_vbo == 0 || rb.batch_vbo == 0 || rb.batch_ibo == 0) {
        render_shutdown();
        return -1;
    }

    // The projections follow the first screen a picture begins on (apply_viewport).
    rb.projected_frame = (ScreenRect){0};
    rb.projected_view = (ScreenRect){0};
    rb.proj_3d = mat4_identity();
    rb.view_3d = mat4_identity();
    rb.view_proj_3d = mat4_identity();
    rb.proj_2d = mat4_identity();
    rb.cam_right = (Vector3D){1.0f, 0.0f, 0.0f};
    rb.cam_up = (Vector3D){0.0f, 1.0f, 0.0f};
    rb.cam_forward = (Vector3D){0.0f, 0.0f, -1.0f};
    rb.light = scene_light_summer_evening();
    rb.light_dirty_3d = 1;
    rb.light_dirty_shadow = 1;
    rb.light_dirty_crowd = 1;
    rb.light_dirty_effect = 1;
    rb.camera_dirty_3d = 1;
    rb.camera_dirty_shadow = 1;
    rb.camera_dirty_crowd = 1;
    rb.camera_dirty_effect = 1;

    // Bind sampler uniforms to texture unit 0 once.
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(rb.prog_3d);
    glUniform1i(rb.u3d_tex, 0);
    glUseProgram(rb.prog_2d);
    glUniform1i(rb.u2d_tex, 0);
    glUniformMatrix4fv(rb.u2d_proj, 1, GL_FALSE, rb.proj_2d.m);
    glUseProgram(rb.prog_blur);
    glUniform1i(rb.ublur_tex, 0);

    // Base GL state
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
#ifdef __EMSCRIPTEN__
    glClearDepthf(1.0f);
#else
    glClearDepth(1.0);
#endif
    glClearStencil(0);
    glDepthFunc(GL_LEQUAL);
    glCullFace(GL_BACK);
    glEnableVertexAttribArray(ATTR_POS);
    glEnableVertexAttribArray(ATTR_UV);
    glDisableVertexAttribArray(ATTR_NORMAL);

    rb.active_pass = PASS_NONE;
    rb.bound_vbo = 0;
    rb.bound_texture = rb.white_texture;
    rb.depth_write_enabled = 1;
    rb.blend_enabled = 0;
    rb.last_shading = -1;
    rb.initialized = 1;

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | (rb.has_stencil ? GL_STENCIL_BUFFER_BIT : 0u));
    return 0;
}

void render_shutdown(void)
{
    for (int i = 0; i < MAX_RENDER_MESHES; i++) {
        if (rb.meshes[i].in_use) {
            glDeleteBuffers(1, &rb.meshes[i].vbo);
            rb.meshes[i].in_use = 0;
        }
    }
    for (int i = 0; i < MAX_CROWD_MESHES; i++) {
        if (rb.crowd_meshes[i].in_use) {
            glDeleteBuffers(1, &rb.crowd_meshes[i].vbo);
            rb.crowd_meshes[i].in_use = 0;
        }
    }
    if (rb.sky_vbo != 0) {
        glDeleteBuffers(1, &rb.sky_vbo);
    }
    if (rb.batch_vbo != 0) {
        glDeleteBuffers(1, &rb.batch_vbo);
    }
    if (rb.batch_ibo != 0) {
        glDeleteBuffers(1, &rb.batch_ibo);
    }
    if (rb.white_texture != 0) {
        glDeleteTextures(1, &rb.white_texture);
    }
    if (rb.prog_3d != 0) {
        glDeleteProgram(rb.prog_3d);
    }
    if (rb.prog_sky != 0) {
        glDeleteProgram(rb.prog_sky);
    }
    if (rb.prog_shadow != 0) {
        glDeleteProgram(rb.prog_shadow);
    }
    if (rb.prog_crowd != 0) {
        glDeleteProgram(rb.prog_crowd);
    }
    if (rb.prog_effect != 0) {
        glDeleteProgram(rb.prog_effect);
    }
    if (rb.effect_vbo != 0) {
        glDeleteBuffers(1, &rb.effect_vbo);
    }
    if (rb.blur_fbo != 0) {
        glDeleteFramebuffers(1, &rb.blur_fbo);
    }
    if (rb.blur_src_tex != 0) {
        glDeleteTextures(1, &rb.blur_src_tex);
    }
    if (rb.blur_tmp_tex != 0) {
        glDeleteTextures(1, &rb.blur_tmp_tex);
    }
    if (rb.prog_blur != 0) {
        glDeleteProgram(rb.prog_blur);
    }
    if (rb.prog_2d != 0) {
        glDeleteProgram(rb.prog_2d);
    }
    memset(&rb, 0, sizeof(rb));
}

void render_begin_frame(const ScreenGeometry* screen)
{
    if (!rb.initialized) return;
    flush_2d_batch();
    if (rb.scissor_enabled) {
        glDisable(GL_SCISSOR_TEST);
        rb.scissor_enabled = 0;
    }
    if (rb.active_pass == PASS_SHADOW || rb.active_pass == PASS_CROWD) {
        switch_pass(PASS_NONE);
    }

    // Ensure depth/stencil writes are enabled before clearing the whole framebuffer.
    glDepthMask(GL_TRUE);
    rb.depth_write_enabled = 1;
    glViewport(0, 0, screen->surface.width_px, screen->surface.height_px);
    rb.viewport = (ViewportRect){0, 0, screen->surface.width_px, screen->surface.height_px};
    if (rb.has_stencil) {
        glStencilMask(0xFF);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    } else {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    apply_viewport(screen);
}

void render_end_frame(void)
{
    if (!rb.initialized) return;
    flush_2d_batch();
    if (rb.scissor_enabled) {
        glDisable(GL_SCISSOR_TEST);
        rb.scissor_enabled = 0;
    }
}

int render_read_rgb(const ScreenGeometry* screen, unsigned char* rgb)
{
    if (!rb.initialized) return -1;
    const int width = screen->surface.width_px;
    const int height = screen->surface.height_px;
    const size_t row = (size_t)width * 3u;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    // OpenGL counts rows from the bottom.
    for (int y = 0; y < height / 2; y++) {
        unsigned char* top = rgb + (size_t)y * row;
        unsigned char* bottom = rgb + (size_t)(height - 1 - y) * row;
        for (size_t i = 0; i < row; i++) {
            const unsigned char swap = top[i];
            top[i] = bottom[i];
            bottom[i] = swap;
        }
    }
    return glGetError() == GL_NO_ERROR ? 0 : -1;
}

void render_clear_depth(void)
{
    if (!rb.initialized) return;
    flush_2d_batch();
    if (!rb.depth_write_enabled) {
        glDepthMask(GL_TRUE);
        rb.depth_write_enabled = 1;
    }
    glClear(GL_DEPTH_BUFFER_BIT);
}

static int ensure_blur_targets(int w, int h)
{
    if (w < 4 || h < 4) return 0;
#ifndef __EMSCRIPTEN__
    if (glGenFramebuffers == NULL || glBindFramebuffer == NULL) return 0;
#endif
    const int bw = (w / 2 > 2) ? (w / 2) : 2;
    const int bh = (h / 2 > 2) ? (h / 2) : 2;

    if (rb.blur_src_tex == 0) {
        glGenTextures(1, &rb.blur_src_tex);
        glBindTexture(GL_TEXTURE_2D, rb.blur_src_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    if (rb.blur_src_w != w || rb.blur_src_h != h) {
        // RGB, as the screen is: WebGL copies a framebuffer only into a texture whose channels it has, and the
        // browser's canvas has no alpha. The blur reads colour alone.
        glBindTexture(GL_TEXTURE_2D, rb.blur_src_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
        rb.blur_src_w = w;
        rb.blur_src_h = h;
    }

    if (rb.blur_tmp_tex == 0) {
        glGenTextures(1, &rb.blur_tmp_tex);
        glBindTexture(GL_TEXTURE_2D, rb.blur_tmp_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    if (rb.blur_fbo == 0) {
        glGenFramebuffers(1, &rb.blur_fbo);
    }
    if (rb.blur_tmp_w != bw || rb.blur_tmp_h != bh) {
        glBindTexture(GL_TEXTURE_2D, rb.blur_tmp_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, bw, bh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glBindFramebuffer(GL_FRAMEBUFFER, rb.blur_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rb.blur_tmp_tex, 0);
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (status != GL_FRAMEBUFFER_COMPLETE) return 0;
        rb.blur_tmp_w = bw;
        rb.blur_tmp_h = bh;
    }
    return 1;
}

void render_blur_screen(const ScreenGeometry* screen, float radius)
{
    if (!rb.initialized || screen == NULL || radius <= 0.0f) return;
    flush_2d_batch();
    if (rb.scissor_enabled) {
        glDisable(GL_SCISSOR_TEST);
        rb.scissor_enabled = 0;
    }
    apply_viewport(screen);
    const ViewportRect vp = rb.viewport;
    if (!ensure_blur_targets(vp.width, vp.height)) return;

    switch_pass(PASS_NONE);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    set_blend_cached(0);
    glDisableVertexAttribArray(ATTR_UV);
    glDisableVertexAttribArray(ATTR_NORMAL);

    // 1. Copy the active viewport into the source texture (preserves stencil shadows and MSAA cleanly).
    glBindTexture(GL_TEXTURE_2D, rb.blur_src_tex);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vp.x, vp.y, vp.width, vp.height);

    glUseProgram(rb.prog_blur);
    glBindBuffer(GL_ARRAY_BUFFER, rb.sky_vbo);
    glVertexAttribPointer(ATTR_POS, 2, GL_FLOAT, GL_FALSE, 0, (const void*)0);

    // 2. Horizontal Gaussian pass into half-resolution FBO.
    glBindFramebuffer(GL_FRAMEBUFFER, rb.blur_fbo);
    glViewport(0, 0, rb.blur_tmp_w, rb.blur_tmp_h);
    glUniform2f(rb.ublur_step, radius / (float)rb.blur_tmp_w, 0.0f);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // 3. Vertical Gaussian pass back onto the active default framebuffer viewport.
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(vp.x, vp.y, vp.width, vp.height);
    glBindTexture(GL_TEXTURE_2D, rb.blur_tmp_tex);
    glUniform2f(rb.ublur_step, 0.0f, radius / (float)rb.blur_tmp_h);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    rb.bound_vbo = 0;
    rb.bound_texture = 0;
    rb.active_pass = PASS_NONE;
}

#ifdef __EMSCRIPTEN__
static int is_power_of_two(int n)
{
    return n > 0 && (n & (n - 1)) == 0;
}
#endif

RenderTexture render_create_texture(
    int width, int height, RenderTextureFormat format, const unsigned char* pixels, RenderTextureParams params
)
{
    if (!rb.initialized || pixels == NULL || width <= 0 || height <= 0) {
        return RENDER_INVALID_TEXTURE;
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    if (tex == 0) {
        return RENDER_INVALID_TEXTURE;
    }

    GLenum gl_format = (format == RENDER_TEX_FORMAT_RGBA8) ? GL_RGBA : GL_RGB;
    GLint gl_wrap = (params.wrap == RENDER_TEX_WRAP_CLAMP) ? GL_CLAMP_TO_EDGE : GL_REPEAT;
    int use_mipmaps = params.generate_mipmaps;

#ifdef __EMSCRIPTEN__
    // WebGL 1 requires CLAMP_TO_EDGE and no mipmaps for non-power-of-two textures.
    if (!is_power_of_two(width) || !is_power_of_two(height)) {
        gl_wrap = GL_CLAMP_TO_EDGE;
        use_mipmaps = 0;
    }
#else
    if (use_mipmaps && glGenerateMipmap == NULL) {
        use_mipmaps = 0;
    }
#endif

    glBindTexture(GL_TEXTURE_2D, tex);
    rb.bound_texture = tex;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, gl_wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, gl_wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)gl_format, width, height, 0, gl_format, GL_UNSIGNED_BYTE, pixels);

    if (use_mipmaps) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glGenerateMipmap(GL_TEXTURE_2D);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }

    return (RenderTexture)tex;
}

void render_update_texture(
    RenderTexture texture, int width, int height, RenderTextureFormat format, const unsigned char* pixels,
    int generate_mipmaps
)
{
    if (!rb.initialized || texture == RENDER_INVALID_TEXTURE || pixels == NULL || width <= 0 || height <= 0) {
        return;
    }

    GLenum gl_format = (format == RENDER_TEX_FORMAT_RGBA8) ? GL_RGBA : GL_RGB;
    int use_mipmaps = generate_mipmaps;
#ifdef __EMSCRIPTEN__
    if (!is_power_of_two(width) || !is_power_of_two(height)) {
        use_mipmaps = 0;
    }
#else
    if (use_mipmaps && glGenerateMipmap == NULL) {
        use_mipmaps = 0;
    }
#endif

    glBindTexture(GL_TEXTURE_2D, (GLuint)texture);
    rb.bound_texture = (GLuint)texture;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, gl_format, GL_UNSIGNED_BYTE, pixels);
    if (use_mipmaps) {
        glGenerateMipmap(GL_TEXTURE_2D);
    }
}

void render_destroy_texture(RenderTexture texture)
{
    if (!rb.initialized || texture == RENDER_INVALID_TEXTURE) return;
    GLuint tex = (GLuint)texture;
    if (rb.bound_texture == tex) {
        rb.bound_texture = 0;
    }
    glDeleteTextures(1, &tex);
}

RenderMesh render_create_mesh(const MeshObject* mesh)
{
    if (!rb.initialized || mesh == NULL || mesh->face_count == 0 || mesh->face_count > (unsigned int)(INT_MAX / 12)) {
        return RENDER_INVALID_MESH;
    }

    unsigned int vertex_count = mesh->face_count * 3;
    RenderVertex3D* verts = (RenderVertex3D*)malloc((size_t)vertex_count * sizeof(RenderVertex3D));
    if (verts == NULL) {
        return RENDER_INVALID_MESH;
    }

    unpack_mesh_vertices(mesh, verts);
    RenderMesh handle = upload_vbo_3d(verts, (GLsizei)vertex_count);
    free(verts);
    return handle;
}

void render_destroy_mesh(RenderMesh mesh)
{
    if (!rb.initialized || mesh == RENDER_INVALID_MESH || mesh > MAX_RENDER_MESHES) {
        return;
    }
    MeshSlot* slot = &rb.meshes[mesh - 1];
    if (slot->in_use) {
        if (rb.bound_vbo == slot->vbo) {
            rb.bound_vbo = 0;
        }
        glDeleteBuffers(1, &slot->vbo);
        if (slot->ibo != 0) glDeleteBuffers(1, &slot->ibo);
        free(slot->corners);
        *slot = (MeshSlot){0};
    }
}

RenderMesh render_create_moving_mesh(
    int corner_count, const float* corner_uvs, int triangle_count, const unsigned short* triangles
)
{
    if (!rb.initialized || corner_count <= 0 || corner_count > 65535 || triangle_count <= 0 || corner_uvs == NULL ||
        triangles == NULL) {
        return RENDER_INVALID_MESH;
    }
    RenderVertex3D* corners = (RenderVertex3D*)calloc((size_t)corner_count, sizeof(RenderVertex3D));
    if (corners == NULL) return RENDER_INVALID_MESH;
    for (int i = 0; i < corner_count; i++) {
        corners[i].normal[1] = 1.0f;
        corners[i].uv[0] = corner_uvs[i * 2 + 0];
        corners[i].uv[1] = corner_uvs[i * 2 + 1];
    }
    RenderMesh handle = upload_vbo_3d(corners, (GLsizei)corner_count);
    if (handle == RENDER_INVALID_MESH) {
        free(corners);
        return RENDER_INVALID_MESH;
    }
    MeshSlot* slot = &rb.meshes[handle - 1];
    glGenBuffers(1, &slot->ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, slot->ibo);
    glBufferData(
        GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)triangle_count * 3u * sizeof(unsigned short)), triangles,
        GL_STATIC_DRAW
    );
    slot->index_count = (GLsizei)(triangle_count * 3);
    slot->corners = corners;
    return handle;
}

void render_move_mesh(RenderMesh mesh, const float* corner_points, const float* corner_normals)
{
    if (!rb.initialized || mesh == RENDER_INVALID_MESH || mesh > MAX_RENDER_MESHES) return;
    MeshSlot* slot = &rb.meshes[mesh - 1];
    if (!slot->in_use || slot->corners == NULL) return;
    for (GLsizei i = 0; i < slot->vertex_count; i++) {
        for (int k = 0; k < 3; k++) {
            slot->corners[i].pos[k] = corner_points[i * 3 + k];
            slot->corners[i].normal[k] = corner_normals[i * 3 + k];
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, slot->vbo);
    glBufferSubData(
        GL_ARRAY_BUFFER, 0, (GLsizeiptr)((size_t)slot->vertex_count * sizeof(RenderVertex3D)), slot->corners
    );
    rb.bound_vbo = 0; // the next draw re-binds its attribute pointers
}

RenderCrowdMesh render_create_crowd_mesh(const RenderCrowdVertex* verts, int vertex_count)
{
    if (!rb.initialized || verts == NULL || vertex_count <= 0) {
        return RENDER_INVALID_CROWD_MESH;
    }
    int slot_idx = -1;
    for (int i = 0; i < MAX_CROWD_MESHES; i++) {
        if (!rb.crowd_meshes[i].in_use) {
            slot_idx = i;
            break;
        }
    }
    if (slot_idx < 0) {
        pnb_log(LOG_ERROR, "render: crowd mesh slot table full (%d)", MAX_CROWD_MESHES);
        return RENDER_INVALID_CROWD_MESH;
    }

    GLuint vbo = 0;
    glGenBuffers(1, &vbo);
    if (vbo == 0) {
        return RENDER_INVALID_CROWD_MESH;
    }
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(
        GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)vertex_count * sizeof(RenderCrowdVertex)), verts, GL_STATIC_DRAW
    );
    rb.bound_vbo = 0;

    rb.crowd_meshes[slot_idx].vbo = vbo;
    rb.crowd_meshes[slot_idx].vertex_count = (GLsizei)vertex_count;
    rb.crowd_meshes[slot_idx].in_use = 1;
    return (RenderCrowdMesh)(slot_idx + 1);
}

void render_destroy_crowd_mesh(RenderCrowdMesh mesh)
{
    if (!rb.initialized || mesh == RENDER_INVALID_CROWD_MESH || mesh > MAX_CROWD_MESHES) {
        return;
    }
    MeshSlot* slot = &rb.crowd_meshes[mesh - 1];
    if (slot->in_use) {
        if (rb.bound_vbo == slot->vbo) {
            rb.bound_vbo = 0;
        }
        glDeleteBuffers(1, &slot->vbo);
        slot->vbo = 0;
        slot->vertex_count = 0;
        slot->in_use = 0;
    }
}

void begin_3d_render(const ScreenGeometry* screen)
{
    if (!rb.initialized) return;
    flush_2d_batch();
    if (rb.scissor_enabled) {
        glDisable(GL_SCISSOR_TEST);
        rb.scissor_enabled = 0;
    }
    apply_viewport(screen);
    switch_pass(PASS_3D);
    set_blend_cached(0);
}

void render_set_3d_camera(Vector3D eye, Vector3D target, Vector3D up)
{
    if (!rb.initialized) return;
    rb.view_3d = mat4_look_at(eye, target, up);
    rb.view_proj_3d = mat4_mul(rb.proj_3d, rb.view_3d);
    rb.camera_pos = eye;
    rb.cam_right = (Vector3D){rb.view_3d.m[0], rb.view_3d.m[4], rb.view_3d.m[8]};
    rb.cam_up = (Vector3D){rb.view_3d.m[1], rb.view_3d.m[5], rb.view_3d.m[9]};
    rb.cam_forward = (Vector3D){-rb.view_3d.m[2], -rb.view_3d.m[6], -rb.view_3d.m[10]};
    rb.camera_dirty_3d = 1;
    rb.camera_dirty_shadow = 1;
    rb.camera_dirty_crowd = 1;
    rb.camera_dirty_effect = 1;
    if (rb.active_pass == PASS_3D) {
        upload_3d_scene_uniforms();
    } else if (rb.active_pass == PASS_SHADOW) {
        upload_shadow_scene_uniforms();
    } else if (rb.active_pass == PASS_CROWD) {
        upload_crowd_scene_uniforms();
    } else if (rb.active_pass == PASS_EFFECT) {
        upload_effect_scene_uniforms();
    }
}

void render_set_scene_light(const SceneLight* light)
{
    if (!rb.initialized || light == NULL) return;
    rb.light = *light;
    rb.light_dirty_3d = 1;
    rb.light_dirty_shadow = 1;
    rb.light_dirty_crowd = 1;
    rb.light_dirty_effect = 1;
    if (rb.active_pass == PASS_3D) {
        upload_3d_scene_uniforms();
    } else if (rb.active_pass == PASS_SHADOW) {
        upload_shadow_scene_uniforms();
    } else if (rb.active_pass == PASS_CROWD) {
        upload_crowd_scene_uniforms();
    } else if (rb.active_pass == PASS_EFFECT) {
        upload_effect_scene_uniforms();
    }
}

void render_draw_sky_dome(float time_seconds)
{
    if (!rb.initialized) return;
    switch_pass(PASS_SKY);

    float tan_x = (rb.proj_3d.m[0] > 1e-5f) ? (1.0f / rb.proj_3d.m[0]) : 1.0f;
    float tan_y = (rb.proj_3d.m[5] > 1e-5f) ? (1.0f / rb.proj_3d.m[5]) : 1.0f;
    glUniform3f(rb.usky_cam_right, rb.cam_right.x, rb.cam_right.y, rb.cam_right.z);
    glUniform3f(rb.usky_cam_up, rb.cam_up.x, rb.cam_up.y, rb.cam_up.z);
    // The ray through the middle of the picture: the camera's axis, unless the view it is composed for lies to a side.
    const float aside_x = rb.proj_3d.m[8] * tan_x;
    const float aside_y = rb.proj_3d.m[9] * tan_y;
    glUniform3f(
        rb.usky_cam_forward, rb.cam_forward.x + aside_x * rb.cam_right.x + aside_y * rb.cam_up.x,
        rb.cam_forward.y + aside_x * rb.cam_right.y + aside_y * rb.cam_up.y,
        rb.cam_forward.z + aside_x * rb.cam_right.z + aside_y * rb.cam_up.z
    );
    glUniform2f(rb.usky_tan_half_fov, tan_x, tan_y);
    glUniform3f(rb.usky_sun_dir, rb.light.sun_dir.x, rb.light.sun_dir.y, rb.light.sun_dir.z);
    glUniform3f(rb.usky_zenith, rb.light.sky_zenith.r, rb.light.sky_zenith.g, rb.light.sky_zenith.b);
    glUniform3f(rb.usky_horizon, rb.light.sky_horizon.r, rb.light.sky_horizon.g, rb.light.sky_horizon.b);
    glUniform3f(rb.usky_sun_glow, rb.light.sun_glow.r, rb.light.sun_glow.g, rb.light.sun_glow.b);
    glUniform1f(rb.usky_time, time_seconds);

    if (rb.bound_vbo != rb.sky_vbo) {
        glBindBuffer(GL_ARRAY_BUFFER, rb.sky_vbo);
        glVertexAttribPointer(ATTR_POS, 2, GL_FLOAT, GL_FALSE, (GLsizei)(2u * sizeof(float)), (const void*)0);
        rb.bound_vbo = rb.sky_vbo;
    }

    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void render_set_depth_write(int enabled)
{
    if (!rb.initialized) return;
    int want = enabled ? 1 : 0;
    rb.depth_write_enabled = want;
    if (rb.active_pass == PASS_3D) {
        glDepthMask(want ? GL_TRUE : GL_FALSE);
    }
}

void render_draw_mesh(RenderMesh mesh, RenderTexture texture, Mat4 model, RenderShadingMode shading)
{
    if (!rb.initialized || mesh == RENDER_INVALID_MESH || mesh > MAX_RENDER_MESHES) {
        return;
    }
    const MeshSlot* slot = &rb.meshes[mesh - 1];
    if (!slot->in_use || slot->vertex_count <= 0) {
        return;
    }

    if (shading == RENDER_SHADING_SHADOW) {
        switch_pass(PASS_SHADOW);
        upload_shadow_scene_uniforms();
        glUniformMatrix4fv(rb.ush_model, 1, GL_FALSE, model.m);
        if (rb.bound_vbo != slot->vbo) {
            glBindBuffer(GL_ARRAY_BUFFER, slot->vbo);
            glVertexAttribPointer(
                ATTR_POS, 3, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderVertex3D),
                (const void*)offsetof(RenderVertex3D, pos)
            );
            rb.bound_vbo = slot->vbo;
        }
        draw_triangles(slot);
        return;
    }

    switch_pass(PASS_3D);
    upload_3d_scene_uniforms();

    Mat4 mvp = mat4_mul(rb.view_proj_3d, model);
    Mat3 normal_mat = mat4_normal_matrix(model);

    glUniformMatrix4fv(rb.u3d_mvp, 1, GL_FALSE, mvp.m);
    glUniformMatrix4fv(rb.u3d_model, 1, GL_FALSE, model.m);
    glUniformMatrix3fv(rb.u3d_normal_mat, 1, GL_FALSE, normal_mat.m);

    if (shading == RENDER_SHADING_UNLIT) {
        set_blend_cached(0);
        bind_texture_cached((GLuint)texture);
        if (rb.last_shading != (int)shading) {
            glUniform1f(rb.u3d_lit, 0.0f);
            glUniform1f(rb.u3d_use_tex, 1.0f);
            glUniform4f(rb.u3d_color, 1.0f, 1.0f, 1.0f, 1.0f);
            glUniform4f(rb.u3d_haze_params, rb.light.haze_start, rb.light.haze_end, rb.light.haze_max, 0.0f);
            rb.last_shading = (int)shading;
        }
    } else if (shading == RENDER_SHADING_LIT_DECAL) {
        set_blend_cached(1);
        bind_texture_cached((GLuint)texture);
        if (rb.last_shading != (int)shading) {
            glUniform1f(rb.u3d_lit, 1.0f);
            glUniform1f(rb.u3d_use_tex, 1.0f);
            glUniform4f(rb.u3d_color, 1.0f, 1.0f, 1.0f, 1.0f);
            glUniform4f(rb.u3d_haze_params, rb.light.haze_start, rb.light.haze_end, rb.light.haze_max, 1.0f);
            rb.last_shading = (int)shading;
        }
    } else {
        set_blend_cached(0);
        bind_texture_cached((GLuint)texture);
        if (rb.last_shading != (int)shading) {
            glUniform1f(rb.u3d_lit, 1.0f);
            glUniform1f(rb.u3d_use_tex, 1.0f);
            glUniform4f(rb.u3d_color, 1.0f, 1.0f, 1.0f, 1.0f);
            glUniform4f(rb.u3d_haze_params, rb.light.haze_start, rb.light.haze_end, rb.light.haze_max, 1.0f);
            rb.last_shading = (int)shading;
        }
    }

    if (rb.bound_vbo != slot->vbo) {
        glBindBuffer(GL_ARRAY_BUFFER, slot->vbo);
        glVertexAttribPointer(
            ATTR_POS, 3, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderVertex3D), (const void*)offsetof(RenderVertex3D, pos)
        );
        glVertexAttribPointer(
            ATTR_UV, 2, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderVertex3D), (const void*)offsetof(RenderVertex3D, uv)
        );
        glVertexAttribPointer(
            ATTR_NORMAL, 3, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderVertex3D),
            (const void*)offsetof(RenderVertex3D, normal)
        );
        rb.bound_vbo = slot->vbo;
    }

    if (shading == RENDER_SHADING_LIT_DECAL) {
        glDepthMask(GL_FALSE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-1.5f, -2.0f);
        draw_triangles(slot);
        glDisable(GL_POLYGON_OFFSET_FILL);
        glDepthMask(rb.depth_write_enabled ? GL_TRUE : GL_FALSE);
    } else {
        draw_triangles(slot);
    }
}

void render_draw_mesh_color(RenderMesh mesh, Mat4 model, float r, float g, float b, float a)
{
    if (!rb.initialized || mesh == RENDER_INVALID_MESH || mesh > MAX_RENDER_MESHES) {
        return;
    }
    const MeshSlot* slot = &rb.meshes[mesh - 1];
    if (!slot->in_use || slot->vertex_count <= 0) {
        return;
    }

    switch_pass(PASS_3D);
    upload_3d_scene_uniforms();

    Mat4 mvp = mat4_mul(rb.view_proj_3d, model);
    Mat3 normal_mat = mat4_normal_matrix(model);

    glUniformMatrix4fv(rb.u3d_mvp, 1, GL_FALSE, mvp.m);
    glUniformMatrix4fv(rb.u3d_model, 1, GL_FALSE, model.m);
    glUniformMatrix3fv(rb.u3d_normal_mat, 1, GL_FALSE, normal_mat.m);

    set_blend_cached(1);
    bind_texture_cached(rb.white_texture);
    glUniform1f(rb.u3d_lit, 0.0f);
    glUniform1f(rb.u3d_use_tex, 0.0f);
    glUniform4f(rb.u3d_color, r, g, b, a);
    glUniform4f(rb.u3d_haze_params, rb.light.haze_start, rb.light.haze_end, rb.light.haze_max, 0.0f);
    rb.last_shading = -1;

    if (rb.bound_vbo != slot->vbo) {
        glBindBuffer(GL_ARRAY_BUFFER, slot->vbo);
        glVertexAttribPointer(
            ATTR_POS, 3, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderVertex3D), (const void*)offsetof(RenderVertex3D, pos)
        );
        glVertexAttribPointer(
            ATTR_UV, 2, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderVertex3D), (const void*)offsetof(RenderVertex3D, uv)
        );
        glVertexAttribPointer(
            ATTR_NORMAL, 3, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderVertex3D),
            (const void*)offsetof(RenderVertex3D, normal)
        );
        rb.bound_vbo = slot->vbo;
    }

    draw_triangles(slot);
}

void render_draw_crowd(RenderCrowdMesh mesh, const RenderCrowdParams* params)
{
    if (!rb.initialized || mesh == RENDER_INVALID_CROWD_MESH || mesh > MAX_CROWD_MESHES || params == NULL) {
        return;
    }
    const MeshSlot* slot = &rb.crowd_meshes[mesh - 1];
    if (!slot->in_use || slot->vertex_count <= 0) {
        return;
    }

    switch_pass(PASS_CROWD);
    upload_crowd_scene_uniforms();

    glUniform2f(rb.ucr_mood, params->time_seconds, params->liveliness);
    glUniform2f(rb.ucr_applause, params->applause_level, params->applause_envelope);
    glUniform3fv(rb.ucr_clap_groups, 1, params->applause_groups);
    glUniform3f(rb.ucr_home_primary, params->home_primary[0], params->home_primary[1], params->home_primary[2]);
    glUniform3f(rb.ucr_home_accent, params->home_accent[0], params->home_accent[1], params->home_accent[2]);
    glUniform3f(rb.ucr_away_primary, params->away_primary[0], params->away_primary[1], params->away_primary[2]);
    glUniform3f(rb.ucr_away_accent, params->away_accent[0], params->away_accent[1], params->away_accent[2]);

    if (rb.bound_vbo != slot->vbo) {
        glBindBuffer(GL_ARRAY_BUFFER, slot->vbo);
        glVertexAttribPointer(
            ATTR_POS, 3, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderCrowdVertex),
            (const void*)offsetof(RenderCrowdVertex, pos)
        );
        glVertexAttribPointer(
            ATTR_NORMAL, 3, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderCrowdVertex),
            (const void*)offsetof(RenderCrowdVertex, normal)
        );
        glVertexAttribPointer(
            ATTR_COLOR, 3, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderCrowdVertex),
            (const void*)offsetof(RenderCrowdVertex, color)
        );
        glVertexAttribPointer(
            ATTR_ANIM, 4, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderCrowdVertex),
            (const void*)offsetof(RenderCrowdVertex, anim)
        );
        rb.bound_vbo = slot->vbo;
    }

    glDrawArrays(GL_TRIANGLES, 0, slot->vertex_count);
}

void render_draw_effects(const RenderEffectVertex* verts, int vertex_count)
{
    if (!rb.initialized || verts == NULL || vertex_count < 3) return;
    if (vertex_count > EFFECT_MAX_VERTS) vertex_count = EFFECT_MAX_VERTS;
    vertex_count -= vertex_count % 3;

    switch_pass(PASS_EFFECT);
    upload_effect_scene_uniforms();
    glBindBuffer(GL_ARRAY_BUFFER, rb.effect_vbo);
    rb.bound_vbo = rb.effect_vbo;
    // Orphan the last frame's storage so the driver never waits on a draw still reading it.
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(EFFECT_MAX_VERTS * sizeof(RenderEffectVertex)), NULL, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)((size_t)vertex_count * sizeof(RenderEffectVertex)), verts);
    glVertexAttribPointer(
        ATTR_POS, 3, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderEffectVertex),
        (const void*)offsetof(RenderEffectVertex, pos)
    );
    glVertexAttribPointer(
        ATTR_COLOR, 4, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(RenderEffectVertex),
        (const void*)offsetof(RenderEffectVertex, color)
    );
    glDrawArrays(GL_TRIANGLES, 0, vertex_count);
}

void begin_2d_render(const ScreenGeometry* screen)
{
    if (!rb.initialized) return;
    apply_viewport(screen);
    switch_pass(PASS_2D);
    if (rb.proj_2d_dirty) {
        flush_2d_batch();
        glUniformMatrix4fv(rb.u2d_proj, 1, GL_FALSE, rb.proj_2d.m);
        rb.proj_2d_dirty = 0;
    }
}

void render_set_scissor_2d(const ScreenGeometry* screen, float x, float y, float width, float height)
{
    if (!rb.initialized || screen == NULL) return;
    flush_2d_batch();
    ViewportRect sc = screen_frame_to_scissor(screen, x, y, width, height);
    if (!rb.scissor_enabled) {
        glEnable(GL_SCISSOR_TEST);
        rb.scissor_enabled = 1;
    }
    glScissor(sc.x, sc.y, sc.width, sc.height);
    rb.scissor_frame = (ScreenRect){x, y, width, height};
}

void render_clear_scissor_2d(void)
{
    if (!rb.initialized) return;
    flush_2d_batch();
    if (rb.scissor_enabled) {
        glDisable(GL_SCISSOR_TEST);
        rb.scissor_enabled = 0;
    }
}

int render_scissor_2d(ScreenRect* out)
{
    if (!rb.initialized || !rb.scissor_enabled) return 0;
    *out = rb.scissor_frame;
    return 1;
}

void draw_texture_2d(RenderTexture texture, float x, float y, float width, float height)
{
    if (!rb.initialized) return;
    // Textures are loaded vertically flipped (stbi_set_flip_vertically_on_load(1)), so v=1 is top.
    const Quad2D q = {
        .tex = (GLuint)texture,
        .blend = 0,
        .color = {1.0f, 1.0f, 1.0f, 1.0f},
        .x0 = x,
        .y0 = y,
        .x1 = x + width,
        .y1 = y + height,
        .u0 = 0.0f,
        .v0 = 1.0f,
        .u1 = 1.0f,
        .v1 = 0.0f,
    };
    push_2d_quad(&q);
}

void render_draw_rect_2d(float x, float y, float width, float height, float r, float g, float b, float a)
{
    if (!rb.initialized) return;
    const Quad2D q = {
        .tex = rb.white_texture,
        .blend = 1,
        .color = {r, g, b, a},
        .x0 = x,
        .y0 = y,
        .x1 = x + width,
        .y1 = y + height,
        .u0 = 0.0f,
        .v0 = 0.0f,
        .u1 = 1.0f,
        .v1 = 1.0f,
    };
    push_2d_quad(&q);
}

void render_draw_quad_2d(
    float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float r, float g, float b, float a
)
{
    if (!rb.initialized) return;
    if (rb.batch_quad_count > 0 &&
        (rb.batch_quad_count >= BATCH_2D_MAX_QUADS || rb.batch_texture != rb.white_texture || rb.batch_blend != 1 ||
         rb.batch_color[0] != r || rb.batch_color[1] != g || rb.batch_color[2] != b || rb.batch_color[3] != a)) {
        flush_2d_batch();
    }
    if (rb.batch_quad_count == 0) {
        rb.batch_texture = rb.white_texture;
        rb.batch_blend = 1;
        rb.batch_color[0] = r;
        rb.batch_color[1] = g;
        rb.batch_color[2] = b;
        rb.batch_color[3] = a;
    }
    int base = rb.batch_quad_count * 4;
    rb.batch_verts[base + 0] = (RenderVertex2D){{x0, y0}, {0.0f, 0.0f}};
    rb.batch_verts[base + 1] = (RenderVertex2D){{x1, y1}, {0.0f, 1.0f}};
    rb.batch_verts[base + 2] = (RenderVertex2D){{x2, y2}, {1.0f, 1.0f}};
    rb.batch_verts[base + 3] = (RenderVertex2D){{x3, y3}, {1.0f, 0.0f}};
    rb.batch_quad_count++;
}

void render_draw_font_quads_2d(
    RenderTexture font_texture, const FontQuad* quads, int count, float r, float g, float b, float a
)
{
    if (!rb.initialized || quads == NULL || count <= 0) return;
    for (int i = 0; i < count; i++) {
        const FontQuad* fq = &quads[i];
        const Quad2D q = {
            .tex = (GLuint)font_texture,
            .blend = 1,
            .color = {r, g, b, a},
            .x0 = fq->x0,
            .y0 = fq->y0,
            .x1 = fq->x1,
            .y1 = fq->y1,
            .u0 = fq->u0,
            .v0 = fq->v0,
            .u1 = fq->u1,
            .v1 = fq->v1,
        };
        push_2d_quad(&q);
    }
}

#endif /* !NO_RENDER */
