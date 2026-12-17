#include "player_renderer.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actions/throwing_system.h" // THROW_WINDUP_MAX_FRAMES (throw gather arc)
#include "actions_pure/pitching_physics.h" // the pitch windup's physical segments
#include "display.h"
#include "kit_atlas.h"
#include "loadobj.h"
#include "mat4.h"
#include "render.h"
#include "rules_pure/player_utils.h"
#include "rules_state.h"
#include "world.h"

#define PLAYER_SCALE 0.24f
#define PALLOPOIKA_SCALE (PLAYER_SCALE * 0.72f)
#define PALLOPOIKA_FOOT_OFFSET_Y (6.05f * PALLOPOIKA_SCALE)
#define SIDELINE_REFEREE_X 9.40f
#define SIDELINE_REFEREE_Z -1.40f
// He stands just behind where his toss begins, so it leaves his raised hand.
#define PALLOPOIKA_X (BALL_INIT_LOCATION_X - 0.11f)
#define PALLOPOIKA_Z (BALL_INIT_LOCATION_Z + 0.07f)
#define HALO_SEGMENTS 32

#define WALK_FRAMES 16
#define RUN_FRAMES 20
#define THROW_RELEASE_FRAMES 21
#define BAT_SWING_FRAMES 34

typedef struct {
    RenderTexture match_regular[2];
    RenderTexture match_joker[2];
    RenderTexture referee_tex;
    int referee_cached;
    TeamKit cached_kit[2];
    int kits_cached;

    RenderMesh halo_wash_mesh;
    RenderMesh halo_glow_mesh;
    RenderMesh halo_ring_mesh;

    RenderMesh stand_no_ball;
    RenderMesh stand_with_ball;
    RenderMesh stand_bare;

    RenderMesh walk_no_ball[WALK_FRAMES];
    RenderMesh walk_with_ball[WALK_FRAMES];
    RenderMesh walk_bare[WALK_FRAMES];

    RenderMesh run_no_ball[RUN_FRAMES];
    RenderMesh run_with_ball[RUN_FRAMES];
    RenderMesh run_bare[RUN_FRAMES];

    RenderMesh pitch_down[PITCH_DOWN_MAX];
    RenderMesh pitch_up[PITCH_UP_MAX];
    RenderMesh throw_load[THROW_LOAD_FRAMES];
    RenderMesh throw_release[THROW_RELEASE_FRAMES];

    RenderMesh bat_swing[BAT_SWING_FRAMES];
    RenderMesh bat_bunt[BAT_SWING_FRAMES];
    RenderMesh bat_stop[BAT_SWING_FRAMES];
} PlayerRenderAssets;

static PlayerRenderAssets player_assets;

static int clamp_frame(int idx, int count)
{
    if (idx < 0) return 0;
    if (idx >= count) return count - 1;
    return idx;
}

static void resolve_sequence(ResourceManager* rm, const char* fmt, RenderMesh* out, int count)
{
    char path[128];
    for (int i = 0; i < count; i++) {
        snprintf(path, sizeof(path), fmt, i + 1);
        out[i] = resource_manager_get_model(rm, path);
    }
}

static TeamKit resolve_team_kit(const TeamData* teams, int num_teams, int team_idx, int fallback_slot)
{
    if (teams != NULL && team_idx >= 0 && team_idx < num_teams) {
        return teams[team_idx].kit;
    }
    return kit_default_for_index((team_idx >= 0) ? team_idx : fallback_slot);
}

static void destroy_cached_kit_textures(void)
{
    for (int i = 0; i < 2; i++) {
        render_destroy_texture(player_assets.match_regular[i]);
        render_destroy_texture(player_assets.match_joker[i]);
        player_assets.match_regular[i] = RENDER_INVALID_TEXTURE;
        player_assets.match_joker[i] = RENDER_INVALID_TEXTURE;
    }
    player_assets.kits_cached = 0;
}

static RenderTexture upload_synthesized_kit(const TeamKit* kit, int is_joker)
{
    const int size = KIT_ATLAS_DEFAULT_SIZE;
    const size_t row_bytes = (size_t)size * 4u;
    unsigned char* pixels = (unsigned char*)malloc((size_t)size * row_bytes);
    if (pixels == NULL) {
        return RENDER_INVALID_TEXTURE;
    }
    kit_synthesize_rgba(kit, is_joker, size, pixels);

    // Flip rows vertically so row 0 corresponds to OpenGL v=0 (bottom), matching stbi_set_flip_vertically_on_load(1).
    unsigned char* row_tmp = (unsigned char*)malloc(row_bytes);
    if (row_tmp != NULL) {
        for (int y = 0; y < size / 2; y++) {
            unsigned char* top = pixels + (size_t)y * row_bytes;
            unsigned char* bot = pixels + (size_t)(size - 1 - y) * row_bytes;
            memcpy(row_tmp, top, row_bytes);
            memcpy(top, bot, row_bytes);
            memcpy(bot, row_tmp, row_bytes);
        }
        free(row_tmp);
    }

    RenderTextureParams params = {.generate_mipmaps = 1, .wrap = RENDER_TEX_WRAP_CLAMP};
    RenderTexture tex = render_create_texture(size, size, RENDER_TEX_FORMAT_RGBA8, pixels, params);
    free(pixels);
    return tex;
}

RenderTexture player_renderer_get_team_texture(
    const TeamData* teams, int num_teams, int team0_idx, int team1_idx, int side, int is_joker
)
{
    TeamKit k0 = resolve_team_kit(teams, num_teams, team0_idx, 0);
    TeamKit k1 = resolve_team_kit(teams, num_teams, team1_idx, 1);
    if (kit_colors_clash(&k0, &k1)) {
        k1 = kit_make_away_variant(&k1);
    }

    if (!player_assets.kits_cached || memcmp(&player_assets.cached_kit[0], &k0, sizeof(TeamKit)) != 0 ||
        memcmp(&player_assets.cached_kit[1], &k1, sizeof(TeamKit)) != 0) {
        destroy_cached_kit_textures();
        player_assets.cached_kit[0] = k0;
        player_assets.cached_kit[1] = k1;
        player_assets.match_regular[0] = upload_synthesized_kit(&k0, 0);
        player_assets.match_joker[0] = upload_synthesized_kit(&k0, 1);
        player_assets.match_regular[1] = upload_synthesized_kit(&k1, 0);
        player_assets.match_joker[1] = upload_synthesized_kit(&k1, 1);
        player_assets.kits_cached = 1;
    }

    int slot = (side == 1) ? 1 : 0;
    return is_joker ? player_assets.match_joker[slot] : player_assets.match_regular[slot];
}

RenderTexture player_renderer_get_referee_texture(void)
{
    if (!player_assets.referee_cached) {
        const TeamKit ref_kit = {
            .jersey = {245, 245, 245},
            .jersey_stripe = {28, 30, 34},
            .sleeves = {28, 30, 34},
            .pants = {34, 38, 44},
            .pants_panel = {235, 235, 235},
            .helmet = {34, 38, 44},
            .collar = {245, 245, 245},
            .pattern = KIT_PATTERN_PINSTRIPE,
            .pants_pinstripe = 0,
        };
        player_assets.referee_tex = upload_synthesized_kit(&ref_kit, 0);
        player_assets.referee_cached = 1;
    }
    return player_assets.referee_tex;
}

static RenderTexture
select_player_texture(const Scoreboard* scoreboard, const TeamData* teams, int num_teams, int player_id, int is_joker)
{
    int actual_team = player_team(player_id);
    int team0_idx = scoreboard->teams[0].value - 1;
    int team1_idx = scoreboard->teams[1].value - 1;
    return player_renderer_get_team_texture(teams, num_teams, team0_idx, team1_idx, actual_team, is_joker != 0);
}

static RenderMesh build_ground_annulus_mesh(float r_in, float r_out)
{
    // Flat XZ annulus (or filled disc when r_in == 0), wound CCW from +Y so back-face culling keeps it visible.
    const unsigned int total_verts = HALO_SEGMENTS * 2u;
    const unsigned int total_faces = HALO_SEGMENTS * 2u;

    MeshObject mesh;
    memset(&mesh, 0, sizeof(mesh));
    mesh.position_count = total_verts;
    mesh.normal_count = 1u;
    mesh.tex_coord_count = 1u;
    mesh.face_count = total_faces;

    mesh.positions = (float*)calloc((size_t)total_verts * 3u, sizeof(float));
    mesh.normals = (float*)calloc(3u, sizeof(float));
    mesh.tex_coords = (float*)calloc(2u, sizeof(float));
    mesh.face_list = (int*)calloc((size_t)total_faces * 12u, sizeof(int));
    if (!mesh.positions || !mesh.normals || !mesh.tex_coords || !mesh.face_list) {
        clean_mesh(&mesh);
        return RENDER_INVALID_MESH;
    }

    mesh.normals[0] = 0.0f;
    mesh.normals[1] = 1.0f;
    mesh.normals[2] = 0.0f;

    for (unsigned int i = 0; i < HALO_SEGMENTS; i++) {
        float theta = (2.0f * (float)PI * (float)i) / (float)HALO_SEGMENTS;
        float c = cosf(theta);
        float s = sinf(theta);
        unsigned int vin = i * 2u;
        unsigned int vout = i * 2u + 1u;
        mesh.positions[vin * 3u + 0u] = r_in * c;
        mesh.positions[vin * 3u + 1u] = 0.0f;
        mesh.positions[vin * 3u + 2u] = r_in * s;
        mesh.positions[vout * 3u + 0u] = r_out * c;
        mesh.positions[vout * 3u + 1u] = 0.0f;
        mesh.positions[vout * 3u + 2u] = r_out * s;
    }

    unsigned int f = 0;
    for (unsigned int i = 0; i < HALO_SEGMENTS; i++) {
        unsigned int next = (i + 1u) % HALO_SEGMENTS;
        int in0 = (int)(i * 2u);
        int out0 = (int)(i * 2u + 1u);
        int in1 = (int)(next * 2u);
        int out1 = (int)(next * 2u + 1u);

        mesh.face_list[f * 12u + 0u] = in0;
        mesh.face_list[f * 12u + 4u] = in1;
        mesh.face_list[f * 12u + 8u] = out1;
        f++;

        mesh.face_list[f * 12u + 0u] = in0;
        mesh.face_list[f * 12u + 4u] = out1;
        mesh.face_list[f * 12u + 8u] = out0;
        f++;
    }

    RenderMesh handle = render_create_mesh(&mesh);
    clean_mesh(&mesh);
    return handle;
}

static void player_identity_color(TeamControlMode control, float out_rgba[4])
{
    if (control == CONTROL_PLAYER_2) {
        // Warm sunlit honey-gold: matches P2 HUD badge while harmonizing naturally with clay turf.
        out_rgba[0] = 0.96f;
        out_rgba[1] = 0.76f;
        out_rgba[2] = 0.28f;
        out_rgba[3] = 0.84f;
    } else {
        // Softened sunlit sky-cobalt: matches P1 HUD badge without clashing harshly against dirt.
        out_rgba[0] = 0.30f;
        out_rgba[1] = 0.66f;
        out_rgba[2] = 0.96f;
        out_rgba[3] = 0.84f;
    }
}

static RenderMesh select_player_mesh(const MatchSession* match, const PlayerAnimation* animation)
{
    int anim_index = (animation->ticks_per_frame > 0) ? (animation->frame_tick / animation->ticks_per_frame) : 0;
    switch (animation->model) {
    case PLAYER_ANIM_STAND_NO_BALL:
        return player_assets.stand_no_ball;
    case PLAYER_ANIM_STAND_WITH_BALL:
        return player_assets.stand_with_ball;
    case PLAYER_ANIM_WALK_NO_BALL:
        return player_assets.walk_no_ball[clamp_frame(anim_index, WALK_FRAMES)];
    case PLAYER_ANIM_WALK_WITH_BALL:
        return player_assets.walk_with_ball[clamp_frame(anim_index, WALK_FRAMES)];
    case PLAYER_ANIM_RUN_NO_BALL:
        return player_assets.run_no_ball[clamp_frame(anim_index, RUN_FRAMES)];
    case PLAYER_ANIM_RUN_WITH_BALL:
        return player_assets.run_with_ball[clamp_frame(anim_index, RUN_FRAMES)];
    case PLAYER_ANIM_PITCH_WINDUP: {
        // Windup arc driven by the engine windup clock (timing dictates animation, never the reverse), in
        // three segments matching pitch_windup_total_frames: crouch down, power-scaled hold, then rise up.
        const CatchingAction* action = &match->catching_action;
        if (action->kind != CATCHING_ACTION_PITCHING) {
            return player_assets.stand_with_ball;
        }
        int timer = action->timer;
        int crouch = pitch_windup_crouch_frames(action->as.pitch.power);
        if (timer < PITCH_WINDUP_DOWN_FRAMES) {
            int f = clamp_frame(timer * PITCH_DOWN_MAX / PITCH_WINDUP_DOWN_FRAMES, PITCH_DOWN_MAX);
            return player_assets.pitch_down[f];
        }
        if (timer < crouch) {
            return player_assets.pitch_down[PITCH_DOWN_MAX - 1];
        }
        int up = clamp_frame((timer - crouch) * PITCH_UP_MAX / PITCH_WINDUP_UP_FRAMES, PITCH_UP_MAX);
        return player_assets.pitch_up[up];
    }
    case PLAYER_ANIM_PITCH_THROW:
        return player_assets.pitch_up[clamp_frame(anim_index, PITCH_UP_MAX)];
    case PLAYER_ANIM_THROW_WINDUP: {
        // Gather arc driven by the engine windup clock so both AI and human share one arc.
        const CatchingAction* action = &match->catching_action;
        if (action->kind != CATCHING_ACTION_THROWING) {
            return player_assets.stand_with_ball;
        }
        int f = clamp_frame(action->timer * THROW_LOAD_FRAMES / THROW_WINDUP_MAX_FRAMES, THROW_LOAD_FRAMES);
        return player_assets.throw_load[f];
    }
    case PLAYER_ANIM_THROW_RELEASE:
        return player_assets.throw_release[clamp_frame(anim_index, THROW_RELEASE_FRAMES)];
    case PLAYER_ANIM_STAND_BARE:
        return player_assets.stand_bare;
    case PLAYER_ANIM_WALK_BARE:
        return player_assets.walk_bare[clamp_frame(anim_index, WALK_FRAMES)];
    case PLAYER_ANIM_RUN_BARE:
        return player_assets.run_bare[clamp_frame(anim_index, RUN_FRAMES)];
    case PLAYER_ANIM_BATTER_READY:
        return player_assets.bat_swing[0];
    case PLAYER_ANIM_BAT_SWING_1:
        return player_assets.bat_swing[clamp_frame(anim_index, BAT_SWING_FRAMES)];
    case PLAYER_ANIM_BAT_SWING_2:
        return player_assets.bat_bunt[clamp_frame(anim_index, BAT_SWING_FRAMES)];
    case PLAYER_ANIM_BAT_SWING_3:
        return player_assets.bat_stop[clamp_frame(anim_index, BAT_SWING_FRAMES)];
    default:
        return RENDER_INVALID_MESH;
    }
}

int init_player_renderer(ResourceManager* rm)
{
    memset(&player_assets, 0, sizeof(player_assets));

    player_assets.halo_wash_mesh = build_ground_annulus_mesh(0.0f, 0.55f);
    player_assets.halo_glow_mesh = build_ground_annulus_mesh(0.48f, 0.76f);
    player_assets.halo_ring_mesh = build_ground_annulus_mesh(0.55f, 0.64f);

    player_assets.stand_no_ball = resource_manager_get_model(rm, "data/models/player_glove_without_ball_standing.obj");
    player_assets.stand_with_ball = resource_manager_get_model(rm, "data/models/player_glove_with_ball_standing.obj");
    player_assets.stand_bare = resource_manager_get_model(rm, "data/models/player_bare_hands_standing.obj");

    resolve_sequence(
        rm, "data/models/player_glove_without_ball_walking/player_glove_without_ball_walking_%06d.obj",
        player_assets.walk_no_ball, WALK_FRAMES
    );
    resolve_sequence(
        rm, "data/models/player_glove_with_ball_walking/player_glove_with_ball_walking_%06d.obj",
        player_assets.walk_with_ball, WALK_FRAMES
    );
    resolve_sequence(
        rm, "data/models/player_bare_hands_walking/player_bare_hands_walking_%06d.obj", player_assets.walk_bare,
        WALK_FRAMES
    );
    resolve_sequence(
        rm, "data/models/player_glove_without_ball_running/player_glove_without_ball_running_%06d.obj",
        player_assets.run_no_ball, RUN_FRAMES
    );
    resolve_sequence(
        rm, "data/models/player_glove_with_ball_running/player_glove_with_ball_running_%06d.obj",
        player_assets.run_with_ball, RUN_FRAMES
    );
    resolve_sequence(
        rm, "data/models/player_bare_hands_running/player_bare_hands_running_%06d.obj", player_assets.run_bare,
        RUN_FRAMES
    );
    resolve_sequence(rm, "data/models/pitch/pitch_down_%06d.obj", player_assets.pitch_down, PITCH_DOWN_MAX);
    resolve_sequence(rm, "data/models/pitch/pitch_up_%06d.obj", player_assets.pitch_up, PITCH_UP_MAX);
    resolve_sequence(rm, "data/models/throw/throw_load_%06d.obj", player_assets.throw_load, THROW_LOAD_FRAMES);
    resolve_sequence(rm, "data/models/throw/throw_release_%06d.obj", player_assets.throw_release, THROW_RELEASE_FRAMES);
    resolve_sequence(rm, "data/models/batting/swing_%06d.obj", player_assets.bat_swing, BAT_SWING_FRAMES);
    resolve_sequence(rm, "data/models/batting/bunt_%06d.obj", player_assets.bat_bunt, BAT_SWING_FRAMES);
    resolve_sequence(rm, "data/models/batting/batting_stop_%06d.obj", player_assets.bat_stop, BAT_SWING_FRAMES);

    return 0;
}

void player_renderer_draw_standing(RenderTexture tex, float x, float z, float face_x, float face_z)
{
    const float angle = (float)(atan2(-(double)face_z, (double)face_x) * 180.0 / PI);
    const Mat4 model = mat4_mul(
        mat4_mul(mat4_translate(x, BALL_HEIGHT_WITH_PLAYER, z), mat4_scale(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE)),
        mat4_rotate_y(angle + 90.0f)
    );
    render_draw_mesh(player_assets.stand_bare, tex, model, RENDER_SHADING_LIT);
    render_draw_mesh(player_assets.stand_bare, RENDER_INVALID_TEXTURE, model, RENDER_SHADING_SHADOW);
}

void draw_player_renderer(
    const MatchSession* match, const Scoreboard* scoreboard, const TeamData* teams, int num_teams,
    const PlayerView* players, Vector3D referee_watches, double alpha
)
{
    const int player_count = TOTAL_PLAYERS;
    const PlayerInfo* player_info = match->players;
    const Mat4 player_scale = mat4_scale(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE);
    Mat4 models[TOTAL_PLAYERS];
    RenderMesh meshes[TOTAL_PLAYERS];

    // Pass 1: all lit player bodies (keeps lit shading and depth-write state steady).
    for (int i = 0; i < player_count; i++) {
        float x =
            (float)(alpha * player_info[i].body.location.x + (1.0 - alpha) * player_info[i].body.previous_location.x);
        float y = (float)player_info[i].body.location.y;
        float z =
            (float)(alpha * player_info[i].body.location.z + (1.0 - alpha) * player_info[i].body.previous_location.z);
        float angle =
            (float)(atan2(-player_info[i].body.orientation.z, player_info[i].body.orientation.x) * 180.0 / PI);

        models[i] = mat4_mul(mat4_mul(mat4_translate(x, y, z), player_scale), mat4_rotate_y(angle + 90.0f));
        meshes[i] = select_player_mesh(match, &players->players[i]);
        RenderTexture tex =
            select_player_texture(scoreboard, teams, num_teams, i, player_info[i].batting.joker != JOKER_REGULAR);
        render_draw_mesh(meshes[i], tex, models[i], RENDER_SHADING_LIT);
    }

    // Client-only junior pallopoika (miniature home-club player) beside home, tossing fresh balls to the lukkari.
    const float pp_angle = (float)(atan2(-(0.0f - PALLOPOIKA_Z), (1.5f - PALLOPOIKA_X)) * 180.0 / PI);
    const Mat4 pp_model = mat4_mul(
        mat4_mul(
            mat4_translate(PALLOPOIKA_X, PALLOPOIKA_FOOT_OFFSET_Y, PALLOPOIKA_Z),
            mat4_scale(PALLOPOIKA_SCALE, PALLOPOIKA_SCALE, PALLOPOIKA_SCALE)
        ),
        mat4_rotate_y(pp_angle + 90.0f)
    );
    const RenderMesh pp_mesh = select_player_mesh(match, &players->pallopoika);
    const RenderTexture pp_tex = player_renderer_get_team_texture(
        teams, num_teams, scoreboard->teams[0].value - 1, scoreboard->teams[1].value - 1, 0, 0
    );
    render_draw_mesh(pp_mesh, pp_tex, pp_model, RENDER_SHADING_LIT);

    // Pass 2: planar shadows of the real body meshes projected along the active SceneLight sun.
    for (int i = 0; i < player_count; i++) {
        render_draw_mesh(meshes[i], RENDER_INVALID_TEXTURE, models[i], RENDER_SHADING_SHADOW);
    }
    render_draw_mesh(pp_mesh, RENDER_INVALID_TEXTURE, pp_model, RENDER_SHADING_SHADOW);

    // Client-only sideline pelituomari (chief referee) outside kaari and the right foul line, watching the play.
    player_renderer_draw_standing(
        player_renderer_get_referee_texture(), SIDELINE_REFEREE_X, SIDELINE_REFEREE_Z,
        referee_watches.x - SIDELINE_REFEREE_X, referee_watches.z - SIDELINE_REFEREE_Z
    );

    // Subtle grounded active-fielder ring for human-controlled fielders only (AI gets no marker).
    // Tight near home plate so it never touches the pitching plate; gently scales up in the deep outfield.
    render_set_depth_write(0);
    int controlled = match->catching.controlled_fielder;
    int catching_team = (get_batting_team_index(scoreboard) + 1) % 2;
    TeamControlMode catching_ctrl = scoreboard->teams[catching_team].control;
    if (!team_is_ai(catching_ctrl) && controlled >= 0 && controlled < player_count) {
        float x = (float)(alpha * player_info[controlled].body.location.x +
                          (1.0 - alpha) * player_info[controlled].body.previous_location.x);
        float z = (float)(alpha * player_info[controlled].body.location.z +
                          (1.0 - alpha) * player_info[controlled].body.previous_location.z);
        float depth_t = (-z - 15.0f) / 65.0f;
        if (depth_t < 0.0f) depth_t = 0.0f;
        if (depth_t > 1.0f) depth_t = 1.0f;
        float s = 1.0f + depth_t * 0.65f;
        float ring_alpha = 0.80f + depth_t * 0.14f;
        Mat4 scale_m = mat4_scale(s, 1.0f, s);
        Mat4 wash_model = mat4_mul(mat4_translate(x, SHADOW_HEIGHT + 0.026f, z), scale_m);
        Mat4 glow_model = mat4_mul(mat4_translate(x, SHADOW_HEIGHT + 0.032f, z), scale_m);
        Mat4 ring_model = mat4_mul(mat4_translate(x, SHADOW_HEIGHT + 0.040f, z), scale_m);
        float color[4];
        player_identity_color(catching_ctrl, color);
        render_draw_mesh_color(player_assets.halo_wash_mesh, wash_model, color[0], color[1], color[2], 0.10f);
        render_draw_mesh_color(player_assets.halo_glow_mesh, glow_model, color[0], color[1], color[2], 0.19f);
        render_draw_mesh_color(player_assets.halo_ring_mesh, ring_model, color[0], color[1], color[2], ring_alpha);
    }
    render_set_depth_write(1);
}

int clean_player_renderer(void)
{
    destroy_cached_kit_textures();
    if (player_assets.referee_cached) {
        render_destroy_texture(player_assets.referee_tex);
    }
    render_destroy_mesh(player_assets.halo_wash_mesh);
    render_destroy_mesh(player_assets.halo_glow_mesh);
    render_destroy_mesh(player_assets.halo_ring_mesh);
    memset(&player_assets, 0, sizeof(player_assets));
    return 0;
}
