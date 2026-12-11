#include "render.h"

#ifdef NO_RENDER

int render_init(void)
{
    return 0;
}

void render_shutdown(void)
{
}

void render_begin_frame(const RenderState* rs)
{
    (void)rs;
}

void render_end_frame(void)
{
}

void render_clear_depth(void)
{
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
    return RENDER_INVALID_TEXTURE;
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

RenderMesh render_create_batched_mesh(const MeshObject* mesh, const Mat4* transforms, int count)
{
    (void)mesh;
    (void)transforms;
    (void)count;
    return RENDER_INVALID_MESH;
}

void render_destroy_mesh(RenderMesh mesh)
{
    (void)mesh;
}

void begin_3d_render(const RenderState* rs)
{
    (void)rs;
}

void render_set_3d_camera(Vector3D eye, Vector3D target, Vector3D up)
{
    (void)eye;
    (void)target;
    (void)up;
}

void render_set_3d_light(Vector3D world_pos)
{
    (void)world_pos;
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

void begin_2d_render(const RenderState* rs)
{
    (void)rs;
}

void render_set_scissor_2d(const RenderState* rs, float x, float y, float width, float height)
{
    (void)rs;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
}

void render_clear_scissor_2d(void)
{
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
#define BATCH_2D_MAX_QUADS 256
#define BATCH_2D_MAX_VERTS (BATCH_2D_MAX_QUADS * 4)
#define BATCH_2D_MAX_INDICES (BATCH_2D_MAX_QUADS * 6)

#define ATTR_POS 0
#define ATTR_UV 1
#define ATTR_NORMAL 2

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
} MeshSlot;

typedef enum {
    PASS_NONE = 0,
    PASS_3D = 1,
    PASS_2D = 2,
} RenderPass;

typedef struct {
    int initialized;

    // 3D shader program and uniform locations
    GLuint prog_3d;
    GLint u3d_mvp;
    GLint u3d_model;
    GLint u3d_normal_mat;
    GLint u3d_light_pos;
    GLint u3d_lit;
    GLint u3d_use_tex;
    GLint u3d_color;
    GLint u3d_tex;

    // 2D shader program and uniform locations
    GLuint prog_2d;
    GLint u2d_proj;
    GLint u2d_tex;
    GLint u2d_color;

    // Shared GPU helpers
    GLuint white_texture;
    GLuint batch_vbo;
    GLuint batch_ibo;

    // 3D mesh VBO table (1-based RenderMesh handle -> meshes[handle - 1])
    MeshSlot meshes[MAX_RENDER_MESHES];

    // Cached matrices & light
    Mat4 proj_3d;
    Mat4 view_3d;
    Mat4 view_proj_3d;
    Mat4 proj_2d;
    float effective_aspect;
    int proj_2d_dirty;
    Vector3D light_pos;

    // Cached GL state (avoids redundant driver calls)
    RenderPass active_pass;
    GLuint bound_vbo;
    GLuint bound_texture;
    int depth_write_enabled;
    int blend_enabled;
    int scissor_enabled;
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
                                                    "uniform vec3 u_light_pos;\n"
                                                    "uniform float u_lit;\n"
                                                    "varying PNB_VARYING_PREC vec2 v_uv;\n"
                                                    "varying PNB_VARYING_PREC float v_light;\n"
                                                    "void main() {\n"
                                                    "    gl_Position = u_mvp * vec4(a_pos, 1.0);\n"
                                                    "    v_uv = a_uv;\n"
                                                    "    vec3 world_pos = (u_model * vec4(a_pos, 1.0)).xyz;\n"
                                                    "    vec3 n = u_normal_mat * a_normal;\n"
                                                    "    vec3 l = normalize(u_light_pos - world_pos);\n"
                                                    "    float ndotl = max(dot(n, l), 0.0);\n"
                                                    "    float shade = clamp(0.32 + 0.8 * ndotl, 0.0, 1.0);\n"
                                                    "    v_light = mix(1.0, shade, u_lit);\n"
                                                    "}\n";

static const char* FRAG_3D_SRC =
    FRAG_SHADER_HEADER "uniform sampler2D u_tex;\n"
                       "uniform vec4 u_color;\n"
                       "uniform float u_use_tex;\n"
                       "varying PNB_VARYING_PREC vec2 v_uv;\n"
                       "varying PNB_VARYING_PREC float v_light;\n"
                       "void main() {\n"
                       "    vec4 texel = mix(vec4(1.0), texture2D(u_tex, v_uv), u_use_tex);\n"
                       "    gl_FragColor = vec4(texel.rgb * u_color.rgb * v_light, texel.a * u_color.a);\n"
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

static GLuint compile_shader(GLenum type, const char* source, const char* label)
{
    GLuint shader = glCreateShader(type);
    if (shader == 0) {
        fprintf(stderr, "render: glCreateShader failed for %s\n", label);
        return 0;
    }
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[512];
        glGetShaderInfoLog(shader, (GLsizei)sizeof(log), NULL, log);
        fprintf(stderr, "render: %s shader compile error:\n%s\n", label, log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static GLuint link_program(const char* vert_src, const char* frag_src, const char* label, int bind_normal)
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
    glBindAttribLocation(prog, ATTR_UV, "a_uv");
    if (bind_normal) {
        glBindAttribLocation(prog, ATTR_NORMAL, "a_normal");
    }
    glLinkProgram(prog);

    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[512];
        glGetProgramInfoLog(prog, (GLsizei)sizeof(log), NULL, log);
        fprintf(stderr, "render: %s program link error:\n%s\n", label, log);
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

static void apply_viewport(const RenderState* rs)
{
    float aspect =
        render_clamp_aspect(rs->framebuffer_width, rs->framebuffer_height, MIN_ASPECT_RATIO, PERSPECTIVE_ASPECT_RATIO);
    ViewportRect vp = render_compute_viewport(rs->framebuffer_width, rs->framebuffer_height, aspect);
    if (vp.x != rb.viewport.x || vp.y != rb.viewport.y || vp.width != rb.viewport.width ||
        vp.height != rb.viewport.height) {
        glViewport(vp.x, vp.y, vp.width, vp.height);
        rb.viewport = vp;
    }
    if (aspect != rb.effective_aspect) {
        float fovy = render_fovy_for_aspect(PERSPECTIVE_FOV_Y_DEGREES, PERSPECTIVE_ASPECT_RATIO, aspect);
        float top = 0.0f;
        float bottom = (float)VIRTUAL_HEIGHT;
        render_compute_2d_bounds((float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, aspect, &top, &bottom);
        rb.proj_3d = mat4_perspective(fovy, aspect, 0.1f, 250.0f);
        rb.view_proj_3d = mat4_mul(rb.proj_3d, rb.view_3d);
        rb.proj_2d = mat4_ortho(0.0f, (float)VIRTUAL_WIDTH, bottom, top, -1.0f, 1.0f);
        rb.effective_aspect = aspect;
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

    glDrawElements(GL_TRIANGLES, rb.batch_quad_count * 6, GL_UNSIGNED_SHORT, (const void*)0);
    rb.batch_quad_count = 0;
}

static void push_2d_quad(
    GLuint tex, int blend, float r, float g, float b, float a, float x0, float y0, float x1, float y1, float u0,
    float v0, float u1, float v1
)
{
    if (rb.batch_quad_count > 0 &&
        (rb.batch_quad_count >= BATCH_2D_MAX_QUADS || rb.batch_texture != tex || rb.batch_blend != blend ||
         rb.batch_color[0] != r || rb.batch_color[1] != g || rb.batch_color[2] != b || rb.batch_color[3] != a)) {
        flush_2d_batch();
    }

    if (rb.batch_quad_count == 0) {
        rb.batch_texture = tex;
        rb.batch_blend = blend;
        rb.batch_color[0] = r;
        rb.batch_color[1] = g;
        rb.batch_color[2] = b;
        rb.batch_color[3] = a;
    }

    int base = rb.batch_quad_count * 4;
    // Order: TL -> BL -> BR -> TR (CCW front-facing under Y-down ortho).
    rb.batch_verts[base + 0] = (RenderVertex2D){{x0, y0}, {u0, v0}};
    rb.batch_verts[base + 1] = (RenderVertex2D){{x0, y1}, {u0, v1}};
    rb.batch_verts[base + 2] = (RenderVertex2D){{x1, y1}, {u1, v1}};
    rb.batch_verts[base + 3] = (RenderVertex2D){{x1, y0}, {u1, v0}};
    rb.batch_quad_count++;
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
        fprintf(stderr, "render: mesh slot table full (%d)\n", MAX_RENDER_MESHES);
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

static void
unpack_mesh_vertices(const MeshObject* mesh, const Mat4* model_opt, const Mat3* normal_mat_opt, RenderVertex3D* out)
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

        if (model_opt != NULL) {
            p = mat4_transform_point(*model_opt, p);
        }
        if (normal_mat_opt != NULL) {
            n = mat3_transform_vec(*normal_mat_opt, n);
        }

        out[out_idx++] = (RenderVertex3D){{p.x, p.y, p.z}, {n.x, n.y, n.z}, {u, v}};
    }
}

int render_init(void)
{
    memset(&rb, 0, sizeof(rb));

#ifndef __EMSCRIPTEN__
    GLenum glew_err = glewInit();
    if (glew_err != GLEW_OK) {
        fprintf(stderr, "render: failed to initialize GLEW: %s\n", glewGetErrorString(glew_err));
        return -1;
    }
    if (!GLEW_VERSION_2_0) {
        fprintf(stderr, "render: OpenGL 2.0+ is required\n");
        return -1;
    }
#endif

    rb.prog_3d = link_program(VERT_3D_SRC, FRAG_3D_SRC, "3D", 1);
    rb.prog_2d = link_program(VERT_2D_SRC, FRAG_2D_SRC, "2D", 0);
    if (rb.prog_3d == 0 || rb.prog_2d == 0) {
        render_shutdown();
        return -1;
    }

    rb.u3d_mvp = glGetUniformLocation(rb.prog_3d, "u_mvp");
    rb.u3d_model = glGetUniformLocation(rb.prog_3d, "u_model");
    rb.u3d_normal_mat = glGetUniformLocation(rb.prog_3d, "u_normal_mat");
    rb.u3d_light_pos = glGetUniformLocation(rb.prog_3d, "u_light_pos");
    rb.u3d_lit = glGetUniformLocation(rb.prog_3d, "u_lit");
    rb.u3d_use_tex = glGetUniformLocation(rb.prog_3d, "u_use_tex");
    rb.u3d_color = glGetUniformLocation(rb.prog_3d, "u_color");
    rb.u3d_tex = glGetUniformLocation(rb.prog_3d, "u_tex");

    rb.u2d_proj = glGetUniformLocation(rb.prog_2d, "u_proj");
    rb.u2d_tex = glGetUniformLocation(rb.prog_2d, "u_tex");
    rb.u2d_color = glGetUniformLocation(rb.prog_2d, "u_color");

    // 1x1 opaque white fallback texture (avoids unbound-sampler warnings in WebGL 1).
    static const unsigned char white_px[4] = {255, 255, 255, 255};
    glGenTextures(1, &rb.white_texture);
    glBindTexture(GL_TEXTURE_2D, rb.white_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white_px);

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

    if (rb.white_texture == 0 || rb.batch_vbo == 0 || rb.batch_ibo == 0) {
        render_shutdown();
        return -1;
    }

    // Initial projection matrices (updated lazily in apply_viewport if framebuffer aspect changes).
    rb.effective_aspect = PERSPECTIVE_ASPECT_RATIO;
    rb.proj_2d_dirty = 0;
    rb.proj_3d = mat4_perspective(PERSPECTIVE_FOV_Y_DEGREES, PERSPECTIVE_ASPECT_RATIO, 0.1f, 250.0f);
    rb.view_3d = mat4_identity();
    rb.view_proj_3d = rb.proj_3d;
    rb.proj_2d = mat4_ortho(0.0f, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, 0.0f, -1.0f, 1.0f);
    rb.light_pos = (Vector3D){LIGHT_SOURCE_POSITION_X, LIGHT_SOURCE_POSITION_Y, LIGHT_SOURCE_POSITION_Z};

    // Bind sampler uniforms to texture unit 0 once.
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(rb.prog_3d);
    glUniform1i(rb.u3d_tex, 0);
    glUseProgram(rb.prog_2d);
    glUniform1i(rb.u2d_tex, 0);
    glUniformMatrix4fv(rb.u2d_proj, 1, GL_FALSE, rb.proj_2d.m);

    // Base GL state
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
#ifdef __EMSCRIPTEN__
    glClearDepthf(1.0f);
#else
    glClearDepth(1.0);
#endif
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

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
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
    if (rb.prog_2d != 0) {
        glDeleteProgram(rb.prog_2d);
    }
    memset(&rb, 0, sizeof(rb));
}

void render_begin_frame(const RenderState* rs)
{
    if (!rb.initialized) return;
    flush_2d_batch();
    if (rb.scissor_enabled) {
        glDisable(GL_SCISSOR_TEST);
        rb.scissor_enabled = 0;
    }

    // Ensure depth writes are enabled before clearing, and clear the whole framebuffer so
    // letterbox/pillarbox bars outside the 16:9 viewport remain solid black after any resize.
    if (!rb.depth_write_enabled) {
        glDepthMask(GL_TRUE);
        rb.depth_write_enabled = 1;
    }
    glViewport(0, 0, rs->framebuffer_width, rs->framebuffer_height);
    rb.viewport = (ViewportRect){0, 0, rs->framebuffer_width, rs->framebuffer_height};
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    apply_viewport(rs);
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

    unpack_mesh_vertices(mesh, NULL, NULL, verts);
    RenderMesh handle = upload_vbo_3d(verts, (GLsizei)vertex_count);
    free(verts);
    return handle;
}

RenderMesh render_create_batched_mesh(const MeshObject* mesh, const Mat4* transforms, int count)
{
    if (!rb.initialized || mesh == NULL || mesh->face_count == 0 || transforms == NULL || count <= 0 ||
        mesh->face_count > (unsigned int)(INT_MAX / 12)) {
        return RENDER_INVALID_MESH;
    }

    unsigned int verts_per_instance = mesh->face_count * 3;
    if ((size_t)count > (size_t)INT_MAX / (size_t)verts_per_instance) {
        return RENDER_INVALID_MESH;
    }
    size_t total_verts = (size_t)verts_per_instance * (size_t)count;
    RenderVertex3D* verts = (RenderVertex3D*)malloc(total_verts * sizeof(RenderVertex3D));
    if (verts == NULL) {
        return RENDER_INVALID_MESH;
    }

    for (int i = 0; i < count; i++) {
        Mat3 normal_mat = mat4_normal_matrix(transforms[i]);
        unpack_mesh_vertices(mesh, &transforms[i], &normal_mat, verts + (size_t)i * (size_t)verts_per_instance);
    }

    RenderMesh handle = upload_vbo_3d(verts, (GLsizei)total_verts);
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
        slot->vbo = 0;
        slot->vertex_count = 0;
        slot->in_use = 0;
    }
}

void begin_3d_render(const RenderState* rs)
{
    if (!rb.initialized) return;
    flush_2d_batch();
    if (rb.scissor_enabled) {
        glDisable(GL_SCISSOR_TEST);
        rb.scissor_enabled = 0;
    }
    apply_viewport(rs);

    if (rb.active_pass != PASS_3D) {
        glUseProgram(rb.prog_3d);
        glUniform3f(rb.u3d_light_pos, rb.light_pos.x, rb.light_pos.y, rb.light_pos.z);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        glEnableVertexAttribArray(ATTR_NORMAL);
        rb.bound_vbo = 0;
        rb.last_shading = -1;
        rb.active_pass = PASS_3D;
    }
    set_blend_cached(0);
}

void render_set_3d_camera(Vector3D eye, Vector3D target, Vector3D up)
{
    if (!rb.initialized) return;
    rb.view_3d = mat4_look_at(eye, target, up);
    rb.view_proj_3d = mat4_mul(rb.proj_3d, rb.view_3d);
}

void render_set_3d_light(Vector3D world_pos)
{
    if (!rb.initialized) return;
    rb.light_pos = world_pos;
    if (rb.active_pass == PASS_3D) {
        glUniform3f(rb.u3d_light_pos, world_pos.x, world_pos.y, world_pos.z);
    }
}

void render_set_depth_write(int enabled)
{
    if (!rb.initialized) return;
    int want = enabled ? 1 : 0;
    if (rb.depth_write_enabled != want) {
        glDepthMask(want ? GL_TRUE : GL_FALSE);
        rb.depth_write_enabled = want;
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

    Mat4 mvp = mat4_mul(rb.view_proj_3d, model);
    Mat3 normal_mat = mat4_normal_matrix(model);

    glUniformMatrix4fv(rb.u3d_mvp, 1, GL_FALSE, mvp.m);
    glUniformMatrix4fv(rb.u3d_model, 1, GL_FALSE, model.m);
    glUniformMatrix3fv(rb.u3d_normal_mat, 1, GL_FALSE, normal_mat.m);

    if (shading == RENDER_SHADING_SHADOW) {
        set_blend_cached(1);
        bind_texture_cached(rb.white_texture);
        if (rb.last_shading != (int)shading) {
            glUniform1f(rb.u3d_lit, 0.0f);
            glUniform1f(rb.u3d_use_tex, 0.0f);
            glUniform4f(rb.u3d_color, 0.0f, 0.0f, 0.0f, 0.5f);
            rb.last_shading = (int)shading;
        }
    } else if (shading == RENDER_SHADING_UNLIT) {
        set_blend_cached(0);
        bind_texture_cached((GLuint)texture);
        if (rb.last_shading != (int)shading) {
            glUniform1f(rb.u3d_lit, 0.0f);
            glUniform1f(rb.u3d_use_tex, 1.0f);
            glUniform4f(rb.u3d_color, 1.0f, 1.0f, 1.0f, 1.0f);
            rb.last_shading = (int)shading;
        }
    } else {
        set_blend_cached(0);
        bind_texture_cached((GLuint)texture);
        if (rb.last_shading != (int)shading) {
            glUniform1f(rb.u3d_lit, 1.0f);
            glUniform1f(rb.u3d_use_tex, 1.0f);
            glUniform4f(rb.u3d_color, 1.0f, 1.0f, 1.0f, 1.0f);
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

    glDrawArrays(GL_TRIANGLES, 0, slot->vertex_count);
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

    glDrawArrays(GL_TRIANGLES, 0, slot->vertex_count);
}

void begin_2d_render(const RenderState* rs)
{
    if (!rb.initialized) return;
    apply_viewport(rs);

    if (rb.active_pass != PASS_2D) {
        glUseProgram(rb.prog_2d);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisableVertexAttribArray(ATTR_NORMAL);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, rb.batch_ibo);
        rb.bound_vbo = 0;
        rb.active_pass = PASS_2D;
    }
    if (rb.proj_2d_dirty) {
        flush_2d_batch();
        glUniformMatrix4fv(rb.u2d_proj, 1, GL_FALSE, rb.proj_2d.m);
        rb.proj_2d_dirty = 0;
    }
}

void render_set_scissor_2d(const RenderState* rs, float x, float y, float width, float height)
{
    if (!rb.initialized || rs == NULL) return;
    flush_2d_batch();
    ViewportRect sc = render_virtual_to_scissor(
        x, y, width, height, rs->framebuffer_width, rs->framebuffer_height, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT,
        MIN_ASPECT_RATIO, PERSPECTIVE_ASPECT_RATIO
    );
    if (!rb.scissor_enabled) {
        glEnable(GL_SCISSOR_TEST);
        rb.scissor_enabled = 1;
    }
    glScissor(sc.x, sc.y, sc.width, sc.height);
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

void draw_texture_2d(RenderTexture texture, float x, float y, float width, float height)
{
    if (!rb.initialized) return;
    // Textures are loaded vertically flipped (stbi_set_flip_vertically_on_load(1)), so v=1 is top.
    push_2d_quad((GLuint)texture, 0, 1.0f, 1.0f, 1.0f, 1.0f, x, y, x + width, y + height, 0.0f, 1.0f, 1.0f, 0.0f);
}

void render_draw_rect_2d(float x, float y, float width, float height, float r, float g, float b, float a)
{
    if (!rb.initialized) return;
    push_2d_quad(rb.white_texture, 1, r, g, b, a, x, y, x + width, y + height, 0.0f, 0.0f, 1.0f, 1.0f);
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
        const FontQuad* q = &quads[i];
        push_2d_quad((GLuint)font_texture, 1, r, g, b, a, q->x0, q->y0, q->x1, q->y1, q->u0, q->v0, q->u1, q->v1);
    }
}

#endif /* !NO_RENDER */
