#include "ball_renderer.h"
#include "display.h"
#include "field.h"
#include "mat4.h"
#include "render.h"
#include "world.h"

#define BALL_SCALE BALL_SIZE
#define SHADOW_CONSTANT 0.2f

typedef struct {
    RenderTexture ball_texture;
    RenderMesh ball_mesh;
    RenderMesh shadow_mesh;
} BallRenderAssets;

static BallRenderAssets ball_assets;

int init_ball_renderer(ResourceManager* rm)
{
    ball_assets.ball_texture = resource_manager_get_texture(rm, "data/textures/pallo.png");
    ball_assets.ball_mesh = resource_manager_get_model(rm, "data/models/pallo.obj");
    ball_assets.shadow_mesh = resource_manager_get_model(rm, "data/models/shadow.obj");
    return 0;
}

void draw_ball_renderer(const BallInfo* ballInfo, double alpha)
{
    if (ballInfo->visible != 1) {
        return;
    }

    float x = (float)(alpha * ballInfo->location.x + (1.0 - alpha) * ballInfo->previous_location.x);
    float y = (float)(alpha * ballInfo->location.y + (1.0 - alpha) * ballInfo->previous_location.y);
    float z = (float)(alpha * ballInfo->location.z + (1.0 - alpha) * ballInfo->previous_location.z);
    Mat4 scale = mat4_scale(BALL_SCALE, BALL_SCALE, BALL_SCALE);

    Mat4 ball_model = mat4_mul(mat4_translate(x, y, z), scale);
    render_draw_mesh(ball_assets.ball_mesh, ball_assets.ball_texture, ball_model, RENDER_SHADING_LIT);

    Mat4 shadow_model = mat4_mul(mat4_translate(x - SHADOW_CONSTANT * y, SHADOW_HEIGHT, z), scale);
    render_set_depth_write(0);
    render_draw_mesh(ball_assets.shadow_mesh, RENDER_INVALID_TEXTURE, shadow_model, RENDER_SHADING_SHADOW);
    render_set_depth_write(1);
}

int clean_ball_renderer(void)
{
    ball_assets = (BallRenderAssets){0};
    return 0;
}
