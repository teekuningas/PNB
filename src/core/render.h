#ifndef RENDER_H
#define RENDER_H

// Graphics-API-agnostic render backend interface.
// No OpenGL, GLEW, GLU, or GLFW types cross this header: render.c is the sole translation
// unit that speaks OpenGL/WebGL. Swapping or porting the graphics backend touches render.c alone.

#include <stdint.h>
#include "foundation.h"
#include "loadobj.h"
#include "mat4.h"
#include "scene_light.h"
#include "screen.h"
#include "text_layout.h"

typedef uint32_t RenderTexture;
typedef uint32_t RenderMesh;
typedef uint32_t RenderCrowdMesh;

#define RENDER_INVALID_TEXTURE 0u
#define RENDER_INVALID_MESH 0u
#define RENDER_INVALID_CROWD_MESH 0u

typedef enum {
    RENDER_TEX_FORMAT_RGB8 = 0,
    RENDER_TEX_FORMAT_RGBA8 = 1,
} RenderTextureFormat;

typedef enum {
    RENDER_TEX_WRAP_REPEAT = 0,
    RENDER_TEX_WRAP_CLAMP = 1,
} RenderTextureWrap;

typedef struct {
    int generate_mipmaps;
    RenderTextureWrap wrap;
} RenderTextureParams;

typedef enum {
    RENDER_SHADING_LIT = 0,
    RENDER_SHADING_UNLIT = 1,
    RENDER_SHADING_SHADOW = 2,
    RENDER_SHADING_LIT_DECAL = 3,
} RenderShadingMode;

// One vertex of the static GPU-animated stadium crowd mesh.
// anim = (seed [0..1], part_weight {0=static, 0.5=torso/head, 1=left arm, 2=right arm},
//         allegiance {-1=away, 0=neutral, +1=home}, color_role {0=literal, 1..4=team palette}).
typedef struct {
    float pos[3];
    float normal[3];
    float color[3];
    float anim[4];
} RenderCrowdVertex;

// One vertex of the soft effects drawn over the scene (the ball's marks): a world position and a straight-alpha
// colour. Effects are lit by whoever builds them; the backend only fades them into the haze.
typedef struct {
    float pos[3];
    float color[4];
} RenderEffectVertex;

typedef struct {
    float time_seconds;
    float liveliness; // [0, 1] how much the seated spectators sway; a pitch's hush stills them
    float applause_level; // 0 watching, 1 a polite round clapped seated, 2 a cheer clapped standing
    float applause_envelope; // [0, 1] how strongly the round is clapped now
    float applause_groups[3]; // participation flags for home, away, neutral
    float home_primary[3];
    float home_accent[3];
    float away_primary[3];
    float away_accent[3];
} RenderCrowdParams;

// Backend lifecycle (call after creating the GL context, and before destroying it).
int render_init(void);
void render_shutdown(void);

// Frame boundaries and depth clear.
void render_begin_frame(const ScreenGeometry* screen);
void render_end_frame(void);
// The whole framebuffer as last drawn, as tightly packed RGB rows from the top: 3 bytes a pixel, for a tool that saves
// what the screen shows. Returns 0 on success.
int render_read_rgb(const ScreenGeometry* screen, unsigned char* rgb);
void render_clear_depth(void);
// Softly blur the active viewport in-place (half-res 2-pass Gaussian; macro DoF for hutunkeitto and Pause).
void render_blur_screen(const ScreenGeometry* screen, float radius);

// GPU resource creation and destruction.
RenderTexture render_create_texture(
    int width, int height, RenderTextureFormat format, const unsigned char* pixels, RenderTextureParams params
);
void render_update_texture(
    RenderTexture texture, int width, int height, RenderTextureFormat format, const unsigned char* pixels,
    int generate_mipmaps
);
void render_destroy_texture(RenderTexture texture);

RenderMesh render_create_mesh(const MeshObject* mesh);
void render_destroy_mesh(RenderMesh mesh);

// A mesh that moves: its corners keep their places in the texture and its triangles keep their corners, while the
// corners' points and normals are given again each time it moves. Corners are at most 65535.
RenderMesh render_create_moving_mesh(
    int corner_count, const float* corner_uvs, int triangle_count, const unsigned short* triangles
);
// The corners' new points and normals, three floats each, in the order the mesh was created with.
void render_move_mesh(RenderMesh mesh, const float* corner_points, const float* corner_normals);

RenderCrowdMesh render_create_crowd_mesh(const RenderCrowdVertex* verts, int vertex_count);
void render_destroy_crowd_mesh(RenderCrowdMesh mesh);

// 3D pass.
void begin_3d_render(const ScreenGeometry* screen);
void render_set_3d_camera(Vector3D eye, Vector3D target, Vector3D up);
void render_set_scene_light(const SceneLight* light);
void render_draw_sky_dome(float time_seconds);
void render_set_depth_write(int enabled);
void render_draw_mesh(RenderMesh mesh, RenderTexture texture, Mat4 model, RenderShadingMode shading);
void render_draw_mesh_color(RenderMesh mesh, Mat4 model, float r, float g, float b, float a);
void render_draw_crowd(RenderCrowdMesh mesh, const RenderCrowdParams* params);
// Translucent triangles that fade into the scene: tested against its depth, never hiding what lies behind them.
void render_draw_effects(const RenderEffectVertex* verts, int vertex_count);

// 2D pass (virtual 1920x1080 coordinates, top-left origin, Y down).
void begin_2d_render(const ScreenGeometry* screen);
void render_set_scissor_2d(const ScreenGeometry* screen, float x, float y, float width, float height);
void render_clear_scissor_2d(void);
// The 2D clip in force now, in frame units: 1 and the rect while one clips, else 0. For the picture's audits.
int render_scissor_2d(ScreenRect* out);
void draw_texture_2d(RenderTexture texture, float x, float y, float width, float height);
void render_draw_rect_2d(float x, float y, float width, float height, float r, float g, float b, float a);
void render_draw_quad_2d(
    float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float r, float g, float b, float a
);
void render_draw_font_quads_2d(
    RenderTexture font_texture, const FontQuad* quads, int count, float r, float g, float b, float a
);

#endif /* RENDER_H */
