#include "player_renderer.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actions/throwing_system.h" // THROW_WINDUP_MAX_FRAMES (throw gather arc)
#include "actions_pure/pitching_physics.h" // the pitch windup's physical segments
#include "display.h"
#include "loadobj.h"
#include "mat4.h"
#include "render.h"
#include "rules_pure/player_utils.h"
#include "rules_state.h"
#include "world.h"

#define PLAYER_SCALE 0.24f
#define HALO_SEGMENTS 32

#define TEAM_TEXTURE_COUNT 8
#define WALK_FRAMES 16
#define RUN_FRAMES 20
#define THROW_RELEASE_FRAMES 21
#define BAT_SWING_FRAMES 34

typedef struct {
    RenderTexture team_regular[TEAM_TEXTURE_COUNT];
    RenderTexture team_joker[TEAM_TEXTURE_COUNT];

    RenderMesh shadow_mesh;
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

static RenderTexture select_player_texture(const Scoreboard* scoreboard, int side, int joker)
{
    int batting_team = get_batting_team_index(scoreboard);
    int actual_team = (side + batting_team) % 2;
    int team_idx = scoreboard->teams[actual_team].value - 1;
    if (team_idx < 0) {
        return RENDER_INVALID_TEXTURE;
    }
    int tex_slot = team_idx % TEAM_TEXTURE_COUNT;
    return (joker == 0) ? player_assets.team_regular[tex_slot] : player_assets.team_joker[tex_slot];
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

    char path[64];
    for (int i = 0; i < TEAM_TEXTURE_COUNT; i++) {
        snprintf(path, sizeof(path), "data/textures/team%d.png", i + 1);
        player_assets.team_regular[i] = resource_manager_get_texture(rm, path);
        snprintf(path, sizeof(path), "data/textures/team%d_joker.png", i + 1);
        player_assets.team_joker[i] = resource_manager_get_texture(rm, path);
    }

    player_assets.shadow_mesh = resource_manager_get_model(rm, "data/models/shadow.obj");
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

void draw_player_renderer(
    const MatchSession* match, const Scoreboard* scoreboard, const PlayerView* players, double alpha
)
{
    const int player_count = PLAYERS_IN_TEAM + JOKER_COUNT + PLAYERS_IN_TEAM;
    const PlayerInfo* player_info = match->players;
    const Mat4 player_scale = mat4_scale(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE);
    const Mat4 shadow_scale = mat4_scale(1.0f, 1.0f, 0.6f);

    // Pass 1: all lit player bodies (keeps lit shading and depth-write state steady).
    for (int i = 0; i < player_count; i++) {
        float x =
            (float)(alpha * player_info[i].body.location.x + (1.0 - alpha) * player_info[i].body.previous_location.x);
        float y = (float)player_info[i].body.location.y;
        float z =
            (float)(alpha * player_info[i].body.location.z + (1.0 - alpha) * player_info[i].body.previous_location.z);
        float angle =
            (float)(atan2(-player_info[i].body.orientation.z, player_info[i].body.orientation.x) * 180.0 / PI);

        Mat4 model = mat4_mul(mat4_mul(mat4_translate(x, y, z), player_scale), mat4_rotate_y(angle + 90.0f));
        RenderTexture tex = select_player_texture(scoreboard, player_info[i].side, player_info[i].batting.joker);
        RenderMesh mesh = select_player_mesh(match, &players->players[i]);
        render_draw_mesh(mesh, tex, model, RENDER_SHADING_LIT);
    }

    // Pass 2: all player shadows together (one shadow VBO bind and one blend toggle for all 21 players).
    render_set_depth_write(0);
    for (int i = 0; i < player_count; i++) {
        float x =
            (float)(alpha * player_info[i].body.location.x + (1.0 - alpha) * player_info[i].body.previous_location.x) -
            0.2f;
        float y = SHADOW_HEIGHT + 0.001f * (float)(i + 1);
        float z =
            (float)(alpha * player_info[i].body.location.z + (1.0 - alpha) * player_info[i].body.previous_location.z);
        Mat4 model = mat4_mul(mat4_translate(x, y, z), shadow_scale);
        render_draw_mesh(player_assets.shadow_mesh, RENDER_INVALID_TEXTURE, model, RENDER_SHADING_SHADOW);
    }

    // Subtle grounded active-fielder ring for human-controlled fielders only (AI gets no marker).
    // Tight near home plate so it never touches the pitching plate; gently scales up in the deep outfield.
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
    render_destroy_mesh(player_assets.halo_wash_mesh);
    render_destroy_mesh(player_assets.halo_glow_mesh);
    render_destroy_mesh(player_assets.halo_ring_mesh);
    memset(&player_assets, 0, sizeof(player_assets));
    return 0;
}
