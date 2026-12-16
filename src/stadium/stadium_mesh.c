#include "stadium_mesh.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "stadium_textures.h"

typedef struct {
    float* positions;
    float* normals;
    float* tex_coords;
    int* face_list;
    unsigned int vert_count;
    unsigned int vert_cap;
    unsigned int face_count;
    unsigned int face_cap;
    int oom;
} MeshBuilder;

static void mb_init(MeshBuilder* mb)
{
    memset(mb, 0, sizeof(*mb));
}

static void mb_free(MeshBuilder* mb)
{
    free(mb->positions);
    free(mb->normals);
    free(mb->tex_coords);
    free(mb->face_list);
    memset(mb, 0, sizeof(*mb));
}

static int mb_reserve(MeshBuilder* mb, unsigned int add_verts, unsigned int add_faces)
{
    if (mb->oom) return 0;

    if (mb->vert_count + add_verts > mb->vert_cap) {
        unsigned int new_cap = (mb->vert_cap == 0u) ? 256u : mb->vert_cap * 2u;
        while (new_cap < mb->vert_count + add_verts) {
            new_cap *= 2u;
        }
        float* np = (float*)realloc(mb->positions, (size_t)new_cap * 3u * sizeof(float));
        float* nn = (float*)realloc(mb->normals, (size_t)new_cap * 3u * sizeof(float));
        float* nt = (float*)realloc(mb->tex_coords, (size_t)new_cap * 2u * sizeof(float));
        if (!np || !nn || !nt) {
            if (np) mb->positions = np;
            if (nn) mb->normals = nn;
            if (nt) mb->tex_coords = nt;
            mb->oom = 1;
            return 0;
        }
        mb->positions = np;
        mb->normals = nn;
        mb->tex_coords = nt;
        mb->vert_cap = new_cap;
    }

    if (mb->face_count + add_faces > mb->face_cap) {
        unsigned int new_cap = (mb->face_cap == 0u) ? 128u : mb->face_cap * 2u;
        while (new_cap < mb->face_count + add_faces) {
            new_cap *= 2u;
        }
        int* nf = (int*)realloc(mb->face_list, (size_t)new_cap * 12u * sizeof(int));
        if (!nf) {
            mb->oom = 1;
            return 0;
        }
        mb->face_list = nf;
        mb->face_cap = new_cap;
    }
    return 1;
}

static int mb_finish(MeshBuilder* mb, MeshObject* out)
{
    memset(out, 0, sizeof(*out));
    if (mb->oom || mb->face_count == 0u) {
        mb_free(mb);
        return -1;
    }
    out->positions = mb->positions;
    out->normals = mb->normals;
    out->tex_coords = mb->tex_coords;
    out->face_list = mb->face_list;
    out->position_count = mb->vert_count;
    out->normal_count = mb->vert_count;
    out->tex_coord_count = mb->vert_count;
    out->face_count = mb->face_count;
    memset(mb, 0, sizeof(*mb));
    return 0;
}

static Vector3D vec_sub(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x - b.x, a.y - b.y, a.z - b.z};
}

static Vector3D vec_cross(Vector3D a, Vector3D b)
{
    return (Vector3D){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static Vector3D vec_norm(Vector3D v)
{
    float len = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len < 1e-6f) return (Vector3D){0.0f, 1.0f, 0.0f};
    return (Vector3D){v.x / len, v.y / len, v.z / len};
}

static void
mb_tri(MeshBuilder* mb, Vector3D a, Vector3D b, Vector3D c, float ua, float va, float ub, float vb, float uc, float vc)
{
    if (!mb_reserve(mb, 3u, 1u)) return;
    Vector3D n = vec_norm(vec_cross(vec_sub(b, a), vec_sub(c, a)));
    unsigned int base = mb->vert_count;

    const Vector3D pts[3] = {a, b, c};
    const float uvs[3][2] = {{ua, va}, {ub, vb}, {uc, vc}};
    for (int i = 0; i < 3; i++) {
        unsigned int v = base + (unsigned int)i;
        mb->positions[v * 3u + 0u] = pts[i].x;
        mb->positions[v * 3u + 1u] = pts[i].y;
        mb->positions[v * 3u + 2u] = pts[i].z;
        mb->normals[v * 3u + 0u] = n.x;
        mb->normals[v * 3u + 1u] = n.y;
        mb->normals[v * 3u + 2u] = n.z;
        mb->tex_coords[v * 2u + 0u] = uvs[i][0];
        mb->tex_coords[v * 2u + 1u] = uvs[i][1];
    }

    unsigned int f = mb->face_count;
    for (int i = 0; i < 3; i++) {
        int vi = (int)(base + (unsigned int)i);
        mb->face_list[f * 12u + (unsigned int)i * 4u + 0u] = vi;
        mb->face_list[f * 12u + (unsigned int)i * 4u + 1u] = vi;
        mb->face_list[f * 12u + (unsigned int)i * 4u + 2u] = 0;
        mb->face_list[f * 12u + (unsigned int)i * 4u + 3u] = vi;
    }

    mb->vert_count += 3u;
    mb->face_count += 1u;
}

static void
mb_quad_uv(MeshBuilder* mb, Vector3D a, Vector3D b, Vector3D c, Vector3D d, float u0, float v0, float u1, float v1)
{
    // CCW quad a -> b -> c -> d: a=TL(u0,v1), b=BL(u0,v0), c=BR(u1,v0), d=TR(u1,v1).
    mb_tri(mb, a, b, c, u0, v1, u0, v0, u1, v0);
    mb_tri(mb, a, c, d, u0, v1, u1, v0, u1, v1);
}

static void mb_quad_swatch(MeshBuilder* mb, Vector3D a, Vector3D b, Vector3D c, Vector3D d, StadiumSwatch swatch)
{
    float u0, v0, u1, v1;
    stadium_swatch_uv(swatch, &u0, &v0, &u1, &v1);
    mb_quad_uv(mb, a, b, c, d, u0, v0, u1, v1);
}

static void mb_box(
    MeshBuilder* mb, float x0, float y0, float z0, float x1, float y1, float z1, StadiumSwatch top_sw,
    StadiumSwatch side_sw, int skip_bottom
)
{
    Vector3D p000 = {x0, y0, z0};
    Vector3D p100 = {x1, y0, z0};
    Vector3D p101 = {x1, y0, z1};
    Vector3D p001 = {x0, y0, z1};
    Vector3D p010 = {x0, y1, z0};
    Vector3D p110 = {x1, y1, z0};
    Vector3D p111 = {x1, y1, z1};
    Vector3D p011 = {x0, y1, z1};

    // +Y top
    mb_quad_swatch(mb, p010, p011, p111, p110, top_sw);
    // -Y bottom
    if (!skip_bottom) {
        mb_quad_swatch(mb, p001, p000, p100, p101, side_sw);
    }
    // +Z front
    mb_quad_swatch(mb, p011, p001, p101, p111, side_sw);
    // -Z back
    mb_quad_swatch(mb, p110, p100, p000, p010, side_sw);
    // -X left
    mb_quad_swatch(mb, p010, p000, p001, p011, side_sw);
    // +X right
    mb_quad_swatch(mb, p111, p101, p100, p110, side_sw);
}

static Vector3D rot_y_pt(Vector3D center, float lx, float ly, float lz, float cos_a, float sin_a)
{
    return (Vector3D){
        .x = center.x + lx * cos_a + lz * sin_a,
        .y = center.y + ly,
        .z = center.z - lx * sin_a + lz * cos_a,
    };
}

// Oriented box centered in XZ around `center`, rotated around +Y by `yaw_rad`.
static void mb_rot_box(
    MeshBuilder* mb, Vector3D center, float hx, float y0, float y1, float hz, float yaw_rad, StadiumSwatch top_sw,
    StadiumSwatch side_sw
)
{
    float c = cosf(yaw_rad);
    float s = sinf(yaw_rad);
    Vector3D p000 = rot_y_pt(center, -hx, y0, -hz, c, s);
    Vector3D p100 = rot_y_pt(center, hx, y0, -hz, c, s);
    Vector3D p101 = rot_y_pt(center, hx, y0, hz, c, s);
    Vector3D p001 = rot_y_pt(center, -hx, y0, hz, c, s);
    Vector3D p010 = rot_y_pt(center, -hx, y1, -hz, c, s);
    Vector3D p110 = rot_y_pt(center, hx, y1, -hz, c, s);
    Vector3D p111 = rot_y_pt(center, hx, y1, hz, c, s);
    Vector3D p011 = rot_y_pt(center, -hx, y1, hz, c, s);

    mb_quad_swatch(mb, p010, p011, p111, p110, top_sw);
    mb_quad_swatch(mb, p011, p001, p101, p111, side_sw);
    mb_quad_swatch(mb, p110, p100, p000, p010, side_sw);
    mb_quad_swatch(mb, p010, p000, p001, p011, side_sw);
    mb_quad_swatch(mb, p111, p101, p100, p110, side_sw);
}

static void mb_cylinder(
    MeshBuilder* mb, float cx, float y0, float y1, float cz, float r0, float r1, int sides, float twist,
    StadiumSwatch swatch, int cap_top
)
{
    float u0, v0, u1, v1;
    stadium_swatch_uv(swatch, &u0, &v0, &u1, &v1);
    Vector3D top_center = {cx, y1, cz};

    for (int i = 0; i < sides; i++) {
        int next = (i + 1) % sides;
        float a0 = twist + (STADIUM_TAU * (float)i) / (float)sides;
        float a1 = twist + (STADIUM_TAU * (float)next) / (float)sides;
        // Step clockwise around +Y (decreasing angle or swapping) so outward normal points radially out.
        Vector3D b0 = {cx + cosf(a1) * r0, y0, cz + sinf(a1) * r0};
        Vector3D b1 = {cx + cosf(a0) * r0, y0, cz + sinf(a0) * r0};
        if (r1 <= 1e-4f) {
            mb_tri(mb, top_center, b0, b1, (u0 + u1) * 0.5f, v1, u0, v0, u1, v0);
        } else {
            Vector3D t0 = {cx + cosf(a1) * r1, y1, cz + sinf(a1) * r1};
            Vector3D t1 = {cx + cosf(a0) * r1, y1, cz + sinf(a0) * r1};
            mb_quad_uv(mb, t0, b0, b1, t1, u0, v0, u1, v1);
            if (cap_top) {
                mb_tri(mb, top_center, t0, t1, (u0 + u1) * 0.5f, (v0 + v1) * 0.5f, u0, v1, u1, v1);
            }
        }
    }
}

// ---------- 1. Ground: sand court & mowed Nordic grass + countryside embankments ----------

int stadium_build_sand_mesh(MeshObject* out)
{
    MeshBuilder mb;
    mb_init(&mb);

    const float x0 = STADIUM_SAND_MIN_X;
    const float x1 = STADIUM_SAND_MAX_X;
    const float z0 = STADIUM_SAND_MIN_Z;
    const float z1 = STADIUM_SAND_MAX_Z;
    const float tile = 10.0f;

    Vector3D a = {x0, 0.0f, z0};
    Vector3D b = {x0, 0.0f, z1};
    Vector3D c = {x1, 0.0f, z1};
    Vector3D d = {x1, 0.0f, z0};
    mb_quad_uv(&mb, a, b, c, d, 0.0f, 0.0f, (x1 - x0) / tile, (z1 - z0) / tile);

    return mb_finish(&mb, out);
}

static void add_grass_quad(MeshBuilder* mb, float x0, float x1, float z0, float z1, float y_back, float y_front)
{
    const float tile = 14.0f;
    Vector3D a = {x0, y_back, z0};
    Vector3D b = {x0, y_front, z1};
    Vector3D c = {x1, y_front, z1};
    Vector3D d = {x1, y_back, z0};
    mb_quad_uv(mb, a, b, c, d, x0 / tile, z0 / tile, x1 / tile, z1 / tile);
}

int stadium_build_grass_mesh(MeshObject* out)
{
    MeshBuilder mb;
    mb_init(&mb);

    const float sx0 = STADIUM_SAND_MIN_X;
    const float sx1 = STADIUM_SAND_MAX_X;
    const float sz0 = STADIUM_SAND_MIN_Z;
    const float sz1 = STADIUM_SAND_MAX_Z;

    // Seamless flat countryside grass stitched cleanly around the sand court (zero overlap -> zero z-fighting,
    // zero elevation steps -> zero horizon sky cracks from elevated near-corner angles).
    const float gx0 = -320.0f;
    const float gx1 = 320.0f;
    const float gz_far = -295.0f;
    const float gz_near = 195.0f;

    // Left grass, right grass, far outfield grass, and behind-home grass cover the whole valley floor;
    // the curved lake, church knoll, country road, and 360-degree horizon hills rest seamlessly atop it.
    add_grass_quad(&mb, gx0, sx0, gz_far, gz_near, 0.0f, 0.0f);
    add_grass_quad(&mb, sx1, gx1, gz_far, gz_near, 0.0f, 0.0f);
    add_grass_quad(&mb, sx0, sx1, gz_far, sz0, 0.0f, 0.0f);
    add_grass_quad(&mb, sx0, sx1, sz1, gz_near, 0.0f, 0.0f);

    return mb_finish(&mb, out);
}

// ---------- 2. Crisp 3D Field Lines (derived directly from FieldPositions) ----------

static void add_line_ribbon(MeshBuilder* mb, float x0, float z0, float x1, float z1, float width, float y)
{
    float dx = x1 - x0;
    float dz = z1 - z0;
    float len = sqrtf(dx * dx + dz * dz);
    if (len < 1e-4f) return;

    float nx = (-dz / len) * (width * 0.5f);
    float nz = (dx / len) * (width * 0.5f);

    Vector3D a = {x0 + nx, y, z0 + nz};
    Vector3D b = {x0 - nx, y, z0 - nz};
    Vector3D c = {x1 - nx, y, z1 - nz};
    Vector3D d = {x1 + nx, y, z1 + nz};
    // Ensure upward (+Y) winding with u spanning 0..1 across width for soft feathered chalk edges.
    Vector3D n = vec_cross(vec_sub(b, a), vec_sub(c, a));
    if (n.y >= 0.0f) {
        mb_tri(mb, a, b, c, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f);
        mb_tri(mb, a, c, d, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f);
    } else {
        mb_tri(mb, a, c, b, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f);
        mb_tri(mb, a, d, c, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f);
    }
}

static void add_arc_ribbon(
    MeshBuilder* mb, float cx, float cz, float radius, float ang0, float ang1, int segments, float width, float y
)
{
    const float r_in = radius - width * 0.5f;
    const float r_out = radius + width * 0.5f;
    for (int i = 0; i < segments; i++) {
        float t0 = (float)i / (float)segments;
        float t1 = (float)(i + 1) / (float)segments;
        float a0 = ang0 + (ang1 - ang0) * t0;
        float a1 = ang0 + (ang1 - ang0) * t1;
        Vector3D p0_in = {cx + cosf(a0) * r_in, y, cz + sinf(a0) * r_in};
        Vector3D p0_out = {cx + cosf(a0) * r_out, y, cz + sinf(a0) * r_out};
        Vector3D p1_in = {cx + cosf(a1) * r_in, y, cz + sinf(a1) * r_in};
        Vector3D p1_out = {cx + cosf(a1) * r_out, y, cz + sinf(a1) * r_out};

        Vector3D n = vec_cross(vec_sub(p0_out, p0_in), vec_sub(p1_out, p0_in));
        if (n.y >= 0.0f) {
            mb_tri(mb, p0_in, p0_out, p1_out, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f);
            mb_tri(mb, p0_in, p1_out, p1_in, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f);
        } else {
            mb_tri(mb, p0_in, p1_out, p0_out, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f);
            mb_tri(mb, p0_in, p1_in, p1_out, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f);
        }
    }
}

int stadium_build_field_lines_mesh(const FieldPositions* field, MeshObject* out)
{
    if (field == NULL || out == NULL) return -1;

    MeshBuilder mb;
    mb_init(&mb);

    const float y =
        0.008f; // below SHADOW_HEIGHT (0.012f) so shadows fall over chalk lines, clear of sand depth precision
    // The chalk texture occupies the middle 25% of each quad (4x alpha-padded for continuous far-line mipmapping).
    const float pad = 4.0f;
    const float w_main = 0.30f * pad;
    const float w_arc = 0.28f * pad;
    const float w_track = 0.26f * pad;
    const float w_side = 0.34f * pad;
    const float w_mid_horiz = 0.44f * pad;
    const float w_back_horiz = 0.85f * pad; // ~3.4 units wide quad -> >1 px tall even at z=-83.8

    // Exact diagonal foul-line intersection with HOME_LINE_Z (matches base_logic.c::is_ball_out_of_bounds).
    const float z0 = 1.0f;
    const float slope_right = (field->right_point.z - z0) / field->right_point.x;
    const float slope_left = -(field->left_point.z - z0) / (-field->left_point.x);
    const float x_home_right = (HOME_LINE_Z - z0) / slope_right;
    const float x_home_left = (HOME_LINE_Z - z0) / slope_left;

    // 1. Legal playing field perimeter
    add_line_ribbon(&mb, -HOME_RADIUS - 1.2f, HOME_LINE_Z, HOME_RADIUS + 1.2f, HOME_LINE_Z, w_main, y);
    add_line_ribbon(&mb, x_home_left, HOME_LINE_Z, field->left_point.x, field->left_point.z, w_main, y);
    add_line_ribbon(&mb, x_home_right, HOME_LINE_Z, field->right_point.x, field->right_point.z, w_main, y);
    add_line_ribbon(
        &mb, field->left_point.x, field->left_point.z, field->back_left_point.x, field->back_left_point.z, w_side, y
    );
    add_line_ribbon(
        &mb, field->right_point.x, field->right_point.z, field->back_right_point.x, field->back_right_point.z, w_side, y
    );
    add_line_ribbon(
        &mb, field->back_left_point.x, field->back_left_point.z, field->back_right_point.x, field->back_right_point.z,
        w_back_horiz, y
    );

    // 2. Iconic double home semicircle behind home front line (z >= HOME_LINE_Z)
    add_arc_ribbon(&mb, 0.0f, HOME_LINE_Z, HOME_RADIUS, 0.0f, STADIUM_PI, 48, w_arc, y);
    add_arc_ribbon(&mb, 0.0f, HOME_LINE_Z, HOME_RADIUS + 1.15f, 0.0f, STADIUM_PI, 48, 0.24f * pad, y);

    // 3. Base markings matching official Finnish pesäpallo geometry:
    //    - 1st base (1-pesä): quarter-circle sector tucked between Lähtöpolku (left foul line) and
    //      Viistopolku (the continuous 1st->2nd diagonal extending back to Kotipolku).
    //    - 2nd & 3rd base (2-pesä, 3-pesä): semicircles flush on the right and left sidelines,
    //      centered to enclose both the engine's *_base catch circle and *_base_run target, with
    //      short outward pesäraja base-line ticks.
    const float fl_dx = field->left_point.x - x_home_left;
    const float fl_dz = field->left_point.z - HOME_LINE_Z;
    const float fl_len = sqrtf(fl_dx * fl_dx + fl_dz * fl_dz);
    const float fl_tx = fl_dx / fl_len;
    const float fl_tz = fl_dz / fl_len;
    const float ang_lahto = atan2f(fl_dz, fl_dx);
    // Project first_base_run orthogonally onto Lähtöpolku so 1st base sits flush on the foul line.
    const float first_proj =
        (field->first_base_run.x - x_home_left) * fl_tx + (field->first_base_run.z - HOME_LINE_Z) * fl_tz;
    const float c1x = x_home_left + first_proj * fl_tx;
    const float c1z = HOME_LINE_Z + first_proj * fl_tz;
    const float r_first = 3.05f;
    const float r_side_base = 2.95f;
    const float c2x = field->right_point.x;
    const float c2z = 0.5f * (field->second_base.z + field->second_base_run.z);
    const float c3x = field->left_point.x;
    const float c3z = 0.5f * (field->third_base.z + field->third_base_run.z);

    float l12_dx = c2x - c1x;
    float l12_dz = c2z - c1z;
    float l12_len = sqrtf(l12_dx * l12_dx + l12_dz * l12_dz);
    const float ang_viisto = atan2f(l12_dz, l12_dx);

    // 1st base quarter-circle sector (from Lähtöpolku to Viistopolku)
    add_arc_ribbon(&mb, c1x, c1z, r_first, ang_lahto, ang_viisto, 20, w_arc, y);
    // 2nd & 3rd base semicircles flush on the sidelines + outward pesäraja ticks
    add_arc_ribbon(&mb, c2x, c2z, r_side_base, 0.5f * STADIUM_PI, 1.5f * STADIUM_PI, 28, 0.34f * pad, y);
    add_arc_ribbon(&mb, c3x, c3z, r_side_base, -0.5f * STADIUM_PI, 0.5f * STADIUM_PI, 28, 0.34f * pad, y);
    add_line_ribbon(&mb, c2x, c2z + r_side_base, c2x + 2.2f, c2z + r_side_base, 0.32f * pad, y);
    add_line_ribbon(&mb, c3x, c3z + r_side_base, c3x - 2.2f, c3z + r_side_base, 0.32f * pad, y);

    // 4. Classic pesäpallo running lanes:
    //    - Viistopolku: one straight diagonal from Kotipolku across C1 (closing 1st base's bottom edge)
    //      straight to the rim of 2nd base.
    if (l12_len > r_first + r_side_base) {
        float ux = l12_dx / l12_len;
        float uz = l12_dz / l12_len;
        float start_x = c1x;
        float start_z = c1z;
        // Extend Viistopolku straight backwards across Lähtöpolku to meet Kotipolku.
        float rx = field->run_left_point.x - field->home_run_point.x;
        float rz = field->run_left_point.z - field->home_run_point.z;
        float det = (-ux) * (-rz) - (-uz) * (-rx);
        if (fabsf(det) > 1e-4f) {
            float bx = field->home_run_point.x - c1x;
            float bz = field->home_run_point.z - c1z;
            float s = (bx * (-rz) - bz * (-rx)) / det;
            float u = ((-ux) * bz - (-uz) * bx) / det;
            if (s > 0.0f && u >= 0.0f && u <= 1.0f) {
                start_x = c1x - s * ux;
                start_z = c1z - s * uz;
            }
        }
        add_line_ribbon(&mb, start_x, start_z, c2x - ux * r_side_base, c2z - uz * r_side_base, 0.34f * pad, y);
    }
    //    - Poikkipolku (2nd <-> 3rd) stopping cleanly at both base semicircle apexes.
    add_line_ribbon(&mb, c2x - r_side_base, c2z, c3x + r_side_base, c3z, w_mid_horiz, y);
    //    - Kotipolku (homeward corridor outside the left foul line: 3rd base -> run_left_point -> home_run_point).
    add_line_ribbon(
        &mb, field->left_point.x, field->left_point.z, field->run_left_point.x, field->run_left_point.z, w_track, y
    );
    add_line_ribbon(
        &mb, field->run_left_point.x, field->run_left_point.z, field->home_run_point.x, field->home_run_point.z,
        w_track, y
    );

    return mb_finish(&mb, out);
}

// ---------- 3. Stadium Architecture: Horseshoe Stand, Canopy, Boards, Scoreboard, Flagpoles ----------

static void add_board_wall_x(MeshBuilder* mb, float x0, float x1, float z, int bays, int face_pos_z)
{
    // Pure sunlit vertical pine planks — a calm, nostalgic homage to 2013 PNB's wooden fence
    // with gentle plank-tone variation across bays and zero corporate ad stripes.
    static const StadiumSwatch BOARDS[5] = {
        SWATCH_WOOD_FENCE, SWATCH_WOOD_FENCE_WARM, SWATCH_WOOD_FENCE, SWATCH_WOOD_FENCE, SWATCH_WOOD_FENCE_WARM,
    };
    const float h = STADIUM_BOARD_HEIGHT;
    const float bay_w = (x1 - x0) / (float)bays;
    const float thick = 0.45f;

    for (int i = 0; i < bays; i++) {
        float bx0 = x0 + (float)i * bay_w;
        float bx1 = bx0 + bay_w;
        StadiumSwatch sw = BOARDS[i % 5];
        // Main panel box
        mb_box(mb, bx0 + 0.14f, 0.0f, z - thick, bx1 - 0.14f, h - 0.14f, z, SWATCH_TIMBER_DARK, sw, 1);
        // Timber upright post between panels
        mb_box(
            mb, bx0 - 0.14f, 0.0f, z - thick - 0.12f, bx0 + 0.14f, h + 0.05f, z + 0.08f, SWATCH_TIMBER_DARK,
            SWATCH_TIMBER_DARK, 1
        );
    }
    mb_box(
        mb, x1 - 0.14f, 0.0f, z - thick - 0.12f, x1 + 0.14f, h + 0.05f, z + 0.08f, SWATCH_TIMBER_DARK,
        SWATCH_TIMBER_DARK, 1
    );
    // Clean timber cap rail running along the top
    float z_front = face_pos_z ? (z + 0.10f) : (z + 0.04f);
    mb_box(
        mb, x0 - 0.15f, h - 0.16f, z - thick - 0.10f, x1 + 0.15f, h + 0.04f, z_front, SWATCH_TIMBER_LIGHT,
        SWATCH_TIMBER_DARK, 1
    );
}

static void add_board_wall_z(MeshBuilder* mb, float x, float z0, float z1, int bays, int outward_dir)
{
    static const StadiumSwatch BOARDS[4] = {
        SWATCH_WOOD_FENCE,
        SWATCH_WOOD_FENCE_WARM,
        SWATCH_WOOD_FENCE,
        SWATCH_WOOD_FENCE,
    };
    const float h = STADIUM_BOARD_HEIGHT;
    const float bay_l = (z1 - z0) / (float)bays;
    const float x_lo = (outward_dir < 0) ? (x - 0.45f) : x;
    const float x_hi = (outward_dir < 0) ? x : (x + 0.45f);

    for (int i = 0; i < bays; i++) {
        float bz0 = z0 + (float)i * bay_l;
        float bz1 = bz0 + bay_l;
        StadiumSwatch sw = BOARDS[(i + (outward_dir > 0 ? 1 : 0)) % 4];
        mb_box(mb, x_lo, 0.0f, bz0 + 0.14f, x_hi, h - 0.14f, bz1 - 0.14f, SWATCH_TIMBER_DARK, sw, 1);
        mb_box(
            mb, x_lo - 0.10f, 0.0f, bz0 - 0.14f, x_hi + 0.10f, h + 0.05f, bz0 + 0.14f, SWATCH_TIMBER_DARK,
            SWATCH_TIMBER_DARK, 1
        );
    }
    mb_box(
        mb, x_lo - 0.10f, 0.0f, z1 - 0.14f, x_hi + 0.10f, h + 0.05f, z1 + 0.14f, SWATCH_TIMBER_DARK, SWATCH_TIMBER_DARK,
        1
    );
    mb_box(
        mb, x_lo - 0.10f, h - 0.16f, z0 - 0.15f, x_hi + 0.10f, h + 0.04f, z1 + 0.15f, SWATCH_TIMBER_LIGHT,
        SWATCH_TIMBER_DARK, 1
    );
}

static void add_wing_stand(MeshBuilder* mb, float front_x, float outward_sign, float z0, float z1)
{
    const int tiers = STADIUM_TIER_COUNT;
    const float row_depth = STADIUM_ROW_DEPTH;
    const float row_rise = STADIUM_ROW_RISE;
    const float base_y = STADIUM_BASE_Y;

    // Front kick-wall in warm sunlit vertical pine planks echoing original PNB's fence
    float fx0 = (outward_sign < 0.0f) ? (front_x - 0.55f) : front_x;
    float fx1 = (outward_sign < 0.0f) ? front_x : (front_x + 0.55f);
    mb_box(mb, fx0, 0.0f, z0, fx1, base_y, z1, SWATCH_STAND_TIMBER, SWATCH_WOOD_FENCE, 1);

    // Stepped weathered-timber tiers + alternating Finnish stadium red & charcoal bench strips
    for (int r = 0; r < tiers; r++) {
        float d0 = 0.50f + (float)r * row_depth;
        float d1 = d0 + row_depth;
        float x_a = front_x + outward_sign * d0;
        float x_b = front_x + outward_sign * d1;
        float xa = (x_a < x_b) ? x_a : x_b;
        float xb = (x_a < x_b) ? x_b : x_a;
        float y_top = base_y + (float)r * row_rise;
        mb_box(mb, xa, 0.0f, z0, xb, y_top, z1, SWATCH_STAND_TIMBER, SWATCH_STAND_TIMBER, 1);

        // Seat strip along the front half of each tier
        float sx_a = front_x + outward_sign * (d0 + 0.22f);
        float sx_b = front_x + outward_sign * (d0 + 0.98f);
        float sxa = (sx_a < sx_b) ? sx_a : sx_b;
        float sxb = (sx_a < sx_b) ? sx_b : sx_a;
        StadiumSwatch seat_sw = ((r % 2) == 0) ? SWATCH_SEAT_RED : SWATCH_SEAT_CHARCOAL;
        mb_box(mb, sxa, y_top, z0 + 1.0f, sxb, y_top + 0.32f, z1 - 1.0f, seat_sw, seat_sw, 1);
    }

    // Rear timber cladding wall & top safety rail
    float back_d = 0.50f + (float)tiers * row_depth;
    float bx_a = front_x + outward_sign * back_d;
    float bx_b = front_x + outward_sign * (back_d + 0.95f);
    float bxa = (bx_a < bx_b) ? bx_a : bx_b;
    float bxb = (bx_a < bx_b) ? bx_b : bx_a;
    float rear_h = base_y + (float)(tiers - 1) * row_rise + 1.05f;
    mb_box(mb, bxa, 0.0f, z0, bxb, rear_h, z1, SWATCH_TIMBER_DARK, SWATCH_TIMBER_LIGHT, 1);
}

static void add_corner_stand(MeshBuilder* mb, float cx, float cz, float yaw_rad)
{
    const int tiers = STADIUM_TIER_COUNT;
    const float half_len = STADIUM_CORNER_HALF_LEN;
    const float row_depth = STADIUM_ROW_DEPTH;
    const float row_rise = STADIUM_ROW_RISE;
    const float base_y = STADIUM_BASE_Y;
    const float cos_y = cosf(yaw_rad);
    const float sin_y = sinf(yaw_rad);

    Vector3D c = {cx, 0.0f, cz};
    // Front kick-wall
    Vector3D fw_c = rot_y_pt(c, 0.0f, 0.0f, 0.28f, cos_y, sin_y);
    mb_rot_box(mb, fw_c, half_len, 0.0f, base_y, 0.28f, yaw_rad, SWATCH_STAND_TIMBER, SWATCH_WOOD_FENCE);

    for (int r = 0; r < tiers; r++) {
        float lz = 0.50f + ((float)r + 0.5f) * row_depth;
        float y_top = base_y + (float)r * row_rise;
        Vector3D tier_c = rot_y_pt(c, 0.0f, 0.0f, lz, cos_y, sin_y);
        mb_rot_box(
            mb, tier_c, half_len, 0.0f, y_top, row_depth * 0.52f, yaw_rad, SWATCH_STAND_TIMBER, SWATCH_STAND_TIMBER
        );
        StadiumSwatch seat_sw = ((r % 2) == 0) ? SWATCH_SEAT_RED : SWATCH_SEAT_CHARCOAL;
        Vector3D seat_c = rot_y_pt(c, 0.0f, 0.0f, lz - 0.22f, cos_y, sin_y);
        mb_rot_box(mb, seat_c, half_len - 0.8f, y_top, y_top + 0.32f, 0.38f, yaw_rad, seat_sw, seat_sw);
    }

    // Rear timber back rail matching the side wings
    float back_lz = 0.50f + (float)tiers * row_depth + 0.45f;
    float rear_h = base_y + (float)(tiers - 1) * row_rise + 1.05f;
    Vector3D rear_c = rot_y_pt(c, 0.0f, 0.0f, back_lz, cos_y, sin_y);
    mb_rot_box(mb, rear_c, half_len, 0.0f, rear_h, 0.45f, yaw_rad, SWATCH_TIMBER_DARK, SWATCH_TIMBER_LIGHT);
}

static void add_main_roofed_stand(MeshBuilder* mb)
{
    const float x0 = STADIUM_MAIN_MIN_X;
    const float x1 = STADIUM_MAIN_MAX_X;
    const float front_z = STADIUM_MAIN_FRONT_Z;
    const int tiers = STADIUM_TIER_COUNT;
    const float row_depth = STADIUM_ROW_DEPTH;
    const float row_rise = STADIUM_ROW_RISE;
    const float base_y = STADIUM_BASE_Y;

    // Front kick-wall
    mb_box(mb, x0, 0.0f, front_z, x1, base_y, front_z + 0.55f, SWATCH_STAND_TIMBER, SWATCH_BOARD_FOREST, 1);

    // Stepped weathered-timber tiers + red/charcoal seats
    for (int r = 0; r < tiers; r++) {
        float z0 = front_z + 0.50f + (float)r * row_depth;
        float z1 = z0 + row_depth;
        float y_top = base_y + (float)r * row_rise;
        mb_box(mb, x0, 0.0f, z0, x1, y_top, z1, SWATCH_STAND_TIMBER, SWATCH_STAND_TIMBER, 1);
        StadiumSwatch seat_sw = ((r % 2) == 0) ? SWATCH_SEAT_RED : SWATCH_SEAT_CHARCOAL;
        mb_box(mb, x0 + 1.2f, y_top, z0 + 0.22f, x1 - 1.2f, y_top + 0.32f, z0 + 0.98f, seat_sw, seat_sw, 1);
    }

    // Saarikenttä-style open-back rear timber balustrade (keeps the upper sightline open under the canopy!)
    float back_z = front_z + 0.50f + (float)tiers * row_depth;
    float balustrade_y = base_y + (float)(tiers - 1) * row_rise + 0.78f;
    mb_box(mb, x0, 0.0f, back_z, x1, balustrade_y, back_z + 0.85f, SWATCH_TIMBER_DARK, SWATCH_TIMBER_LIGHT, 1);

    // Six slender steel/timber canopy posts along the rear edge (leaving dead-center x=0 completely open)
    static const float POST_X[6] = {-25.5f, -15.5f, -6.5f, 6.5f, 15.5f, 25.5f};
    for (int i = 0; i < 6; i++) {
        float px = POST_X[i];
        mb_box(
            mb, px - 0.26f, 0.0f, back_z + 0.15f, px + 0.26f, 8.35f, back_z + 0.68f, SWATCH_STEEL_DARK,
            SWATCH_STEEL_DARK, 1
        );
    }

    // Iconic cantilevered Finnish wooden canopy roof (warm honey-timber underside + dark slate top)
    const float roof_front_z = front_z + 0.35f;
    const float roof_back_z = back_z + 1.25f;
    const float roof_front_y = 9.20f;
    const float roof_back_y = 8.45f;
    const float thick = 0.45f;

    Vector3D tf_l = {x0 - 0.9f, roof_front_y, roof_front_z};
    Vector3D tf_r = {x1 + 0.9f, roof_front_y, roof_front_z};
    Vector3D tb_l = {x0 - 0.9f, roof_back_y, roof_back_z};
    Vector3D tb_r = {x1 + 0.9f, roof_back_y, roof_back_z};
    Vector3D bf_l = {x0 - 0.9f, roof_front_y - thick, roof_front_z};
    Vector3D bf_r = {x1 + 0.9f, roof_front_y - thick, roof_front_z};
    Vector3D bb_l = {x0 - 0.9f, roof_back_y - thick, roof_back_z};
    Vector3D bb_r = {x1 + 0.9f, roof_back_y - thick, roof_back_z};

    // Dark slate top
    mb_quad_swatch(mb, tf_l, tb_l, tb_r, tf_r, SWATCH_ROOF_SLATE);
    // Warm honey-timber underside
    mb_quad_swatch(mb, bb_l, bf_l, bf_r, bb_r, SWATCH_TIMBER_LIGHT);
    // Front fascia (-Z facing the field)
    mb_quad_swatch(mb, tf_r, bf_r, bf_l, tf_l, SWATCH_TIMBER_DARK);
    // Back fascia (+Z)
    mb_quad_swatch(mb, tb_l, bb_l, bb_r, tb_r, SWATCH_TIMBER_DARK);
    // Left and right eaves
    mb_quad_swatch(mb, tf_l, bf_l, bb_l, tb_l, SWATCH_TIMBER_DARK);
    mb_quad_swatch(mb, tb_r, bb_r, bf_r, tf_r, SWATCH_TIMBER_DARK);
}

static void add_scoreboard_and_flagpole(MeshBuilder* mb)
{
    const float sx = STADIUM_SCOREBOARD_X;
    const float sz = STADIUM_SCOREBOARD_Z;
    const float hw = STADIUM_SCOREBOARD_WIDTH * 0.5f + 0.42f;
    const float by = STADIUM_SCOREBOARD_BOTTOM_Y;
    const float ty = by + STADIUM_SCOREBOARD_HEIGHT;

    // Traditional Finnish wooden ballpark scoreboard: heavy timber support posts + cross-beam
    mb_box(
        mb, sx - 4.4f, 0.0f, sz - 0.44f, sx - 3.6f, by + 0.25f, sz + 0.44f, SWATCH_TIMBER_DARK, SWATCH_TIMBER_DARK, 1
    );
    mb_box(
        mb, sx + 3.6f, 0.0f, sz - 0.44f, sx + 4.4f, by + 0.25f, sz + 0.44f, SWATCH_TIMBER_DARK, SWATCH_TIMBER_DARK, 1
    );
    mb_box(
        mb, sx - 4.5f, by - 0.55f, sz - 0.28f, sx + 4.5f, by - 0.05f, sz + 0.28f, SWATCH_TIMBER_DARK,
        SWATCH_TIMBER_LIGHT, 0
    );

    // Forest-green painted timber housing + warm honey-timber trim frame
    mb_box(mb, sx - hw, by, sz - 0.62f, sx + hw, ty, sz + 0.50f, SWATCH_SCOREBOARD_BACK, SWATCH_SCOREBOARD_BACK, 0);
    mb_box(
        mb, sx - hw - 0.14f, by - 0.14f, sz - 0.68f, sx + hw + 0.14f, by + 0.16f, sz + 0.60f, SWATCH_TIMBER_LIGHT,
        SWATCH_TIMBER_DARK, 0
    );

    // Classic pitched dark-shingle rain-cap (harjakatto) overhanging the scoreboard
    const float rx0 = sx - hw - 0.65f;
    const float rx1 = sx + hw + 0.65f;
    const float ridge_y = ty + 1.35f;
    const float eave_y = ty - 0.05f;
    const float z_front = sz + 1.15f;
    const float z_back = sz - 1.15f;
    Vector3D rl = {rx0, ridge_y, sz};
    Vector3D rr = {rx1, ridge_y, sz};
    Vector3D fl = {rx0, eave_y, z_front};
    Vector3D fr = {rx1, eave_y, z_front};
    Vector3D bl = {rx0, eave_y, z_back};
    Vector3D br = {rx1, eave_y, z_back};
    mb_quad_swatch(mb, rl, fl, fr, rr, SWATCH_ROOF_SLATE);
    mb_quad_swatch(mb, rr, br, bl, rl, SWATCH_ROOF_SLATE);
    float u0, v0, u1, v1;
    stadium_swatch_uv(SWATCH_TIMBER_LIGHT, &u0, &v0, &u1, &v1);
    mb_tri(mb, rl, bl, fl, (u0 + u1) * 0.5f, v1, u0, v0, u1, v0);
    mb_tri(mb, rr, fr, br, (u0 + u1) * 0.5f, v1, u0, v0, u1, v0);

    // Single proud white Finnish flagpole left of the scoreboard
    const float fx = STADIUM_FLAGPOLE_X;
    const float fz = STADIUM_FLAGPOLE_Z;
    const float fh = STADIUM_FLAGPOLE_HEIGHT;
    mb_cylinder(mb, fx, 0.0f, 0.55f, fz, 0.40f, 0.32f, 6, 0.0f, SWATCH_CHURCH_TRIM, 1);
    mb_cylinder(mb, fx, 0.55f, fh, fz, 0.15f, 0.09f, 6, 0.0f, SWATCH_WHITE_PAINT, 1);
    mb_box(
        mb, fx - 0.17f, fh, fz - 0.17f, fx + 0.17f, fh + 0.34f, fz + 0.17f, SWATCH_GOLD_FINIAL, SWATCH_GOLD_FINIAL, 0
    );
}

static void add_team_dugout(MeshBuilder* mb, float cx)
{
    // Intimate Finnish weathered-timber team shelter (vaihtoaitio): open toward the field (-Z),
    // half-height side windbreaks, dark-slate back-sloping shed roof, and interior wooden bench.
    // Every wall, rail, and shelf is recessed cleanly between the posts so zero coplanar faces exist.
    const float x0 = cx - STADIUM_DUGOUT_HALF_W;
    const float x1 = cx + STADIUM_DUGOUT_HALF_W;
    const float zf = STADIUM_DUGOUT_FRONT_Z;
    const float zb = STADIUM_DUGOUT_BACK_Z;
    const float yf = STADIUM_DUGOUT_FRONT_Y;
    const float yb = STADIUM_DUGOUT_BACK_Y;
    const float post_w = 0.22f;
    const float thick = 0.20f;
    const float side_h = 1.36f;

    // Four corner timber posts + central rear post rising cleanly to the roof underside
    mb_box(mb, x0, 0.0f, zf, x0 + post_w, yf - thick, zf + post_w, SWATCH_TIMBER_DARK, SWATCH_TIMBER_DARK, 1);
    mb_box(mb, x1 - post_w, 0.0f, zf, x1, yf - thick, zf + post_w, SWATCH_TIMBER_DARK, SWATCH_TIMBER_DARK, 1);
    mb_box(mb, x0, 0.0f, zb - post_w, x0 + post_w, yb - thick, zb, SWATCH_TIMBER_DARK, SWATCH_TIMBER_DARK, 1);
    mb_box(mb, x1 - post_w, 0.0f, zb - post_w, x1, yb - thick, zb, SWATCH_TIMBER_DARK, SWATCH_TIMBER_DARK, 1);
    mb_box(
        mb, cx - 0.11f, 0.0f, zb - post_w - 0.02f, cx + 0.11f, yb - thick, zb - 0.01f, SWATCH_TIMBER_DARK,
        SWATCH_TIMBER_DARK, 1
    );

    // Front header beam fitted strictly between the two front corner posts
    mb_box(
        mb, x0 + post_w, yf - 0.36f, zf + 0.02f, x1 - post_w, yf - thick, zf + post_w - 0.02f, SWATCH_TIMBER_DARK,
        SWATCH_TIMBER_DARK, 0
    );

    // Rear pine plank wall in two bays recessed cleanly between the corner and center posts
    mb_box(
        mb, x0 + post_w, 0.0f, zb - 0.20f, cx - 0.11f, yb - 0.28f, zb - 0.04f, SWATCH_TIMBER_DARK, SWATCH_WOOD_FENCE, 1
    );
    mb_box(
        mb, cx + 0.11f, 0.0f, zb - 0.20f, x1 - post_w, yb - 0.28f, zb - 0.04f, SWATCH_TIMBER_DARK, SWATCH_WOOD_FENCE, 1
    );
    mb_box(
        mb, x0 + post_w, yb - 0.28f, zb - 0.21f, cx - 0.11f, yb - thick, zb - 0.03f, SWATCH_TIMBER_DARK,
        SWATCH_TIMBER_DARK, 0
    );
    mb_box(
        mb, cx + 0.11f, yb - 0.28f, zb - 0.21f, x1 - post_w, yb - thick, zb - 0.03f, SWATCH_TIMBER_DARK,
        SWATCH_TIMBER_DARK, 0
    );

    // Left and right half-height side windbreak walls fitted strictly between front and rear posts
    mb_box(
        mb, x0 + 0.02f, 0.0f, zf + post_w, x0 + post_w - 0.02f, side_h - 0.12f, zb - post_w, SWATCH_TIMBER_LIGHT,
        SWATCH_WOOD_FENCE_WARM, 1
    );
    mb_box(
        mb, x0 + 0.01f, side_h - 0.12f, zf + post_w, x0 + post_w - 0.01f, side_h, zb - post_w, SWATCH_TIMBER_LIGHT,
        SWATCH_TIMBER_DARK, 0
    );
    mb_box(
        mb, x1 - post_w + 0.02f, 0.0f, zf + post_w, x1 - 0.02f, side_h - 0.12f, zb - post_w, SWATCH_TIMBER_LIGHT,
        SWATCH_WOOD_FENCE_WARM, 1
    );
    mb_box(
        mb, x1 - post_w + 0.01f, side_h - 0.12f, zf + post_w, x1 - 0.01f, side_h, zb - post_w, SWATCH_TIMBER_LIGHT,
        SWATCH_TIMBER_DARK, 0
    );

    // Sloped shed roof (dark slate top, warm honey-timber underside, dark timber fascia)
    const float ov = STADIUM_DUGOUT_OVERHANG;
    const float rx0 = x0 - ov;
    const float rx1 = x1 + ov;
    const float rzf = zf - ov;
    const float rzb = zb + ov;

    Vector3D tf_l = {rx0, yf, rzf};
    Vector3D tf_r = {rx1, yf, rzf};
    Vector3D tb_l = {rx0, yb, rzb};
    Vector3D tb_r = {rx1, yb, rzb};
    Vector3D bf_l = {rx0, yf - thick, rzf};
    Vector3D bf_r = {rx1, yf - thick, rzf};
    Vector3D bb_l = {rx0, yb - thick, rzb};
    Vector3D bb_r = {rx1, yb - thick, rzb};

    mb_quad_swatch(mb, tf_l, tb_l, tb_r, tf_r, SWATCH_ROOF_SLATE);
    mb_quad_swatch(mb, bb_l, bf_l, bf_r, bb_r, SWATCH_TIMBER_LIGHT);
    mb_quad_swatch(mb, tf_r, bf_r, bf_l, tf_l, SWATCH_TIMBER_DARK);
    mb_quad_swatch(mb, tb_l, bb_l, bb_r, tb_r, SWATCH_TIMBER_DARK);
    mb_quad_swatch(mb, tf_l, bf_l, bb_l, tb_l, SWATCH_TIMBER_DARK);
    mb_quad_swatch(mb, tb_r, bb_r, bf_r, tf_r, SWATCH_TIMBER_DARK);

    // Interior weathered-timber team bench & rear glove/bat shelf (strictly clear of rear wall & Row 1 z=17.6)
    const float bx0 = x0 + 0.55f;
    const float bx1 = x1 - 0.55f;
    const float bzf = zb - 0.78f;
    const float bzb = zb - 0.28f;
    mb_box(mb, bx0, 0.50f, bzf, bx1, 0.62f, bzb, SWATCH_TIMBER_LIGHT, SWATCH_TIMBER_DARK, 0);
    for (int i = 0; i < 4; i++) {
        float t = (float)i / 3.0f;
        float lx = bx0 + 0.45f + t * ((bx1 - bx0) - 0.90f);
        mb_box(
            mb, lx - 0.10f, 0.0f, bzf + 0.06f, lx + 0.10f, 0.50f, bzb - 0.06f, SWATCH_TIMBER_DARK, SWATCH_TIMBER_DARK, 1
        );
    }
    mb_box(
        mb, bx0 + 0.40f, 1.44f, zb - 0.54f, bx1 - 0.40f, 1.54f, zb - 0.28f, SWATCH_TIMBER_LIGHT, SWATCH_TIMBER_DARK, 0
    );
}

int stadium_build_architecture_mesh(MeshObject* out)
{
    MeshBuilder mb;
    mb_init(&mb);

    // Outfield low boards (back + side flanks up to the grandstand arms)
    add_board_wall_x(&mb, STADIUM_LEFT_WALL_X, STADIUM_RIGHT_WALL_X, STADIUM_BACK_BOARD_Z, 14, 1);
    add_board_wall_z(&mb, STADIUM_LEFT_WALL_X, STADIUM_BACK_BOARD_Z, STADIUM_WING_MIN_Z, 8, -1);
    add_board_wall_z(&mb, STADIUM_RIGHT_WALL_X, STADIUM_BACK_BOARD_Z, STADIUM_WING_MIN_Z, 8, 1);

    // Intimate horseshoe grandstand: left wing, right wing, angled corners, open-back roofed main stand
    const float corner_yaw =
        atan2f(STADIUM_MAIN_FRONT_Z - STADIUM_WING_MAX_Z, STADIUM_RIGHT_WALL_X - STADIUM_MAIN_MAX_X);
    add_wing_stand(&mb, STADIUM_LEFT_WALL_X, -1.0f, STADIUM_WING_MIN_Z, STADIUM_WING_MAX_Z);
    add_wing_stand(&mb, STADIUM_RIGHT_WALL_X, 1.0f, STADIUM_WING_MIN_Z, STADIUM_WING_MAX_Z);
    add_corner_stand(&mb, -STADIUM_CORNER_CX, STADIUM_CORNER_CZ, -corner_yaw);
    add_corner_stand(&mb, STADIUM_CORNER_CX, STADIUM_CORNER_CZ, corner_yaw);
    add_main_roofed_stand(&mb);

    // Timber miter piers closing the outer joints cleanly between main stand, corners, and wing stands.
    const float joint_h = STADIUM_BASE_Y + (float)(STADIUM_TIER_COUNT - 1) * STADIUM_ROW_RISE + 1.05f;
    mb_box(&mb, -32.2f, 0.0f, 25.0f, -26.5f, joint_h, 29.9f, SWATCH_TIMBER_DARK, SWATCH_TIMBER_LIGHT, 1);
    mb_box(&mb, 26.5f, 0.0f, 25.0f, 32.2f, joint_h, 29.9f, SWATCH_TIMBER_DARK, SWATCH_TIMBER_LIGHT, 1);
    mb_box(&mb, -59.7f, 0.0f, 7.2f, -53.2f, joint_h, 13.5f, SWATCH_TIMBER_DARK, SWATCH_TIMBER_LIGHT, 1);
    mb_box(&mb, 53.2f, 0.0f, 7.2f, 59.7f, joint_h, 13.5f, SWATCH_TIMBER_DARK, SWATCH_TIMBER_LIGHT, 1);

    // Home & away weathered-timber roofed team dugouts (vaihtoaitiot) behind home
    add_team_dugout(&mb, -STADIUM_BENCH_X);
    add_team_dugout(&mb, STADIUM_BENCH_X);

    // Far-end scoreboard frame & single white Finnish flagpole
    add_scoreboard_and_flagpole(&mb);

    return mb_finish(&mb, out);
}

int stadium_build_shadow_casters_mesh(MeshObject* out)
{
    MeshBuilder mb;
    mb_init(&mb);

    // Keep shadow casters focused on local ballpark landmarks so shadows stay crisp & realistic on grass.
    add_board_wall_x(&mb, STADIUM_LEFT_WALL_X, STADIUM_RIGHT_WALL_X, STADIUM_BACK_BOARD_Z, 14, 1);
    add_board_wall_z(&mb, STADIUM_LEFT_WALL_X, STADIUM_BACK_BOARD_Z, STADIUM_WING_MIN_Z, 8, -1);
    add_board_wall_z(&mb, STADIUM_RIGHT_WALL_X, STADIUM_BACK_BOARD_Z, STADIUM_WING_MIN_Z, 8, 1);
    add_team_dugout(&mb, -STADIUM_BENCH_X);
    add_team_dugout(&mb, STADIUM_BENCH_X);
    add_scoreboard_and_flagpole(&mb);

    return mb_finish(&mb, out);
}

// ---------- 4. Finnish Countryside: Pines, Silver Birches, Shimmering Lake, Wooden Church ----------

static void add_pine_tree(MeshBuilder* mb, float x, float y0, float z, float scale, float twist)
{
    float trunk_h = 3.2f * scale;
    mb_cylinder(mb, x, y0, y0 + trunk_h, z, 0.42f * scale, 0.28f * scale, 5, twist, SWATCH_PINE_BARK, 0);

    // Three stacked faceted conifer cones
    mb_cylinder(
        mb, x, y0 + trunk_h * 0.72f, y0 + trunk_h * 0.72f + 5.2f * scale, z, 3.1f * scale, 0.0f, 6, twist,
        SWATCH_PINE_DARK, 0
    );
    mb_cylinder(
        mb, x, y0 + trunk_h * 0.72f + 3.0f * scale, y0 + trunk_h * 0.72f + 7.6f * scale, z, 2.45f * scale, 0.0f, 6,
        twist + 0.5f, SWATCH_PINE_MID, 0
    );
    mb_cylinder(
        mb, x, y0 + trunk_h * 0.72f + 5.4f * scale, y0 + trunk_h * 0.72f + 9.4f * scale, z, 1.65f * scale, 0.0f, 6,
        twist + 1.0f, SWATCH_PINE_DARK, 0
    );
}

static void add_birch_lobe(
    MeshBuilder* mb, float x, float cy, float z, float r, float h, float twist, StadiumSwatch lower_sw,
    StadiumSwatch upper_sw
)
{
    // Soft, closed 4-band rounded leaf puff (7-sided so it reads organic rather than gem-faceted).
    mb_cylinder(mb, x, cy - 0.50f * h, cy - 0.22f * h, z, 0.24f * r, 0.90f * r, 7, twist, lower_sw, 0);
    mb_cylinder(mb, x, cy - 0.22f * h, cy + 0.12f * h, z, 0.90f * r, 1.00f * r, 7, twist, lower_sw, 0);
    mb_cylinder(mb, x, cy + 0.12f * h, cy + 0.36f * h, z, 1.00f * r, 0.68f * r, 7, twist, upper_sw, 0);
    mb_cylinder(mb, x, cy + 0.36f * h, cy + 0.52f * h, z, 0.68f * r, 0.0f, 7, twist, upper_sw, 0);
}

static void add_birch_tree(MeshBuilder* mb, float x, float y0, float z, float scale, float twist)
{
    // Slender white Finnish silver birch trunk + airy 2-lobe organic foliage silhouette.
    float trunk_h = 5.4f * scale;
    mb_cylinder(mb, x, y0, y0 + trunk_h, z, 0.27f * scale, 0.14f * scale, 5, twist, SWATCH_BIRCH_BARK, 0);

    float cy = y0 + trunk_h + 1.0f * scale;
    add_birch_lobe(mb, x, cy, z, 2.35f * scale, 4.9f * scale, twist, SWATCH_BIRCH_LEAF_MID, SWATCH_BIRCH_LEAF_BRIGHT);

    // Gentle asymmetric upper-side foliage lobe gives each silver birch a natural Nordic outline.
    float ox = cosf(twist) * 1.10f * scale;
    float oz = sinf(twist) * 0.90f * scale;
    add_birch_lobe(
        mb, x + ox, cy + 1.35f * scale, z + oz, 1.65f * scale, 3.6f * scale, twist + 0.45f, SWATCH_BIRCH_LEAF_MID,
        SWATCH_BIRCH_LEAF_BRIGHT
    );
}

static void add_finnish_church(MeshBuilder* mb, float cx, float y0, float cz)
{
    // Inspired by Alajärven Gabrielin kirkko (Carl Ludvig Engel, 1836):
    // a white neoclassical wooden cruciform church (pyörökeskeinen ristikirkko) crowned by a central
    // round drum, dark tarred-shingle cupola dome, white lantern, and golden cross — paired with a
    // separate detached Ostrobothnian wooden kellotapuli (bell tower) standing quietly beside it.

    const float nave_top = y0 + 7.6f;
    const float ridge_y = nave_top + 3.0f;
    float u0, v0, u1, v1;
    stadium_swatch_uv(SWATCH_CHURCH_WALL, &u0, &v0, &u1, &v1);

    // Stone foundation plinth under the cruciform church
    mb_box(
        mb, cx - 10.6f, y0 - 1.5f, cz - 5.1f, cx + 10.6f, y0 + 0.9f, cz + 5.1f, SWATCH_CHURCH_TRIM, SWATCH_CHURCH_TRIM,
        1
    );
    mb_box(
        mb, cx - 5.1f, y0 - 1.5f, cz - 9.4f, cx + 5.1f, y0 + 0.9f, cz + 9.4f, SWATCH_CHURCH_TRIM, SWATCH_CHURCH_TRIM, 1
    );

    // Symmetrical white wooden cross arms (East-West nave + North-South transept)
    mb_box(
        mb, cx - 10.1f, y0 + 0.9f, cz - 4.6f, cx + 10.1f, nave_top, cz + 4.6f, SWATCH_CHURCH_WALL, SWATCH_CHURCH_WALL, 1
    );
    mb_box(
        mb, cx - 4.6f, y0 + 0.9f, cz - 8.8f, cx + 4.6f, nave_top, cz + 8.8f, SWATCH_CHURCH_WALL, SWATCH_CHURCH_WALL, 1
    );

    // Neoclassical cornice band and corner pilasters
    mb_box(
        mb, cx - 10.4f, nave_top - 0.35f, cz - 4.85f, cx + 10.4f, nave_top + 0.10f, cz + 4.85f, SWATCH_CHURCH_TRIM,
        SWATCH_CHURCH_TRIM, 0
    );
    mb_box(
        mb, cx - 4.85f, nave_top - 0.35f, cz - 9.1f, cx + 4.85f, nave_top + 0.10f, cz + 9.1f, SWATCH_CHURCH_TRIM,
        SWATCH_CHURCH_TRIM, 0
    );

    // Tall neoclassical multipane windows across the front (+Z) facades
    static const float WIN_X[4] = {-7.4f, -2.0f, 2.0f, 7.4f};
    for (int i = 0; i < 4; i++) {
        float wz = (fabsf(WIN_X[i]) < 4.0f) ? (cz + 8.84f) : (cz + 4.64f);
        mb_quad_swatch(
            mb, (Vector3D){cx + WIN_X[i] - 0.85f, y0 + 6.2f, wz}, (Vector3D){cx + WIN_X[i] - 0.85f, y0 + 2.3f, wz},
            (Vector3D){cx + WIN_X[i] + 0.85f, y0 + 2.3f, wz}, (Vector3D){cx + WIN_X[i] + 0.85f, y0 + 6.2f, wz},
            SWATCH_CHURCH_WINDOW
        );
    }

    // Pitched dark tarred-shingle roofs over East-West nave arms
    Vector3D rl = {cx - 10.6f, ridge_y, cz};
    Vector3D rr = {cx + 10.6f, ridge_y, cz};
    Vector3D fl = {cx - 10.6f, nave_top - 0.15f, cz + 5.15f};
    Vector3D fr = {cx + 10.6f, nave_top - 0.15f, cz + 5.15f};
    Vector3D bl = {cx - 10.6f, nave_top - 0.15f, cz - 5.15f};
    Vector3D br = {cx + 10.6f, nave_top - 0.15f, cz - 5.15f};
    mb_quad_swatch(mb, rl, fl, fr, rr, SWATCH_CHURCH_ROOF);
    mb_quad_swatch(mb, rr, br, bl, rl, SWATCH_CHURCH_ROOF);
    mb_tri(mb, rl, bl, fl, (u0 + u1) * 0.5f, v1, u0, v0, u1, v0);
    mb_tri(mb, rr, fr, br, (u0 + u1) * 0.5f, v1, u0, v0, u1, v0);

    // Pitched dark tarred-shingle roof over front/rear transept arms + classical white pediment facing the lake
    Vector3D t_f = {cx, ridge_y, cz + 9.3f};
    Vector3D t_b = {cx, ridge_y, cz - 9.3f};
    Vector3D t_fl = {cx - 5.15f, nave_top - 0.15f, cz + 9.3f};
    Vector3D t_fr = {cx + 5.15f, nave_top - 0.15f, cz + 9.3f};
    Vector3D t_bl = {cx - 5.15f, nave_top - 0.15f, cz - 9.3f};
    Vector3D t_br = {cx + 5.15f, nave_top - 0.15f, cz - 9.3f};
    mb_quad_swatch(mb, t_b, t_bl, t_fl, t_f, SWATCH_CHURCH_ROOF);
    mb_quad_swatch(mb, t_f, t_fr, t_br, t_b, SWATCH_CHURCH_ROOF);
    mb_tri(mb, t_f, t_fl, t_fr, (u0 + u1) * 0.5f, v1, u0, v0, u1, v0);

    // Central Engel-style round white wooden drum (pyörökeskus) + dark-shingle domed cupola + white lantern
    const float drum_y0 = nave_top + 0.5f;
    const float drum_y1 = drum_y0 + 4.4f;
    mb_cylinder(mb, cx, drum_y0, drum_y1, cz, 5.45f, 5.45f, 12, 0.26f, SWATCH_CHURCH_WALL, 0);
    // Classical drum cornice ring
    mb_cylinder(mb, cx, drum_y1 - 0.35f, drum_y1 + 0.20f, cz, 5.85f, 5.85f, 12, 0.26f, SWATCH_CHURCH_TRIM, 1);
    // Drum windows facing the lake/field
    for (int i = -1; i <= 1; i++) {
        float ang = 0.5f * STADIUM_PI + (float)i * 0.48f;
        float wx = cx + cosf(ang) * 5.48f;
        float wz = cz + sinf(ang) * 5.48f;
        float tx = -sinf(ang) * 0.65f;
        float tz = cosf(ang) * 0.65f;
        mb_quad_swatch(
            mb, (Vector3D){wx - tx, drum_y0 + 3.4f, wz - tz}, (Vector3D){wx - tx, drum_y0 + 1.3f, wz - tz},
            (Vector3D){wx + tx, drum_y0 + 1.3f, wz + tz}, (Vector3D){wx + tx, drum_y0 + 3.4f, wz + tz},
            SWATCH_CHURCH_WINDOW
        );
    }

    // Graceful 3-stage dark tarred-shingle cupola dome (kupoli)
    const float dome_y0 = drum_y1 + 0.15f;
    mb_cylinder(mb, cx, dome_y0, dome_y0 + 2.3f, cz, 5.65f, 4.65f, 12, 0.26f, SWATCH_CHURCH_ROOF, 0);
    mb_cylinder(mb, cx, dome_y0 + 2.3f, dome_y0 + 4.4f, cz, 4.65f, 2.85f, 12, 0.26f, SWATCH_CHURCH_ROOF, 0);
    mb_cylinder(mb, cx, dome_y0 + 4.4f, dome_y0 + 5.6f, cz, 2.85f, 1.55f, 12, 0.26f, SWATCH_CHURCH_ROOF, 1);

    // White octagonal roof lantern (kattolyhty) + cupola cap + golden cross
    const float lan_y0 = dome_y0 + 5.5f;
    mb_cylinder(mb, cx, lan_y0, lan_y0 + 2.8f, cz, 1.50f, 1.45f, 8, 0.39f, SWATCH_CHURCH_WALL, 0);
    mb_cylinder(mb, cx, lan_y0 + 2.8f, lan_y0 + 4.4f, cz, 1.75f, 0.0f, 8, 0.39f, SWATCH_CHURCH_ROOF, 0);
    mb_box(
        mb, cx - 0.16f, lan_y0 + 4.1f, cz - 0.16f, cx + 0.16f, lan_y0 + 7.2f, cz + 0.16f, SWATCH_GOLD_FINIAL,
        SWATCH_GOLD_FINIAL, 0
    );
    mb_box(
        mb, cx - 1.05f, lan_y0 + 5.8f, cz - 0.16f, cx + 1.05f, lan_y0 + 6.18f, cz + 0.16f, SWATCH_GOLD_FINIAL,
        SWATCH_GOLD_FINIAL, 0
    );

    // Detached Ostrobothnian wooden kellotapuli (bell tower) standing beside the church
    const float tx = cx - 15.8f;
    const float tz = cz + 3.5f;
    mb_box(
        mb, tx - 3.6f, y0 - 1.5f, tz - 3.6f, tx + 3.6f, y0 + 0.8f, tz + 3.6f, SWATCH_CHURCH_TRIM, SWATCH_CHURCH_TRIM, 1
    );
    // Lower white timber stage + dark shingle skirt eaves
    mb_box(
        mb, tx - 3.2f, y0 + 0.8f, tz - 3.2f, tx + 3.2f, y0 + 8.0f, tz + 3.2f, SWATCH_CHURCH_ROOF, SWATCH_CHURCH_WALL, 1
    );
    mb_cylinder(mb, tx, y0 + 7.6f, y0 + 9.2f, tz, 4.65f, 3.20f, 4, 0.7854f, SWATCH_CHURCH_ROOF, 1);
    // Upper white belfry stage with dark louver opening facing the lake/field
    mb_box(
        mb, tx - 2.35f, y0 + 9.0f, tz - 2.35f, tx + 2.35f, y0 + 14.2f, tz + 2.35f, SWATCH_CHURCH_ROOF,
        SWATCH_CHURCH_WALL, 1
    );
    mb_quad_swatch(
        mb, (Vector3D){tx - 0.90f, y0 + 13.0f, tz + 2.39f}, (Vector3D){tx - 0.90f, y0 + 10.2f, tz + 2.39f},
        (Vector3D){tx + 0.90f, y0 + 10.2f, tz + 2.39f}, (Vector3D){tx + 0.90f, y0 + 13.0f, tz + 2.39f},
        SWATCH_CHURCH_ROOF
    );
    mb_box(
        mb, tx - 2.75f, y0 + 14.0f, tz - 2.75f, tx + 2.75f, y0 + 14.55f, tz + 2.75f, SWATCH_CHURCH_ROOF,
        SWATCH_CHURCH_TRIM, 0
    );
    // Stepped dark-shingle tapuli cupola. The church carries the cross; its bell tower carries a tuuliviiri, as the
    // Ostrobothnian tapulit do: a tall iron rod with a gilded orb on it and a gilded flag vane near its tip.
    mb_cylinder(mb, tx, y0 + 14.5f, y0 + 16.9f, tz, 2.75f, 1.85f, 8, 0.39f, SWATCH_CHURCH_ROOF, 0);
    mb_cylinder(mb, tx, y0 + 16.9f, y0 + 20.8f, tz, 1.85f, 0.0f, 8, 0.39f, SWATCH_CHURCH_ROOF, 0);
    mb_box(
        mb, tx - 0.10f, y0 + 20.5f, tz - 0.10f, tx + 0.10f, y0 + 25.6f, tz + 0.10f, SWATCH_STEEL_DARK,
        SWATCH_STEEL_DARK, 0
    );
    mb_cylinder(mb, tx, y0 + 21.9f, y0 + 22.6f, tz, 0.40f, 0.40f, 8, 0.39f, SWATCH_GOLD_FINIAL, 1);
    mb_box(
        mb, tx + 0.10f, y0 + 23.9f, tz - 0.06f, tx + 1.55f, y0 + 24.8f, tz + 0.06f, SWATCH_GOLD_FINIAL,
        SWATCH_GOLD_FINIAL, 0
    );
    mb_cylinder(mb, tx, y0 + 25.6f, y0 + 26.0f, tz, 0.20f, 0.0f, 6, 0.0f, SWATCH_GOLD_FINIAL, 0);
}

static void lake_profile_at(float u, float* out_x, float* out_near_z, float* out_far_z, float* out_knoll_y)
{
    const float cx = 54.0f;
    const float rx = 82.0f;
    float x = cx + u * rx;
    float cap = (fabsf(u) >= 1.0f) ? 0.0f : powf(1.0f - u * u, 0.36f);
    float mid_z = -168.0f - 2.4f * sinf(u * 2.5f);
    float half_z = (27.5f + 2.8f * sinf(u * 4.8f + 0.7f)) * cap;

    // Smooth grassy church knoll across x in [6, 110], tapering gently down to meadow level on both flanks.
    float knoll_t = 1.0f;
    if (x < 6.0f) {
        knoll_t = (x - (cx - rx)) / (6.0f - (cx - rx));
    } else if (x > 110.0f) {
        knoll_t = ((cx + rx) - x) / ((cx + rx) - 110.0f);
    }
    if (knoll_t < 0.0f) knoll_t = 0.0f;
    if (knoll_t > 1.0f) knoll_t = 1.0f;
    float smooth = knoll_t * knoll_t * (3.0f - 2.0f * knoll_t);

    *out_x = x;
    *out_near_z = mid_z + half_z;
    *out_far_z = mid_z - half_z;
    *out_knoll_y = -0.15f + smooth * 2.40f;
}

static void add_organic_lake_and_knoll(MeshBuilder* mb)
{
    // Curved Finnish lake cove nestled inside sloping grassy banks, plus a gentle far-shore knoll
    // carrying the Alajärvi-inspired wooden church & kellotapuli with zero hard rectangular seams.
    enum { LAKE_SEGS = 16 };
    float xs[LAKE_SEGS + 1];
    float zn[LAKE_SEGS + 1];
    float zf[LAKE_SEGS + 1];
    float ky[LAKE_SEGS + 1];
    float yn[LAKE_SEGS + 1];
    float yf[LAKE_SEGS + 1];

    for (int i = 0; i <= LAKE_SEGS; i++) {
        float u = -1.0f + 2.0f * (float)i / (float)LAKE_SEGS;
        lake_profile_at(u, &xs[i], &zn[i], &zf[i], &ky[i]);
        yn[i] = (i == 0 || i == LAKE_SEGS) ? 1.55f : 1.15f;
        yf[i] = (i == 0 || i == LAKE_SEGS) ? 1.55f : 1.95f;
    }

    float lu0, lv0, lu1, lv1;
    stadium_swatch_uv(SWATCH_LAKE_WATER, &lu0, &lv0, &lu1, &lv1);
    float su0, sv0, su1, sv1;
    stadium_swatch_uv(SWATCH_SHORE_GRASS, &su0, &sv0, &su1, &sv1);

    for (int i = 0; i < LAKE_SEGS; i++) {
        Vector3D na = {xs[i], yn[i], zn[i]};
        Vector3D nb = {xs[i + 1], yn[i + 1], zn[i + 1]};
        Vector3D fa = {xs[i], yf[i], zf[i]};
        Vector3D fb = {xs[i + 1], yf[i + 1], zf[i + 1]};

        // 1. Curved water surface (triangles at rounded cove tips so every face has a valid non-zero normal)
        if (i == 0) {
            mb_tri(mb, na, nb, fb, lu0, (lv0 + lv1) * 0.5f, lu1, lv0, lu1, lv1);
        } else if (i == LAKE_SEGS - 1) {
            mb_tri(mb, fa, na, nb, lu0, lv1, lu0, lv0, lu1, (lv0 + lv1) * 0.5f);
        } else {
            mb_quad_swatch(mb, fa, na, nb, fb, SWATCH_LAKE_WATER);
        }

        // 2. Near-shore grassy bank sloping gently from water edge down beneath the y=0 meadow grass
        Vector3D no_a = {xs[i], -0.15f, zn[i] + 15.0f};
        Vector3D no_b = {xs[i + 1], -0.15f, zn[i + 1] + 15.0f};
        mb_quad_swatch(mb, na, no_a, no_b, nb, SWATCH_SHORE_GRASS);

        // 3. Far-shore soft church knoll: shoreline rise -> church & grove plateau -> back meadow slope
        Vector3D p1a = {xs[i], ky[i], zf[i] - 6.0f};
        Vector3D p1b = {xs[i + 1], ky[i + 1], zf[i + 1] - 6.0f};
        Vector3D p2a = {xs[i], ky[i], zf[i] - 22.0f};
        Vector3D p2b = {xs[i + 1], ky[i + 1], zf[i + 1] - 22.0f};
        Vector3D p3a = {xs[i], -0.15f, zf[i] - 44.0f};
        Vector3D p3b = {xs[i + 1], -0.15f, zf[i + 1] - 44.0f};
        mb_quad_swatch(mb, p1a, fa, fb, p1b, SWATCH_SHORE_GRASS);
        mb_quad_swatch(mb, p2a, p1a, p1b, p2b, SWATCH_SHORE_GRASS);
        mb_quad_swatch(mb, p3a, p2a, p2b, p3b, SWATCH_SHORE_GRASS);
    }

    // Wrap the left and right rounded cove tips with gentle sloped grassy banks down beneath y=0.
    Vector3D l_tip = {xs[0], yn[0], zn[0]};
    Vector3D l_out = {xs[0] - 16.0f, -0.15f, zn[0]};
    Vector3D l_near = {xs[0], -0.15f, zn[0] + 15.0f};
    Vector3D l_far = {xs[0], ky[0], zf[0] - 6.0f};
    mb_tri(mb, l_tip, l_out, l_near, su1, sv1, su0, sv0, su1, sv0);
    mb_tri(mb, l_tip, l_far, l_out, su1, sv0, su1, sv1, su0, sv0);

    Vector3D r_tip = {xs[LAKE_SEGS], yn[LAKE_SEGS], zn[LAKE_SEGS]};
    Vector3D r_out = {xs[LAKE_SEGS] + 16.0f, -0.15f, zn[LAKE_SEGS]};
    Vector3D r_near = {xs[LAKE_SEGS], -0.15f, zn[LAKE_SEGS] + 15.0f};
    Vector3D r_far = {xs[LAKE_SEGS], ky[LAKE_SEGS], zf[LAKE_SEGS] - 6.0f};
    mb_tri(mb, r_tip, r_near, r_out, su0, sv1, su0, sv0, su1, sv0);
    mb_tri(mb, r_tip, r_out, r_far, su0, sv0, su1, sv0, su0, sv1);
}

static void add_horizon_ring(MeshBuilder* mb)
{
    // Full 360-degree gentle undulating Finnish forested hill ridge so no camera angle — batting,
    // side wings, or looking back behind home — ever sees a bare flat edge dropping into the sky.
    const int segs = 48;
    const float cx = 0.0f;
    const float cz = -48.0f;
    const float rx_in = 232.0f;
    const float rz_in = 186.0f;
    const float rx_out = 292.0f;
    const float rz_out = 234.0f;

    for (int i = 0; i < segs; i++) {
        int next = (i + 1) % segs;
        float a0 = (STADIUM_TAU * (float)i) / (float)segs;
        float a1 = (STADIUM_TAU * (float)next) / (float)segs;

        float ix0 = cx + cosf(a0) * rx_in;
        float iz0 = cz + sinf(a0) * rz_in;
        float ix1 = cx + cosf(a1) * rx_in;
        float iz1 = cz + sinf(a1) * rz_in;

        float ox0 = cx + cosf(a0) * rx_out;
        float oz0 = cz + sinf(a0) * rz_out;
        float ox1 = cx + cosf(a1) * rx_out;
        float oz1 = cz + sinf(a1) * rz_out;

        float h0 = 9.0f + 2.8f * sinf(a0 * 5.0f + 0.6f) + 1.6f * cosf(a0 * 11.0f - 0.4f) + 0.9f * sinf(a0 * 17.0f);
        float h1 = 9.0f + 2.8f * sinf(a1 * 5.0f + 0.6f) + 1.6f * cosf(a1 * 11.0f - 0.4f) + 0.9f * sinf(a1 * 17.0f);
        // Dip gently behind the lake so the Alajärvi church cupola & tapuli cross stand tall against the sky.
        if (ox0 > 10.0f && ox0 < 105.0f && oz0 < -180.0f) h0 *= 0.58f;
        if (ox1 > 10.0f && ox1 < 105.0f && oz1 < -180.0f) h1 *= 0.58f;

        mb_quad_swatch(
            mb, (Vector3D){ox0, h0, oz0}, (Vector3D){ix0, -0.15f, iz0}, (Vector3D){ix1, -0.15f, iz1},
            (Vector3D){ox1, h1, oz1}, SWATCH_DISTANT_HILL
        );
    }
}

static float country_road_z(float x)
{
    float u = x / 236.0f;
    return 47.5f - 28.0f * (u * u) - 10.0f * u * (1.0f - 0.5f * fabsf(u));
}

static void add_country_road(MeshBuilder* mb)
{
    // Quiet pale Finnish gravel country road (hiekkatie) winding behind the main stand and out past
    // the left and right pines toward the horizon, with soft grassy verges and a short ballpark entrance apron.
    const int segs = 24;
    const float x_min = -236.0f;
    const float x_max = 236.0f;
    const float half_w = 2.8f;
    const float verge_w = 1.6f;
    const float road_y = 0.05f;

    for (int i = 0; i < segs; i++) {
        float xa = x_min + (x_max - x_min) * (float)i / (float)segs;
        float xb = x_min + (x_max - x_min) * (float)(i + 1) / (float)segs;
        float za = country_road_z(xa);
        float zb = country_road_z(xb);

        // Center crushed-gravel carriageway
        mb_quad_swatch(
            mb, (Vector3D){xa, road_y, za - half_w}, (Vector3D){xa, road_y, za + half_w},
            (Vector3D){xb, road_y, zb + half_w}, (Vector3D){xb, road_y, zb - half_w}, SWATCH_ROAD_GRAVEL
        );
        // North (-Z) and South (+Z) roadside grassy verges dipping smoothly beneath y=0
        mb_quad_swatch(
            mb, (Vector3D){xa, -0.02f, za - half_w - verge_w}, (Vector3D){xa, road_y, za - half_w},
            (Vector3D){xb, road_y, zb - half_w}, (Vector3D){xb, -0.02f, zb - half_w - verge_w}, SWATCH_ROAD_VERGE
        );
        mb_quad_swatch(
            mb, (Vector3D){xa, road_y, za + half_w}, (Vector3D){xa, -0.02f, za + half_w + verge_w},
            (Vector3D){xb, -0.02f, zb + half_w + verge_w}, (Vector3D){xb, road_y, zb + half_w}, SWATCH_ROAD_VERGE
        );
    }

    // Short gravel entrance path connecting the back of the main stand to the country lane
    const float ap_y = 0.045f;
    mb_quad_swatch(
        mb, (Vector3D){-7.5f, ap_y, 30.5f}, (Vector3D){-7.5f, ap_y, 45.2f}, (Vector3D){7.5f, ap_y, 45.2f},
        (Vector3D){7.5f, ap_y, 30.5f}, SWATCH_ROAD_GRAVEL
    );
}

int stadium_build_landscape_mesh(MeshObject* out)
{
    MeshBuilder mb;
    mb_init(&mb);

    // 1. Naturally curved Finnish lake, sloping grassy shoreline banks, and far church knoll
    add_organic_lake_and_knoll(&mb);

    // 2. Full 360-degree rolling Nordic forested horizon hills
    add_horizon_ring(&mb);

    // 3. Quiet Finnish gravel country road passing behind the main stand
    add_country_road(&mb);

    // 4. Alajärvi-inspired white wooden parish church + detached kellotapuli on the far knoll
    add_finnish_church(&mb, STADIUM_CHURCH_X, 2.25f, STADIUM_CHURCH_Z);

    // 5. Dry-land Finnish pine & silver birch forest (every tree guaranteed clear of lake & ballpark)
    StadiumTree trees[STADIUM_MAX_TREES];
    int tree_count = stadium_layout_generate_trees(trees, STADIUM_MAX_TREES);
    for (int i = 0; i < tree_count; i++) {
        if (trees[i].is_birch) {
            add_birch_tree(&mb, trees[i].x, trees[i].y, trees[i].z, trees[i].scale, trees[i].twist);
        } else {
            add_pine_tree(&mb, trees[i].x, trees[i].y, trees[i].z, trees[i].scale, trees[i].twist);
        }
    }

    return mb_finish(&mb, out);
}

// ---------- 5. Dynamic Scoreboard Face & Fluttering Finnish Flag ----------

int stadium_build_scoreboard_face_mesh(MeshObject* out)
{
    MeshBuilder mb;
    mb_init(&mb);

    const float hw = STADIUM_SCOREBOARD_WIDTH * 0.5f;
    const float x0 = STADIUM_SCOREBOARD_X - hw;
    const float x1 = STADIUM_SCOREBOARD_X + hw;
    const float y0 = STADIUM_SCOREBOARD_BOTTOM_Y + 0.25f;
    const float y1 = STADIUM_SCOREBOARD_BOTTOM_Y + STADIUM_SCOREBOARD_HEIGHT - 0.25f;
    const float z = STADIUM_SCOREBOARD_Z + 0.55f;

    mb_quad_uv(
        &mb, (Vector3D){x0, y1, z}, (Vector3D){x0, y0, z}, (Vector3D){x1, y0, z}, (Vector3D){x1, y1, z}, 0.0f, 0.0f,
        1.0f, 1.0f
    );
    return mb_finish(&mb, out);
}

int stadium_build_flag_mesh(MeshObject* out)
{
    if (out == NULL) return -1;

    const float x0 = STADIUM_FLAGPOLE_X + 0.10f;
    const float y1 = STADIUM_FLAGPOLE_HEIGHT - 0.25f;
    const float flag_w = 4.3f;
    const float flag_h = 2.60f;
    const float y0 = y1 - flag_h;
    const float z0 = STADIUM_FLAGPOLE_Z;

    MeshBuilder mb;
    mb_init(&mb);

    // 4-segment softly billowing ribbon extending +X in the summer evening breeze (double-sided).
    const int segs = 4;
    for (int i = 0; i < segs; i++) {
        float u0 = (float)i / (float)segs;
        float u1 = (float)(i + 1) / (float)segs;
        float xa = x0 + u0 * flag_w;
        float xb = x0 + u1 * flag_w;
        float za = z0 + sinf(u0 * 3.8f + 0.8f) * 0.36f * u0;
        float zb = z0 + sinf(u1 * 3.8f + 0.8f) * 0.36f * u1;
        float drop_a = u0 * 0.13f;
        float drop_b = u1 * 0.13f;

        Vector3D tl = {xa, y1 - drop_a, za};
        Vector3D bl = {xa, y0 - drop_a, za};
        Vector3D br = {xb, y0 - drop_b, zb};
        Vector3D tr = {xb, y1 - drop_b, zb};
        // Front (+Z) and back (-Z) faces
        mb_quad_uv(&mb, tl, bl, br, tr, u0, 0.0f, u1, 1.0f);
        mb_quad_uv(&mb, tr, br, bl, tl, u1, 0.0f, u0, 1.0f);
    }

    return mb_finish(&mb, out);
}

// ---------- 6. Single-Draw-Call Living Crowd Vertex Builder ----------

typedef struct {
    RenderCrowdVertex* verts;
    int count;
    int cap;
    int oom;
} CrowdBuilder;

static void cb_push_tri(
    CrowdBuilder* cb, Vector3D a, Vector3D b, Vector3D c, const float col[3], float seed, float part, float alleg,
    float role
)
{
    if (cb->oom) return;
    if (cb->count + 3 > cb->cap) {
        int new_cap = (cb->cap == 0) ? 1024 : cb->cap * 2;
        while (new_cap < cb->count + 3) {
            new_cap *= 2;
        }
        RenderCrowdVertex* nv = (RenderCrowdVertex*)realloc(cb->verts, (size_t)new_cap * sizeof(RenderCrowdVertex));
        if (!nv) {
            cb->oom = 1;
            return;
        }
        cb->verts = nv;
        cb->cap = new_cap;
    }

    Vector3D n = vec_norm(vec_cross(vec_sub(b, a), vec_sub(c, a)));
    const Vector3D pts[3] = {a, b, c};
    for (int i = 0; i < 3; i++) {
        RenderCrowdVertex v;
        v.pos[0] = pts[i].x;
        v.pos[1] = pts[i].y;
        v.pos[2] = pts[i].z;
        v.normal[0] = n.x;
        v.normal[1] = n.y;
        v.normal[2] = n.z;
        v.color[0] = col[0];
        v.color[1] = col[1];
        v.color[2] = col[2];
        v.anim[0] = seed;
        v.anim[1] = part;
        v.anim[2] = alleg;
        v.anim[3] = role;
        cb->verts[cb->count++] = v;
    }
}

static void cb_box(
    CrowdBuilder* cb, Vector3D origin, float cos_y, float sin_y, float lx0, float ly0, float lz0, float lx1, float ly1,
    float lz1, const float col[3], float seed, float part, float alleg, float role
)
{
    Vector3D p000 = rot_y_pt(origin, lx0, ly0, lz0, cos_y, sin_y);
    Vector3D p100 = rot_y_pt(origin, lx1, ly0, lz0, cos_y, sin_y);
    Vector3D p101 = rot_y_pt(origin, lx1, ly0, lz1, cos_y, sin_y);
    Vector3D p001 = rot_y_pt(origin, lx0, ly0, lz1, cos_y, sin_y);
    Vector3D p010 = rot_y_pt(origin, lx0, ly1, lz0, cos_y, sin_y);
    Vector3D p110 = rot_y_pt(origin, lx1, ly1, lz0, cos_y, sin_y);
    Vector3D p111 = rot_y_pt(origin, lx1, ly1, lz1, cos_y, sin_y);
    Vector3D p011 = rot_y_pt(origin, lx0, ly1, lz1, cos_y, sin_y);

    // Top (+Y)
    cb_push_tri(cb, p010, p011, p111, col, seed, part, alleg, role);
    cb_push_tri(cb, p010, p111, p110, col, seed, part, alleg, role);
    // Front (+Z)
    cb_push_tri(cb, p011, p001, p101, col, seed, part, alleg, role);
    cb_push_tri(cb, p011, p101, p111, col, seed, part, alleg, role);
    // Back (-Z)
    cb_push_tri(cb, p110, p100, p000, col, seed, part, alleg, role);
    cb_push_tri(cb, p110, p000, p010, col, seed, part, alleg, role);
    // Left (-X)
    cb_push_tri(cb, p010, p000, p001, col, seed, part, alleg, role);
    cb_push_tri(cb, p010, p001, p011, col, seed, part, alleg, role);
    // Right (+X)
    cb_push_tri(cb, p111, p101, p100, col, seed, part, alleg, role);
    cb_push_tri(cb, p111, p100, p110, col, seed, part, alleg, role);
}

static void cb_cylinder(
    CrowdBuilder* cb, Vector3D origin, float cos_y, float sin_y, float lcx, float ly0, float ly1, float lcz, float rx0,
    float rz0, float rx1, float rz1, int sides, const float col[3], float seed, float part, float alleg, float role,
    int cap_top
)
{
    Vector3D top_c = rot_y_pt(origin, lcx, ly1, lcz, cos_y, sin_y);
    for (int i = 0; i < sides; i++) {
        int next = (i + 1) % sides;
        float a0 = (STADIUM_TAU * (float)i) / (float)sides;
        float a1 = (STADIUM_TAU * (float)next) / (float)sides;
        Vector3D b0 = rot_y_pt(origin, lcx + cosf(a1) * rx0, ly0, lcz + sinf(a1) * rz0, cos_y, sin_y);
        Vector3D b1 = rot_y_pt(origin, lcx + cosf(a0) * rx0, ly0, lcz + sinf(a0) * rz0, cos_y, sin_y);
        if (rx1 <= 1e-4f && rz1 <= 1e-4f) {
            cb_push_tri(cb, top_c, b0, b1, col, seed, part, alleg, role);
        } else {
            Vector3D t0 = rot_y_pt(origin, lcx + cosf(a1) * rx1, ly1, lcz + sinf(a1) * rz1, cos_y, sin_y);
            Vector3D t1 = rot_y_pt(origin, lcx + cosf(a0) * rx1, ly1, lcz + sinf(a0) * rz1, cos_y, sin_y);
            cb_push_tri(cb, t0, b0, b1, col, seed, part, alleg, role);
            cb_push_tri(cb, t0, b1, t1, col, seed, part, alleg, role);
            if (cap_top) {
                cb_push_tri(cb, top_c, t0, t1, col, seed, part, alleg, role);
            }
        }
    }
}

int stadium_build_crowd_vertices(
    const StadiumSeat* seats, int seat_count, RenderCrowdVertex** out_verts, int* out_vertex_count
)
{
    if (out_verts == NULL || out_vertex_count == NULL) return -1;
    *out_verts = NULL;
    *out_vertex_count = 0;
    if (seats == NULL || seat_count <= 0) return 0;

    static const float CASUAL_SHIRTS[6][3] = {
        {0.86f, 0.85f, 0.78f}, // summer cream
        {0.22f, 0.44f, 0.66f}, // denim blue
        {0.78f, 0.30f, 0.24f}, // warm Nordic red
        {0.28f, 0.52f, 0.34f}, // pine green
        {0.88f, 0.70f, 0.28f}, // ochre sweater
        {0.34f, 0.36f, 0.42f}, // charcoal hoodie
    };
    static const float SKIN_TONES[3][3] = {
        {0.93f, 0.77f, 0.65f},
        {0.88f, 0.70f, 0.58f},
        {0.95f, 0.81f, 0.70f},
    };
    static const float HAIR_TONES[4][3] = {
        {0.74f, 0.62f, 0.40f}, // Nordic blond
        {0.46f, 0.34f, 0.22f}, // warm brown
        {0.24f, 0.22f, 0.20f}, // dark brown
        {0.78f, 0.77f, 0.74f}, // silver-grey
    };
    static const float PANTS[3][3] = {
        {0.18f, 0.24f, 0.36f},
        {0.24f, 0.24f, 0.26f},
        {0.44f, 0.38f, 0.30f},
    };

    CrowdBuilder cb;
    memset(&cb, 0, sizeof(cb));

    for (int i = 0; i < seat_count; i++) {
        const StadiumSeat* s = &seats[i];
        float c = cosf(s->yaw_rad);
        float sn = sinf(s->yaw_rad);
        float alleg = (float)s->allegiance;
        float shirt_role = (float)s->shirt_role;
        int variant = (int)(s->seed * 997.0f);
        const float* casual_col = CASUAL_SHIRTS[variant % 6];
        const float* skin_col = SKIN_TONES[(variant / 6) % 3];
        const float* hair_col = HAIR_TONES[(variant / 11) % 4];
        const float* pants_col = PANTS[(variant / 18) % 3];
        float hv = 1.10f + (s->seed - 0.5f) * 0.16f;

        // Seated legs / lower body anchored to bench (part = 0.0)
        cb_box(
            &cb, s->position, c, sn, -0.37f, 0.0f, -0.33f, 0.37f, 0.46f * hv, 0.24f, pants_col, s->seed, 0.0f, alleg,
            0.0f
        );
        // Rounded wooden-peg torso (tapered 6-sided silhouette harmonizing with the 2013 Blender players)
        cb_cylinder(
            &cb, s->position, c, sn, 0.0f, 0.44f * hv, 1.18f * hv, 0.0f, 0.36f, 0.24f, 0.43f, 0.26f, 6, casual_col,
            s->seed, 0.5f, alleg, shirt_role, 1
        );
        // Rounded head (two-band tapered 6-gon)
        cb_cylinder(
            &cb, s->position, c, sn, 0.0f, 1.20f * hv, 1.56f * hv, 0.0f, 0.22f, 0.21f, 0.25f, 0.24f, 6, skin_col,
            s->seed, 0.5f, alleg, 0.0f, 0
        );
        cb_cylinder(
            &cb, s->position, c, sn, 0.0f, 1.56f * hv, 1.72f * hv, 0.0f, 0.25f, 0.24f, 0.14f, 0.13f, 6,
            ((variant & 1) == 0) ? casual_col : hair_col, s->seed, 0.5f, alleg,
            ((variant & 1) == 0 && shirt_role > 0.5f) ? shirt_role : 0.0f, 1
        );
        // Summer cap visor brim on ~50% of spectators
        if ((variant & 1) == 0) {
            float cap_role = (shirt_role > 0.5f) ? shirt_role : 0.0f;
            cb_box(
                &cb, s->position, c, sn, -0.22f, 1.56f * hv, -0.37f, 0.22f, 1.62f * hv, -0.16f, casual_col, s->seed,
                0.5f, alleg, cap_role
            );
        }
        // Rounded left arm (part = 1.0) and right arm (part = 2.0) — clap during taputus & shoot up on runs!
        cb_cylinder(
            &cb, s->position, c, sn, -0.49f, 0.56f * hv, 1.14f * hv, 0.0f, 0.11f, 0.11f, 0.12f, 0.12f, 5, casual_col,
            s->seed, 1.0f, alleg, shirt_role, 1
        );
        cb_cylinder(
            &cb, s->position, c, sn, 0.49f, 0.56f * hv, 1.14f * hv, 0.0f, 0.11f, 0.11f, 0.12f, 0.12f, 5, casual_col,
            s->seed, 2.0f, alleg, shirt_role, 1
        );
    }

    if (cb.oom) {
        free(cb.verts);
        return -1;
    }
    *out_verts = cb.verts;
    *out_vertex_count = cb.count;
    return 0;
}

// ---------- The championship trophy ----------

int stadium_build_trophy_mesh(MeshObject* out)
{
    MeshBuilder mb;
    mb_init(&mb);
    const Vector3D origin = {0.0f, 0.0f, 0.0f};
    const int sides = 14;

    // A two-tier dark timber plinth.
    mb_rot_box(&mb, origin, 0.42f, 0.00f, 0.22f, 0.42f, 0.0f, SWATCH_TIMBER_DARK, SWATCH_TIMBER_DARK);
    mb_rot_box(&mb, origin, 0.32f, 0.22f, 0.46f, 0.32f, 0.0f, SWATCH_TIMBER_LIGHT, SWATCH_TIMBER_DARK);

    // The gold cup, turned like a lathe: foot, stem, knop, and a bowl flaring to its rim.
    mb_cylinder(&mb, 0.0f, 0.46f, 0.52f, 0.0f, 0.22f, 0.16f, sides, 0.0f, SWATCH_GOLD_FINIAL, 1);
    mb_cylinder(&mb, 0.0f, 0.52f, 0.80f, 0.0f, 0.06f, 0.06f, sides, 0.0f, SWATCH_GOLD_FINIAL, 0);
    mb_cylinder(&mb, 0.0f, 0.80f, 0.86f, 0.0f, 0.06f, 0.11f, sides, 0.0f, SWATCH_GOLD_FINIAL, 0);
    mb_cylinder(&mb, 0.0f, 0.86f, 0.92f, 0.0f, 0.11f, 0.06f, sides, 0.0f, SWATCH_GOLD_FINIAL, 0);
    mb_cylinder(&mb, 0.0f, 0.92f, 1.02f, 0.0f, 0.06f, 0.20f, sides, 0.0f, SWATCH_GOLD_FINIAL, 0);
    mb_cylinder(&mb, 0.0f, 1.02f, 1.24f, 0.0f, 0.20f, 0.30f, sides, 0.0f, SWATCH_GOLD_FINIAL, 0);
    mb_cylinder(&mb, 0.0f, 1.24f, 1.36f, 0.0f, 0.30f, 0.33f, sides, 0.0f, SWATCH_GOLD_FINIAL, 1);

    // Two handles.
    for (int side = -1; side <= 1; side += 2) {
        const Vector3D at = {(float)side * 0.37f, 0.0f, 0.0f};
        mb_rot_box(&mb, at, 0.05f, 1.04f, 1.30f, 0.03f, 0.0f, SWATCH_GOLD_FINIAL, SWATCH_GOLD_FINIAL);
    }
    return mb_finish(&mb, out);
}
