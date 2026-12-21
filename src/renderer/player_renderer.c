#include "player_renderer.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "body_pose.h"
#include "display.h"
#include "field.h"
#include "field_layout.h"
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

// One body on the screen: a moving mesh for each piece it may wear, moved to its pose each frame it is drawn.
typedef struct {
    RenderMesh pieces[BODY_PIECE_COUNT];
} DrawnBody;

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

    const BodyData* bodies; // the app's, lent at init; NULL before it
    DrawnBody players[TOTAL_PLAYERS];
    DrawnBody pallopoika;
    DrawnBody referee;
    DrawnBody standing_bare;
    DrawnBody standing_glove;
} PlayerRenderAssets;

static PlayerRenderAssets player_assets;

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
    TeamKit kits[2];
    kit_resolve_matchup(teams, num_teams, team0_idx, team1_idx, kits);

    if (!player_assets.kits_cached || memcmp(player_assets.cached_kit, kits, sizeof(kits)) != 0) {
        destroy_cached_kit_textures();
        for (int i = 0; i < 2; i++) {
            player_assets.cached_kit[i] = kits[i];
            player_assets.match_regular[i] = upload_synthesized_kit(&kits[i], 0);
            player_assets.match_joker[i] = upload_synthesized_kit(&kits[i], 1);
        }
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

// The skinned points and normals of the piece being moved, and its corners laid out for the screen.
static Vector3D skinned_points[1024];
static Vector3D skinned_normals[1024];
static float corner_points[4096 * 3];
static float corner_normals[4096 * 3];

static RenderMesh moving_mesh_of(const BodyPiece* piece)
{
    static float uvs[4096 * 2];
    if (piece->corner_count > 4096) return RENDER_INVALID_MESH;
    for (int i = 0; i < piece->corner_count; i++) {
        uvs[i * 2 + 0] = piece->corners[i].uv[0];
        uvs[i * 2 + 1] = piece->corners[i].uv[1];
    }
    return render_create_moving_mesh(piece->corner_count, uvs, piece->triangle_count, piece->triangles);
}

static void create_drawn_body(DrawnBody* body)
{
    for (int i = 0; i < BODY_PIECE_COUNT; i++)
        body->pieces[i] = moving_mesh_of(&player_assets.bodies->pieces[i]);
}

static void destroy_drawn_body(DrawnBody* body)
{
    for (int i = 0; i < BODY_PIECE_COUNT; i++)
        render_destroy_mesh(body->pieces[i]);
}

// The piece a dress adds to the body, or the body itself again for bare hands.
static BodyPieceId piece_of_dress(BodyDress dress)
{
    return (dress == BODY_DRESS_GLOVE) ? BODY_PIECE_GLOVE
                                       : ((dress == BODY_DRESS_BAT) ? BODY_PIECE_BAT : BODY_PIECE_BODY);
}

static void move_piece(RenderMesh mesh, BodyPieceId id, const Mat4 deform[BODY_MAX_BONES])
{
    const BodyPiece* piece = &player_assets.bodies->pieces[id];
    if (piece->point_count > 1024 || piece->corner_count > 4096) return;
    body_skin(&player_assets.bodies->rig, deform, piece, skinned_points, skinned_normals);
    for (int c = 0; c < piece->corner_count; c++) {
        const Vector3D p = skinned_points[piece->corners[c].point];
        const Vector3D n = skinned_normals[piece->corners[c].point];
        corner_points[c * 3 + 0] = p.x;
        corner_points[c * 3 + 1] = p.y;
        corner_points[c * 3 + 2] = p.z;
        corner_normals[c * 3 + 0] = n.x;
        corner_normals[c * 3 + 1] = n.y;
        corner_normals[c * 3 + 2] = n.z;
    }
    render_move_mesh(mesh, corner_points, corner_normals);
}

// Move a body and the piece its dress adds to a pose.
static void move_body(const DrawnBody* body, const BodyPose* pose, BodyDress dress)
{
    Mat4 deform[BODY_MAX_BONES];
    body_pose_deform(&player_assets.bodies->rig, pose, deform);
    move_piece(body->pieces[BODY_PIECE_BODY], BODY_PIECE_BODY, deform);
    const BodyPieceId piece = piece_of_dress(dress);
    if (piece != BODY_PIECE_BODY) move_piece(body->pieces[piece], piece, deform);
}

static void draw_body(const DrawnBody* body, BodyDress dress, RenderTexture tex, Mat4 model, RenderShadingMode shading)
{
    const RenderTexture texture = (shading == RENDER_SHADING_SHADOW) ? RENDER_INVALID_TEXTURE : tex;
    render_draw_mesh(body->pieces[BODY_PIECE_BODY], texture, model, shading);
    const BodyPieceId piece = piece_of_dress(dress);
    if (piece != BODY_PIECE_BODY) render_draw_mesh(body->pieces[piece], texture, model, shading);
}

void init_player_renderer(const BodyData* bodies)
{
    if (player_assets.bodies != NULL) return;
    memset(&player_assets, 0, sizeof(player_assets));

    player_assets.halo_wash_mesh = build_ground_annulus_mesh(0.0f, 0.55f);
    player_assets.halo_glow_mesh = build_ground_annulus_mesh(0.48f, 0.76f);
    player_assets.halo_ring_mesh = build_ground_annulus_mesh(0.55f, 0.64f);

    player_assets.bodies = bodies;
    for (int i = 0; i < TOTAL_PLAYERS; i++)
        create_drawn_body(&player_assets.players[i]);
    create_drawn_body(&player_assets.pallopoika);
    create_drawn_body(&player_assets.referee);
    create_drawn_body(&player_assets.standing_bare);
    create_drawn_body(&player_assets.standing_glove);
    BodyPose standing;
    body_clip_sample(
        &player_assets.bodies->clips[BODY_CLIP_STAND_BARE], player_assets.bodies->rig.bone_count, 0.0f, &standing
    );
    move_body(&player_assets.standing_bare, &standing, BODY_DRESS_BARE);
    body_clip_sample(
        &player_assets.bodies->clips[BODY_CLIP_STAND_GLOVE], player_assets.bodies->rig.bone_count, 0.0f, &standing
    );
    move_body(&player_assets.standing_glove, &standing, BODY_DRESS_GLOVE);
}

// Where a figure outside the match stands, facing along (face_x, face_z).
static Mat4 figure_model(float x, float z, float face_x, float face_z)
{
    const float angle = (float)(atan2(-(double)face_z, (double)face_x) * 180.0 / PI);
    return mat4_mul(
        mat4_mul(mat4_translate(x, BALL_HEIGHT_WITH_PLAYER, z), mat4_scale(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE)),
        mat4_rotate_y(angle + 90.0f)
    );
}

static void draw_standing_model(RenderTexture tex, BodyDress dress, Mat4 model)
{
    const DrawnBody* standing =
        (dress == BODY_DRESS_GLOVE) ? &player_assets.standing_glove : &player_assets.standing_bare;
    draw_body(standing, dress, tex, model, RENDER_SHADING_LIT);
    draw_body(standing, dress, tex, model, RENDER_SHADING_SHADOW);
}

void player_renderer_draw_standing(RenderTexture tex, BodyDress dress, float x, float z, float face_x, float face_z)
{
    if (player_assets.bodies == NULL) return;
    draw_standing_model(tex, dress, figure_model(x, z, face_x, face_z));
}

static Mat4 dugout_model(int side, int slot)
{
    const Vector3D offset = field_dugout_offset(slot);
    const float x = ((side == 0) ? -ARENA_BENCH_X : ARENA_BENCH_X) + offset.x;
    const float z = ARENA_BENCH_Z + offset.z;
    return figure_model(x, z, BALL_INIT_LOCATION_X - x, BALL_INIT_LOCATION_Z - z);
}

void player_renderer_draw_in_dugout(RenderTexture tex, BodyDress dress, int side, int slot)
{
    if (player_assets.bodies == NULL) return;
    draw_standing_model(tex, dress, dugout_model(side, slot));
}

void player_renderer_draw_celebrating(
    RenderTexture tex, BodyDress dress, int who, int celebration_ticks, float x, float z, float face_x, float face_z
)
{
    if (player_assets.bodies == NULL || who < 0 || who >= TOTAL_PLAYERS) return;
    const BodyMoment moment = body_celebration_moment(player_assets.bodies, celebration_ticks, who);
    BodyPose pose;
    body_clip_sample(
        &player_assets.bodies->clips[moment.clip], player_assets.bodies->rig.bone_count, moment.frame, &pose
    );
    // Outside a match the players' own bodies stand idle, so a figure borrows the one of its number.
    const DrawnBody* body = &player_assets.players[who];
    move_body(body, &pose, dress);
    const Mat4 model = figure_model(x, z, face_x, face_z);
    draw_body(body, dress, tex, model, RENDER_SHADING_LIT);
    draw_body(body, dress, tex, model, RENDER_SHADING_SHADOW);
}

// Pose a body for this frame and move its meshes there, dressed in what it carries now.
static BodyDress pose_body(const DrawnBody* body, const BodyMotion* motion, double alpha)
{
    BodyPose pose;
    body_motion_pose_at(motion, player_assets.bodies, alpha, &pose);
    const BodyDress dress = motion->now.dress;
    move_body(body, &pose, dress);
    return dress;
}

// The pelituomari is a client figure, not a match player. He walks to his usual sideline spot on the entrance clock.
static void draw_referee(const ReturnPlayState* rp, Vector3D watches, double alpha)
{
    const RenderTexture tex = player_renderer_get_referee_texture();
    if (rp->kind == RETURN_ENTRANCE && rp->entrance == ENTRANCE_TOSS) {
        const FieldFigure toss = field_toss_referee();
        const float dx = SIDELINE_REFEREE_X - toss.position.x;
        const float dz = SIDELINE_REFEREE_Z - toss.position.z;
        const float duration = hypotf(dx, dz) / WALK_SPEED;
        const float ticks = (float)(rp->phase_ticks - rp->hold_ticks) + (float)alpha;
        if (!rp->walking || ticks <= 0.0f) {
            player_renderer_draw_standing(
                tex, BODY_DRESS_BARE, toss.position.x, toss.position.z, toss.facing.x, toss.facing.z
            );
            return;
        }
        if (ticks < duration) {
            const BodyData* data = player_assets.bodies;
            BodyPose stride;
            body_clip_sample(
                &data->clips[BODY_CLIP_WALK_BARE], data->rig.bone_count, ticks / PLAYER_WALK_TICKS_PER_FRAME, &stride
            );
            const float edge = fminf(ticks, duration - ticks);
            if (edge < BODY_FADE_TICKS) {
                BodyPose standing;
                body_clip_sample(&data->clips[BODY_CLIP_STAND_BARE], data->rig.bone_count, 0.0f, &standing);
                body_pose_blend(&standing, &stride, data->rig.bone_count, edge / BODY_FADE_TICKS, &stride);
            }
            move_body(&player_assets.referee, &stride, BODY_DRESS_BARE);
            const float u = ticks / duration;
            const Mat4 model = figure_model(toss.position.x + u * dx, toss.position.z + u * dz, dx, dz);
            draw_body(&player_assets.referee, BODY_DRESS_BARE, tex, model, RENDER_SHADING_LIT);
            draw_body(&player_assets.referee, BODY_DRESS_BARE, tex, model, RENDER_SHADING_SHADOW);
            return;
        }
    }
    player_renderer_draw_standing(
        tex, BODY_DRESS_BARE, SIDELINE_REFEREE_X, SIDELINE_REFEREE_Z, watches.x - SIDELINE_REFEREE_X,
        watches.z - SIDELINE_REFEREE_Z
    );
}

void draw_player_renderer(
    const MatchSession* match, const Scoreboard* scoreboard, const TeamData* teams, int num_teams,
    const BodyView* bodies, Vector3D referee_watches, double alpha, bool settled_dugouts, float halo_size
)
{
    if (player_assets.bodies == NULL) return;
    const int player_count = TOTAL_PLAYERS;
    const PlayerInfo* player_info = match->players;
    const Mat4 player_scale = mat4_scale(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE);
    Mat4 models[TOTAL_PLAYERS];
    BodyDress dresses[TOTAL_PLAYERS];
    RenderTexture textures[TOTAL_PLAYERS];

    // Pass 1: every body posed, moved and lit (keeps lit shading and depth-write state steady).
    for (int i = 0; i < player_count; i++) {
        textures[i] =
            select_player_texture(scoreboard, teams, num_teams, i, player_info[i].batting.joker != JOKER_REGULAR);
        if (settled_dugouts) {
            models[i] = dugout_model(player_team(i), player_slot(i));
            dresses[i] = BODY_DRESS_BARE;
            draw_body(&player_assets.standing_bare, dresses[i], textures[i], models[i], RENDER_SHADING_LIT);
            continue;
        }
        float x =
            (float)(alpha * player_info[i].body.location.x + (1.0 - alpha) * player_info[i].body.previous_location.x);
        float y = (float)player_info[i].body.location.y;
        float z =
            (float)(alpha * player_info[i].body.location.z + (1.0 - alpha) * player_info[i].body.previous_location.z);
        float angle =
            (float)(atan2(-player_info[i].body.orientation.z, player_info[i].body.orientation.x) * 180.0 / PI);

        models[i] = mat4_mul(mat4_mul(mat4_translate(x, y, z), player_scale), mat4_rotate_y(angle + 90.0f));
        dresses[i] = pose_body(&player_assets.players[i], &bodies->players[i], alpha);
        draw_body(&player_assets.players[i], dresses[i], textures[i], models[i], RENDER_SHADING_LIT);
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
    const BodyDress pp_dress = pose_body(&player_assets.pallopoika, &bodies->pallopoika, alpha);
    const RenderTexture pp_tex = player_renderer_get_team_texture(
        teams, num_teams, scoreboard->teams[0].value - 1, scoreboard->teams[1].value - 1, 0, 0
    );
    draw_body(&player_assets.pallopoika, pp_dress, pp_tex, pp_model, RENDER_SHADING_LIT);

    // Pass 2: planar shadows of the very bodies just drawn, projected along the active SceneLight sun.
    for (int i = 0; i < player_count; i++) {
        const DrawnBody* body = settled_dugouts ? &player_assets.standing_bare : &player_assets.players[i];
        draw_body(body, dresses[i], RENDER_INVALID_TEXTURE, models[i], RENDER_SHADING_SHADOW);
    }
    draw_body(&player_assets.pallopoika, pp_dress, RENDER_INVALID_TEXTURE, pp_model, RENDER_SHADING_SHADOW);

    draw_referee(&match->return_play, referee_watches, alpha);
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
        const float off_plate = z < 0.0f ? (z > -20.0f ? z / -20.0f : 1.0f) : 0.0f; // it grows only as he leaves home
        float s = (1.0f + depth_t * 0.65f) * (1.0f + (halo_size - 1.0f) * off_plate);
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

void clean_player_renderer(void)
{
    destroy_cached_kit_textures();
    if (player_assets.referee_cached) {
        render_destroy_texture(player_assets.referee_tex);
    }
    render_destroy_mesh(player_assets.halo_wash_mesh);
    render_destroy_mesh(player_assets.halo_glow_mesh);
    render_destroy_mesh(player_assets.halo_ring_mesh);
    if (player_assets.bodies != NULL) {
        for (int i = 0; i < TOTAL_PLAYERS; i++)
            destroy_drawn_body(&player_assets.players[i]);
        destroy_drawn_body(&player_assets.pallopoika);
        destroy_drawn_body(&player_assets.referee);
        destroy_drawn_body(&player_assets.standing_bare);
        destroy_drawn_body(&player_assets.standing_glove);
    }
    memset(&player_assets, 0, sizeof(player_assets));
}
