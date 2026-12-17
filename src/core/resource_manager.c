#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "loadobj.h"
#include "render.h"
#include "resource_manager.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

typedef enum { RESOURCE_TYPE_TEXTURE, RESOURCE_TYPE_MODEL } ResourceType;

typedef struct {
    char path[256];
    ResourceType type;
    union {
        RenderTexture texture_id;
        RenderMesh mesh_id;
    } handle;
} Resource;

struct ResourceManager {
    Resource resources[MAX_RESOURCES];
    int count;
};

static Resource* find_resource(ResourceManager* rm, const char* path);
static void add_texture_resource(ResourceManager* rm, const char* path);
static void add_model_resource(ResourceManager* rm, const char* path, const char* object_name);

ResourceManager* resource_manager_init(void)
{
    ResourceManager* rm = (ResourceManager*)malloc(sizeof(ResourceManager));
    if (rm == NULL) {
        printf("Failed to allocate ResourceManager\n");
        return NULL;
    }
    rm->count = 0;
    return rm;
}

void resource_manager_shutdown(ResourceManager* rm)
{
    if (rm == NULL) return;

    for (int i = 0; i < rm->count; ++i) {
        if (rm->resources[i].type == RESOURCE_TYPE_TEXTURE) {
            render_destroy_texture(rm->resources[i].handle.texture_id);
        } else if (rm->resources[i].type == RESOURCE_TYPE_MODEL) {
            render_destroy_mesh(rm->resources[i].handle.mesh_id);
        }
    }
    free(rm);
}

RenderTexture resource_manager_get_texture(ResourceManager* rm, const char* path)
{
    Resource* res = find_resource(rm, path);
    if (res != NULL && res->type == RESOURCE_TYPE_TEXTURE) {
        return res->handle.texture_id;
    }
    printf("Texture not found: %s\n", path);
    return RENDER_INVALID_TEXTURE;
}

RenderMesh resource_manager_get_model(ResourceManager* rm, const char* path)
{
    Resource* res = find_resource(rm, path);
    if (res != NULL && res->type == RESOURCE_TYPE_MODEL) {
        return res->handle.mesh_id;
    }
    printf("Model not found: %s\n", path);
    return RENDER_INVALID_MESH;
}

int resource_manager_load_all_menu_assets(ResourceManager* rm)
{
    add_texture_resource(rm, "data/textures/catcher.png");
    add_texture_resource(rm, "data/textures/batter.png");
    add_texture_resource(rm, "data/textures/empty_background.png");
    add_texture_resource(rm, "data/textures/referee.png");

    add_model_resource(rm, "data/models/plane.obj", "Plane");
    add_model_resource(rm, "data/models/hutunkeitto_bat.obj", "Sphere.001");
    add_model_resource(rm, "data/models/hutunkeitto_hand.obj", "Cube.001");

    printf("Loaded %d menu assets into resource manager.\n", rm->count);
    return 0;
}

int resource_manager_load_all_game_assets(ResourceManager* rm)
{
    // Game screen and HUD textures
    add_texture_resource(rm, "data/textures/meter.png");

    // Ball texture (stadium ground, lines, plate, boards, and landscape are synthesized in src/stadium/).
    add_texture_resource(rm, "data/textures/pallo.png");

    // Core 3D models
    add_model_resource(rm, "data/models/plate.obj", "Cylinder");
    add_model_resource(rm, "data/models/plane.obj", "Plane");
    add_model_resource(rm, "data/models/pallo.obj", "Icosphere");

    printf("Loaded game assets. Total resources: %d\n", rm->count);
    return 0;
}

static Resource* find_resource(ResourceManager* rm, const char* path)
{
    for (int i = 0; i < rm->count; ++i) {
        if (strcmp(rm->resources[i].path, path) == 0) {
            return &rm->resources[i];
        }
    }
    return NULL;
}

static void add_texture_resource(ResourceManager* rm, const char* path)
{
    if (rm->count >= MAX_RESOURCES) {
        printf("Resource manager full!\n");
        return;
    }
    if (find_resource(rm, path) != NULL) {
        return;
    }

    int width = 0;
    int height = 0;
    int nr_channels = 0;
    if (!stbi_info(path, &width, &height, &nr_channels)) {
        printf("Couldn't inspect texture: %s\n", path);
        return;
    }

    // Request 3 (RGB) or 4 (RGBA) channels explicitly so 1/2-channel grayscale PNGs expand
    // cleanly instead of letting glTexImage2D over-read a narrower buffer.
    int req_channels = (nr_channels == 4 || nr_channels == 2) ? 4 : 3;
    stbi_set_flip_vertically_on_load(1);
    unsigned char* data = stbi_load(path, &width, &height, &nr_channels, req_channels);
    if (data == NULL) {
        printf("Couldn't load texture: %s\n", path);
        return;
    }

    RenderTextureFormat fmt = (req_channels == 4) ? RENDER_TEX_FORMAT_RGBA8 : RENDER_TEX_FORMAT_RGB8;
    RenderTextureParams params = {.generate_mipmaps = 1, .wrap = RENDER_TEX_WRAP_REPEAT};
    RenderTexture tex = render_create_texture(width, height, fmt, data, params);
    stbi_image_free(data);

    if (tex != RENDER_INVALID_TEXTURE) {
        Resource* res = &rm->resources[rm->count++];
        snprintf(res->path, sizeof(res->path), "%s", path);
        res->type = RESOURCE_TYPE_TEXTURE;
        res->handle.texture_id = tex;
    }
}

static void add_model_resource(ResourceManager* rm, const char* path, const char* object_name)
{
    if (rm->count >= MAX_RESOURCES) {
        printf("Resource manager full!\n");
        return;
    }
    if (find_resource(rm, path) != NULL) {
        return;
    }

    MeshObject mesh;
    if (load_obj(path, object_name, &mesh) != OBJ_NO_ERROR) {
        printf("\nError with load_obj for %s\n", path);
        return;
    }

    RenderMesh mesh_id = render_create_mesh(&mesh);
    clean_mesh(&mesh);

    if (mesh_id != RENDER_INVALID_MESH) {
        Resource* res = &rm->resources[rm->count++];
        snprintf(res->path, sizeof(res->path), "%s", path);
        res->type = RESOURCE_TYPE_MODEL;
        res->handle.mesh_id = mesh_id;
    }
}
