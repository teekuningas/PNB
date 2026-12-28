#include "ball_renderer.h"
#include <math.h>
#include "field.h"
#include "ball_view.h"
#include "mat4.h"
#include "render.h"
#include "world.h"

typedef struct {
    RenderTexture ball_texture;
    RenderMesh ball_mesh;
} BallRenderAssets;

static BallRenderAssets ball_assets;

int init_ball_renderer(ResourceManager* rm)
{
    ball_assets.ball_texture = resource_manager_get_texture(rm, "data/textures/pallo.png");
    ball_assets.ball_mesh = resource_manager_get_model(rm, "data/models/pallo.obj");
    return 0;
}

void draw_ball_renderer(const BallInfo* ball, double alpha, Vector3D eye)
{
    if (ball->visible != 1) return;

    const float x = (float)(alpha * ball->location.x + (1.0 - alpha) * ball->previous_location.x);
    float y = (float)(alpha * ball->location.y + (1.0 - alpha) * ball->previous_location.y);
    const float z = (float)(alpha * ball->location.z + (1.0 - alpha) * ball->previous_location.z);
    const float dx = x - eye.x;
    const float dy = y - eye.y;
    const float dz = z - eye.z;
    const float radius = ball_view_drawn_radius(sqrtf(dx * dx + dy * dy + dz * dz));
    // drawn larger than it is, a ball on the ground still rests on it
    if (y < radius) y = radius;

    const Mat4 ball_model = mat4_mul(mat4_translate(x, y, z), mat4_scale(radius, radius, radius));
    render_draw_mesh(ball_assets.ball_mesh, ball_assets.ball_texture, ball_model, RENDER_SHADING_LIT);
    render_draw_mesh(ball_assets.ball_mesh, RENDER_INVALID_TEXTURE, ball_model, RENDER_SHADING_SHADOW);
}

int clean_ball_renderer(void)
{
    ball_assets = (BallRenderAssets){0};
    return 0;
}
