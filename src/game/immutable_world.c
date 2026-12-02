/*
    Static stadium scenery (ground tiles, surrounding grass, fences, pitching plate) and field-geometry
    initialization. All fence segments and grass tiles are baked into two static VBOs at init time so the
    entire stadium renders in 15 draw calls instead of ~230.
*/

#include "immutable_world.h"

#include <stdio.h>
#include <string.h>
#include "field.h"
#include "field_layout.h"
#include "loadobj.h"
#include "mat4.h"
#include "render.h"
#include "session.h"

#define FIELD_TILE_COUNT 12
#define GRASS_TILE_COUNT 18
#define FENCE_HEIGHT 3.0f
#define FENCE_PIECE_WIDTH 4.0f
#define MAX_FENCE_PIECES 256

typedef struct {
    RenderTexture field_textures[FIELD_TILE_COUNT];
    Mat4 field_transforms[FIELD_TILE_COUNT];
    RenderTexture grass_texture;
    RenderTexture fence_texture;
    RenderTexture plate_texture;
    RenderMesh plane_mesh;
    RenderMesh plate_mesh;
    RenderMesh grass_batched_mesh;
    RenderMesh fence_batched_mesh;
    Mat4 plate_transform;
} ImmutableWorldRender;

static ImmutableWorldRender world_render;

static Mat4 ground_tile_transform(int gx, int gy)
{
    Mat4 trans = mat4_translate(
        GROUND_WIDTH * (float)gy - GROUND_WIDTH + GROUND_OFFSET_X, 0.0f, -GROUND_LENGTH * (float)gx + GROUND_OFFSET_Z
    );
    Mat4 rot = mat4_rotate_y(90.0f);
    Mat4 scale = mat4_scale(GROUND_LENGTH / 2.0f, 1.0f, GROUND_WIDTH / 2.0f);
    return mat4_mul(mat4_mul(trans, rot), scale);
}

static int build_fence_transforms(Mat4* out, int max_count)
{
    int count = 0;
    const Mat4 lift = mat4_translate(0.0f, 1.0f, 0.0f);
    const Mat4 rx_pos = mat4_rotate_x(90.0f);
    const Mat4 rx_neg = mat4_rotate_x(-90.0f);
    const Mat4 ry_pos = mat4_rotate_y(90.0f);
    const Mat4 ry_neg = mat4_rotate_y(-90.0f);

    const Mat4 fb_scale = mat4_scale(FENCE_PIECE_WIDTH / 2.0f, FENCE_HEIGHT / 2.0f, 1.0f);
    const Mat4 lr_scale = mat4_scale(1.0f, FENCE_HEIGHT / 2.0f, FENCE_PIECE_WIDTH / 2.0f);
    const Mat4 fb_back_local = mat4_mul(mat4_mul(fb_scale, lift), rx_pos);
    const Mat4 fb_front_rev_local = mat4_mul(mat4_mul(fb_scale, lift), rx_neg);
    const Mat4 left_local = mat4_mul(mat4_mul(mat4_mul(lr_scale, lift), ry_pos), rx_pos);
    const Mat4 right_local = mat4_mul(mat4_mul(mat4_mul(lr_scale, lift), ry_neg), rx_pos);

    int fb_count = (int)(5 * GROUND_WIDTH / FENCE_PIECE_WIDTH);
    for (int i = 0; i < fb_count && count < max_count; i++) {
        float x = FENCE_PIECE_WIDTH / 2.0f + FIELD_LEFT + (float)i * FENCE_PIECE_WIDTH;
        out[count++] = mat4_mul(mat4_translate(x, 0.0f, FIELD_BACK), fb_back_local);
    }
    for (int i = 0; i < fb_count && count + 1 < max_count; i++) {
        float x = FENCE_PIECE_WIDTH / 2.0f + FIELD_LEFT + (float)i * FENCE_PIECE_WIDTH;
        Mat4 t = mat4_translate(x, 0.0f, FIELD_FRONT);
        // Front fence is double-sided so it stays visible when the camera pulls behind home.
        out[count++] = mat4_mul(t, fb_back_local);
        out[count++] = mat4_mul(t, fb_front_rev_local);
    }

    int lr_count = (int)(6 * GROUND_LENGTH / FENCE_PIECE_WIDTH);
    for (int i = 0; i < lr_count && count < max_count; i++) {
        float z = FIELD_BACK + FENCE_PIECE_WIDTH / 2.0f + (float)i * FENCE_PIECE_WIDTH;
        out[count++] = mat4_mul(mat4_translate(FIELD_LEFT, 0.0f, z), left_local);
    }
    for (int i = 0; i < lr_count && count < max_count; i++) {
        float z = FIELD_BACK + FENCE_PIECE_WIDTH / 2.0f + (float)i * FENCE_PIECE_WIDTH;
        out[count++] = mat4_mul(mat4_translate(FIELD_RIGHT, 0.0f, z), right_local);
    }
    return count;
}

int init_immutable_world(StateInfo* stateInfo, ResourceManager* rm)
{
    memset(&world_render, 0, sizeof(world_render));

    // Resolve static textures and models once.
    char path[64];
    for (int i = 0; i < FIELD_TILE_COUNT; i++) {
        snprintf(path, sizeof(path), "data/textures/kentta/osa%d.png", i + 1);
        world_render.field_textures[i] = resource_manager_get_texture(rm, path);
    }
    world_render.grass_texture = resource_manager_get_texture(rm, "data/textures/grassTexture.png");
    world_render.fence_texture = resource_manager_get_texture(rm, "data/textures/fence.png");
    world_render.plate_texture = resource_manager_get_texture(rm, "data/textures/plate.png");
    world_render.plane_mesh = resource_manager_get_model(rm, "data/models/plane.obj");
    world_render.plate_mesh = resource_manager_get_model(rm, "data/models/plate.obj");
    world_render.plate_transform = mat4_scale(PLATE_WIDTH / 2.0f, 0.5f, PLATE_WIDTH / 2.0f);

    // Precompute the 12 painted field tile transforms.
    for (int gy = 0; gy < 3; gy++) {
        for (int gx = 0; gx < 4; gx++) {
            world_render.field_transforms[gy * 4 + gx] = ground_tile_transform(gx, gy);
        }
    }

    // Bake the 18 surrounding grass tiles and all fence pieces into two static VBOs.
    Mat4 grass_transforms[GRASS_TILE_COUNT];
    int grass_count = 0;
    for (int gx = -1; gx < 5; gx++) {
        for (int gy = -1; gy < 4; gy++) {
            if (gx >= 0 && gx < 4 && gy >= 0 && gy < 3) continue;
            if (grass_count < GRASS_TILE_COUNT) {
                grass_transforms[grass_count++] = ground_tile_transform(gx, gy);
            }
        }
    }

    Mat4 fence_transforms[MAX_FENCE_PIECES];
    int fence_count = build_fence_transforms(fence_transforms, MAX_FENCE_PIECES);

    MeshObject plane_obj;
    if (load_obj("data/models/plane.obj", "Plane", &plane_obj) == OBJ_NO_ERROR) {
        world_render.grass_batched_mesh = render_create_batched_mesh(&plane_obj, grass_transforms, grass_count);
        world_render.fence_batched_mesh = render_create_batched_mesh(&plane_obj, fence_transforms, fence_count);
        clean_mesh(&plane_obj);
    }

    field_init_positions(stateInfo->field_positions);
    return 0;
}

void draw_immutable_world(void)
{
    for (int i = 0; i < FIELD_TILE_COUNT; i++) {
        render_draw_mesh(
            world_render.plane_mesh, world_render.field_textures[i], world_render.field_transforms[i],
            RENDER_SHADING_LIT
        );
    }

    Mat4 id = mat4_identity();
    render_draw_mesh(world_render.grass_batched_mesh, world_render.grass_texture, id, RENDER_SHADING_LIT);
    render_draw_mesh(world_render.fence_batched_mesh, world_render.fence_texture, id, RENDER_SHADING_LIT);
    render_draw_mesh(
        world_render.plate_mesh, world_render.plate_texture, world_render.plate_transform, RENDER_SHADING_LIT
    );
}

int clean_immutable_world(void)
{
    render_destroy_mesh(world_render.grass_batched_mesh);
    render_destroy_mesh(world_render.fence_batched_mesh);
    memset(&world_render, 0, sizeof(world_render));
    return 0;
}
