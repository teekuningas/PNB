#include "stadium.h"

#include <stdlib.h>
#include <string.h>
#include "kit_atlas.h"
#include "loadobj.h"
#include "scene_light.h"
#include "stadium_mesh.h"

#define SAND_TEX_SIZE 512
#define GRASS_TEX_SIZE 512
#define CHALK_TEX_W 128
#define CHALK_TEX_H 4
#define PLATE_TEX_SIZE 128
#define PALETTE_TEX_SIZE 512
#define SCOREBOARD_TEX_W 256
#define SCOREBOARD_TEX_H 128
#define FLAG_TEX_W 128
#define FLAG_TEX_H 64

static RenderTexture upload_rgba_texture(const unsigned char* pixels, int w, int h, int mipmaps, RenderTextureWrap wrap)
{
    RenderTextureParams params = {.generate_mipmaps = mipmaps, .wrap = wrap};
    return render_create_texture(w, h, RENDER_TEX_FORMAT_RGBA8, pixels, params);
}

static RenderMesh build_and_upload_mesh(int (*builder)(MeshObject* out))
{
    MeshObject obj;
    if (builder(&obj) != 0) {
        return RENDER_INVALID_MESH;
    }
    RenderMesh handle = render_create_mesh(&obj);
    clean_mesh(&obj);
    return handle;
}

static int kit_color_eq(KitColor a, KitColor b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

static int scoreboard_data_eq(const StadiumScoreboardData* a, const StadiumScoreboardData* b)
{
    return a->runs[0] == b->runs[0] && a->runs[1] == b->runs[1] && a->lang == b->lang &&
           kit_color_eq(a->team_primary[0], b->team_primary[0]) && kit_color_eq(a->team_primary[1], b->team_primary[1]);
}

static void refresh_scoreboard_texture(Stadium* stadium, const StadiumScoreboardData* data)
{
    if (stadium->scoreboard_valid && scoreboard_data_eq(&stadium->last_scoreboard, data)) {
        return;
    }
    unsigned char* pixels = (unsigned char*)malloc((size_t)SCOREBOARD_TEX_W * (size_t)SCOREBOARD_TEX_H * 4u);
    if (!pixels) return;
    stadium_tex_draw_scoreboard(pixels, SCOREBOARD_TEX_W, SCOREBOARD_TEX_H, data);
    if (stadium->scoreboard_tex == RENDER_INVALID_TEXTURE) {
        stadium->scoreboard_tex =
            upload_rgba_texture(pixels, SCOREBOARD_TEX_W, SCOREBOARD_TEX_H, 1, RENDER_TEX_WRAP_CLAMP);
    } else {
        render_update_texture(
            stadium->scoreboard_tex, SCOREBOARD_TEX_W, SCOREBOARD_TEX_H, RENDER_TEX_FORMAT_RGBA8, pixels, 1
        );
    }
    free(pixels);
    stadium->last_scoreboard = *data;
    stadium->scoreboard_valid = 1;
}

int stadium_init(Stadium* stadium, const FieldPositions* field, ResourceManager* rm)
{
    if (stadium == NULL || field == NULL || rm == NULL) return -1;
    memset(stadium, 0, sizeof(*stadium));

    // Procedural surface and palette textures (all power-of-two for WebGL 1 mipmap & repeat safety).
    unsigned char* buf512 = (unsigned char*)malloc((size_t)SAND_TEX_SIZE * (size_t)SAND_TEX_SIZE * 4u);
    if (buf512 != NULL) {
        stadium_tex_generate_sand(buf512, SAND_TEX_SIZE);
        stadium->sand_tex = upload_rgba_texture(buf512, SAND_TEX_SIZE, SAND_TEX_SIZE, 1, RENDER_TEX_WRAP_REPEAT);

        stadium_tex_generate_grass(buf512, GRASS_TEX_SIZE);
        stadium->grass_tex = upload_rgba_texture(buf512, GRASS_TEX_SIZE, GRASS_TEX_SIZE, 1, RENDER_TEX_WRAP_REPEAT);

        stadium_tex_generate_palette(buf512, PALETTE_TEX_SIZE);
        stadium->palette_tex =
            upload_rgba_texture(buf512, PALETTE_TEX_SIZE, PALETTE_TEX_SIZE, 1, RENDER_TEX_WRAP_CLAMP);

        free(buf512);
    }

    unsigned char chalk_px[CHALK_TEX_W * CHALK_TEX_H * 4];
    stadium_tex_generate_chalk(chalk_px, CHALK_TEX_W, CHALK_TEX_H);
    stadium->chalk_tex = upload_rgba_texture(chalk_px, CHALK_TEX_W, CHALK_TEX_H, 1, RENDER_TEX_WRAP_CLAMP);

    unsigned char* plate_px = (unsigned char*)malloc((size_t)PLATE_TEX_SIZE * (size_t)PLATE_TEX_SIZE * 4u);
    if (plate_px != NULL) {
        stadium_tex_generate_plate(plate_px, PLATE_TEX_SIZE);
        stadium->plate_tex = upload_rgba_texture(plate_px, PLATE_TEX_SIZE, PLATE_TEX_SIZE, 1, RENDER_TEX_WRAP_CLAMP);
        free(plate_px);
    }

    unsigned char* flag_px = (unsigned char*)malloc((size_t)FLAG_TEX_W * (size_t)FLAG_TEX_H * 4u);
    if (flag_px != NULL) {
        stadium_tex_generate_finnish_flag(flag_px, FLAG_TEX_W, FLAG_TEX_H);
        stadium->flag_tex = upload_rgba_texture(flag_px, FLAG_TEX_W, FLAG_TEX_H, 1, RENDER_TEX_WRAP_CLAMP);
        free(flag_px);
    }

    // Build static stadium meshes.
    stadium->sand_mesh = build_and_upload_mesh(stadium_build_sand_mesh);
    stadium->grass_mesh = build_and_upload_mesh(stadium_build_grass_mesh);
    stadium->arch_mesh = build_and_upload_mesh(stadium_build_architecture_mesh);
    stadium->shadow_mesh = build_and_upload_mesh(stadium_build_shadow_casters_mesh);
    stadium->landscape_mesh = build_and_upload_mesh(stadium_build_landscape_mesh);
    stadium->scoreboard_face_mesh = build_and_upload_mesh(stadium_build_scoreboard_face_mesh);
    stadium->flag_mesh = build_and_upload_mesh(stadium_build_flag_mesh);
    stadium->trophy_mesh = build_and_upload_mesh(stadium_build_trophy_mesh);

    MeshObject lines_obj;
    if (stadium_build_field_lines_mesh(field, &lines_obj) == 0) {
        stadium->lines_mesh = render_create_mesh(&lines_obj);
        clean_mesh(&lines_obj);
    }

    stadium->plate_mesh = resource_manager_get_model(rm, "data/models/plate.obj");
    stadium->plate_transform = mat4_scale(PLATE_WIDTH / 2.0f, 0.5f, PLATE_WIDTH / 2.0f);

    // Build single static VBO for all ~240 GPU-animated spectators.
    StadiumSeat seats[STADIUM_MAX_SEATS];
    int seat_count = stadium_layout_generate_seats(seats, STADIUM_MAX_SEATS);
    RenderCrowdVertex* crowd_verts = NULL;
    int crowd_vert_count = 0;
    if (stadium_build_crowd_vertices(seats, seat_count, &crowd_verts, &crowd_vert_count) == 0 && crowd_verts != NULL) {
        stadium->crowd_mesh = render_create_crowd_mesh(crowd_verts, crowd_vert_count);
        free(crowd_verts);
    }

    stadium->initialized = 1;
    return 0;
}

void stadium_draw(Stadium* stadium, const StadiumDrawParams* params)
{
    if (stadium == NULL || !stadium->initialized || params == NULL) return;

    refresh_scoreboard_texture(stadium, &params->scoreboard);

    const Mat4 id = mat4_identity();

    // 1. Ground surfaces: crisp terracotta sand + mowed Nordic summer grass.
    render_draw_mesh(stadium->sand_mesh, stadium->sand_tex, id, RENDER_SHADING_LIT);
    render_draw_mesh(stadium->grass_mesh, stadium->grass_tex, id, RENDER_SHADING_LIT);

    // 2. Razor-sharp alpha-feathered 3D chalk field lines (under player shadows!).
    render_draw_mesh(stadium->lines_mesh, stadium->chalk_tex, id, RENDER_SHADING_LIT_DECAL);

    // 3. Pitching plate.
    render_draw_mesh(stadium->plate_mesh, stadium->plate_tex, stadium->plate_transform, RENDER_SHADING_LIT);

    // 4. Horseshoe grandstand, low outfield boards, scoreboard structure, flagpole, & Finnish countryside.
    render_draw_mesh(stadium->arch_mesh, stadium->palette_tex, id, RENDER_SHADING_LIT);
    render_draw_mesh(stadium->landscape_mesh, stadium->palette_tex, id, RENDER_SHADING_LIT);

    // 5. Live far-end scoreboard face & fluttering Finnish flag.
    render_draw_mesh(stadium->scoreboard_face_mesh, stadium->scoreboard_tex, id, RENDER_SHADING_LIT);
    render_draw_mesh(stadium->flag_mesh, stadium->flag_tex, id, RENDER_SHADING_LIT);

    // 6. Local ballpark planar shadows (boards, scoreboard, flagpole) projected along SceneLight.
    render_draw_mesh(stadium->shadow_mesh, RENDER_INVALID_TEXTURE, id, RENDER_SHADING_SHADOW);

    // 7. Single-draw-call GPU-animated crowd: it watches, claps the round of applause it is in, and claps the taputus.
    RenderCrowdParams cp;
    const CrowdApplause* applause = &params->mood.applause;
    cp.time_seconds = params->mood.clock_seconds;
    cp.liveliness = 1.0f - 0.55f * params->mood.hush;
    cp.taputus = params->mood.taputus * (1.0f - 0.85f * params->mood.hush);
    cp.taputus_side = params->mood.taputus_side;
    cp.applause_level = (float)applause->kind;
    cp.applause_envelope = crowd_applause_envelope(applause, 0.0f);
    cp.applause_side = applause->side;
    cp.applause_strength = applause->strength;
    cp.home_primary[0] = (float)params->scoreboard.team_primary[0].r / 255.0f;
    cp.home_primary[1] = (float)params->scoreboard.team_primary[0].g / 255.0f;
    cp.home_primary[2] = (float)params->scoreboard.team_primary[0].b / 255.0f;
    cp.home_accent[0] = (float)params->scoreboard.team_accent[0].r / 255.0f;
    cp.home_accent[1] = (float)params->scoreboard.team_accent[0].g / 255.0f;
    cp.home_accent[2] = (float)params->scoreboard.team_accent[0].b / 255.0f;
    cp.away_primary[0] = (float)params->scoreboard.team_primary[1].r / 255.0f;
    cp.away_primary[1] = (float)params->scoreboard.team_primary[1].g / 255.0f;
    cp.away_primary[2] = (float)params->scoreboard.team_primary[1].b / 255.0f;
    cp.away_accent[0] = (float)params->scoreboard.team_accent[1].r / 255.0f;
    cp.away_accent[1] = (float)params->scoreboard.team_accent[1].g / 255.0f;
    cp.away_accent[2] = (float)params->scoreboard.team_accent[1].b / 255.0f;
    render_draw_crowd(stadium->crowd_mesh, &cp);
}

StadiumScoreboardData stadium_scoreboard_for_matchup(
    const TeamData* teams, int num_teams, int team0_idx, int team1_idx, int runs0, int runs1, Language lang
)
{
    TeamKit k0 = (teams != NULL && team0_idx >= 0 && team0_idx < num_teams)
                     ? teams[team0_idx].kit
                     : kit_default_for_index((team0_idx >= 0) ? team0_idx : 0);
    TeamKit k1 = (teams != NULL && team1_idx >= 0 && team1_idx < num_teams)
                     ? teams[team1_idx].kit
                     : kit_default_for_index((team1_idx >= 0) ? team1_idx : 1);
    if (kit_colors_clash(&k0, &k1)) {
        k1 = kit_make_away_variant(&k1);
    }
    StadiumScoreboardData out;
    out.runs[0] = runs0;
    out.runs[1] = runs1;
    out.lang = lang;
    out.team_primary[0] = k0.jersey;
    out.team_accent[0] = (k0.pattern != KIT_PATTERN_SOLID) ? k0.jersey_stripe : k0.sleeves;
    out.team_primary[1] = k1.jersey;
    out.team_accent[1] = (k1.pattern != KIT_PATTERN_SOLID) ? k1.jersey_stripe : k1.sleeves;
    return out;
}

int stadium_draw_backdrop(Stadium* stadium, const StadiumBackdropParams* params, const RenderState* rs)
{
    if (stadium == NULL || !stadium->initialized || params == NULL || rs == NULL) return 0;

    render_clear_depth();
    begin_3d_render(rs);
    render_set_3d_camera(params->eye, params->target, (Vector3D){0.0f, 1.0f, 0.0f});
    const SceneLight light = scene_light_summer_evening();
    render_set_scene_light(&light);
    render_draw_sky_dome(params->sky_time);

    const StadiumDrawParams draw_params = {
        .scoreboard = params->scoreboard,
        .mood = params->mood,
    };
    stadium_draw(stadium, &draw_params);
    return 1;
}

static float trophy_clamp01(float v)
{
    return (v < 0.0f) ? 0.0f : (v > 1.0f) ? 1.0f : v;
}

void stadium_draw_trophy(const Stadium* stadium, float x, float z, float seconds)
{
    if (stadium == NULL || !stadium->initialized || seconds < 0.0f) return;

    // It grows a little past its size and settles back (an ease-out with overshoot) over its first 1.4 s, while
    // turning one whole turn that slows to rest as its shimmer fades.
    const float grow = trophy_clamp01(seconds / 1.4f) - 1.0f;
    const float overshoot = 1.0f + 2.7f * grow * grow * grow + 1.7f * grow * grow;
    const float settle = trophy_clamp01(seconds / STADIUM_TROPHY_ARRIVAL_SECONDS);
    const float turn = 1.0f - settle;
    const float yaw_degrees = 360.0f * turn * turn;

    // Built at a cup's true proportions and stood up larger than life, the way a crowd remembers it.
    const float size = 1.6f * overshoot;
    if (size <= 0.01f) return;
    const Mat4 at =
        mat4_mul(mat4_translate(x, 0.0f, z), mat4_mul(mat4_rotate_y(yaw_degrees), mat4_scale(size, size, size)));
    render_draw_mesh(stadium->trophy_mesh, stadium->palette_tex, at, RENDER_SHADING_LIT);
    render_draw_mesh(stadium->trophy_mesh, RENDER_INVALID_TEXTURE, at, RENDER_SHADING_SHADOW);

    const float shimmer = 0.5f * (1.0f - settle);
    if (shimmer > 0.0f) {
        const float glow = size * 1.14f;
        const Mat4 halo =
            mat4_mul(mat4_translate(x, -0.04f, z), mat4_mul(mat4_rotate_y(-yaw_degrees), mat4_scale(glow, glow, glow)));
        render_draw_mesh_color(stadium->trophy_mesh, halo, 1.0f, 0.88f, 0.42f, shimmer);
    }
}

void stadium_clean(Stadium* stadium)
{
    if (stadium == NULL) return;
    render_destroy_texture(stadium->sand_tex);
    render_destroy_texture(stadium->grass_tex);
    render_destroy_texture(stadium->chalk_tex);
    render_destroy_texture(stadium->plate_tex);
    render_destroy_texture(stadium->palette_tex);
    render_destroy_texture(stadium->scoreboard_tex);
    render_destroy_texture(stadium->flag_tex);
    render_destroy_mesh(stadium->sand_mesh);
    render_destroy_mesh(stadium->grass_mesh);
    render_destroy_mesh(stadium->lines_mesh);
    render_destroy_mesh(stadium->arch_mesh);
    render_destroy_mesh(stadium->shadow_mesh);
    render_destroy_mesh(stadium->landscape_mesh);
    render_destroy_mesh(stadium->scoreboard_face_mesh);
    render_destroy_mesh(stadium->flag_mesh);
    render_destroy_mesh(stadium->trophy_mesh);
    render_destroy_crowd_mesh(stadium->crowd_mesh);
    memset(stadium, 0, sizeof(*stadium));
}
