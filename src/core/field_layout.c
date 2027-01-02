#include "field_layout.h"
#include "field.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

static void
add_arena_wall(ArenaGeometry* arena, float x0, float z0, float x1, float z1, float nx, float nz, float height)
{
    if (arena->wall_count >= ARENA_MAX_WALLS) return;
    float len = sqrtf(nx * nx + nz * nz);
    if (len < EPSILON) return;
    nx /= len;
    nz /= len;
    ArenaWall w;
    w.x0 = x0;
    w.z0 = z0;
    w.x1 = x1;
    w.z1 = z1;
    w.nx = nx;
    w.nz = nz;
    w.d = nx * x0 + nz * z0;
    w.height = height;
    arena->walls[arena->wall_count++] = w;
}

static void add_arena_aabb(ArenaGeometry* arena, float x0, float x1, float y0, float y1, float z0, float z1)
{
    if (arena->obstacle_count >= ARENA_MAX_OBSTACLES) return;
    ArenaBox b;
    b.cx = 0.5f * (x0 + x1);
    b.cz = 0.5f * (z0 + z1);
    b.hx = 0.5f * fabsf(x1 - x0);
    b.hz = 0.5f * fabsf(z1 - z0);
    b.min_y = y0;
    b.max_y = y1;
    b.cos_yaw = 1.0f;
    b.sin_yaw = 0.0f;
    arena->obstacles[arena->obstacle_count++] = b;
}

static void
add_arena_oriented_box(ArenaGeometry* arena, float cx, float cz, float hx, float hz, float y0, float y1, float yaw_rad)
{
    if (arena->obstacle_count >= ARENA_MAX_OBSTACLES) return;
    ArenaBox b;
    b.cx = cx;
    b.cz = cz;
    b.hx = hx;
    b.hz = hz;
    b.min_y = y0;
    b.max_y = y1;
    b.cos_yaw = cosf(yaw_rad);
    b.sin_yaw = sinf(yaw_rad);
    arena->obstacles[arena->obstacle_count++] = b;
}

static void add_corner_stand_steps(ArenaGeometry* arena, float cx, float cz, float yaw_rad, float half_len)
{
    // Three stepped tiers behind the angled horseshoe corner kick-wall (matches stadium_mesh.c).
    const float cos_y = cosf(yaw_rad);
    const float sin_y = sinf(yaw_rad);
    static const float STEPS[3][3] = {
        {1.75f, 1.30f, 1.95f},
        {4.35f, 1.30f, 3.25f},
        {6.90f, 1.25f, 4.55f},
    };
    for (int i = 0; i < 3; i++) {
        float lz = STEPS[i][0];
        float hz = STEPS[i][1];
        float top_y = STEPS[i][2];
        add_arena_oriented_box(arena, cx + lz * sin_y, cz + lz * cos_y, half_len, hz, 0.0f, top_y, yaw_rad);
    }
}

void field_init_arena(ArenaGeometry* arena)
{
    if (arena == NULL) return;
    memset(arena, 0, sizeof(*arena));

    const float lx = ARENA_LEFT_WALL_X;
    const float rx = ARENA_RIGHT_WALL_X;
    const float bz = ARENA_BACK_BOARD_Z;
    const float wmin_z = ARENA_WING_MIN_Z;
    const float wmax_z = ARENA_WING_MAX_Z;
    const float mmin_x = ARENA_MAIN_MIN_X;
    const float mmax_x = ARENA_MAIN_MAX_X;
    const float mfz = ARENA_MAIN_FRONT_Z;
    const float bh = ARENA_BOARD_HEIGHT;
    const float kh = ARENA_STAND_KICK_HEIGHT;

    // 8 convex perimeter walls matching the built Finnish horseshoe stadium:
    // low outfield wooden boards and grandstand front kick-walls.
    add_arena_wall(arena, lx, bz, rx, bz, 0.0f, -1.0f, bh);
    add_arena_wall(arena, rx, bz, rx, wmin_z, 1.0f, 0.0f, bh);
    add_arena_wall(arena, rx, wmin_z, rx, wmax_z, 1.0f, 0.0f, kh);
    add_arena_wall(arena, rx, wmax_z, mmax_x, mfz, mfz - wmax_z, rx - mmax_x, kh);
    add_arena_wall(arena, mmax_x, mfz, mmin_x, mfz, 0.0f, 1.0f, kh);
    add_arena_wall(arena, mmin_x, mfz, lx, wmax_z, -(mfz - wmax_z), mmin_x - lx, kh);
    add_arena_wall(arena, lx, wmax_z, lx, wmin_z, -1.0f, 0.0f, kh);
    add_arena_wall(arena, lx, wmin_z, lx, bz, -1.0f, 0.0f, bh);

    // Coarse outer obstacle boxes for over-the-fence ball bounces and clear-view checks (no trees).
    // Left wing grandstand: 3 stepped tiers behind x = ARENA_LEFT_WALL_X.
    add_arena_aabb(arena, lx - 3.05f, lx - 0.45f, 0.0f, 1.95f, wmin_z, wmax_z);
    add_arena_aabb(arena, lx - 5.65f, lx - 3.05f, 0.0f, 3.25f, wmin_z, wmax_z);
    add_arena_aabb(arena, lx - ARENA_STAND_DEPTH, lx - 5.65f, 0.0f, 4.55f, wmin_z, wmax_z);

    // Right wing grandstand: 3 stepped tiers behind x = ARENA_RIGHT_WALL_X.
    add_arena_aabb(arena, rx + 0.45f, rx + 3.05f, 0.0f, 1.95f, wmin_z, wmax_z);
    add_arena_aabb(arena, rx + 3.05f, rx + 5.65f, 0.0f, 3.25f, wmin_z, wmax_z);
    add_arena_aabb(arena, rx + 5.65f, rx + ARENA_STAND_DEPTH, 0.0f, 4.55f, wmin_z, wmax_z);

    // Angled horseshoe corners: 3 stepped oriented tiers strictly outside each diagonal kick-wall.
    const float corner_yaw = atan2f(mfz - wmax_z, rx - mmax_x);
    const float corner_half_len = 0.5f * hypotf(rx - mmax_x, mfz - wmax_z);
    add_corner_stand_steps(arena, 0.5f * (lx + mmin_x), 0.5f * (wmax_z + mfz), -corner_yaw, corner_half_len);
    add_corner_stand_steps(arena, 0.5f * (rx + mmax_x), 0.5f * (wmax_z + mfz), corner_yaw, corner_half_len);

    // Main stand behind home: 3 stepped seating tiers + open-back cantilevered timber canopy roof.
    add_arena_aabb(arena, mmin_x, mmax_x, 0.0f, 1.95f, mfz + 0.45f, mfz + 3.10f);
    add_arena_aabb(arena, mmin_x, mmax_x, 0.0f, 3.25f, mfz + 3.10f, mfz + 5.75f);
    add_arena_aabb(arena, mmin_x, mmax_x, 0.0f, 4.55f, mfz + 5.75f, mfz + ARENA_STAND_DEPTH);
    add_arena_aabb(arena, mmin_x - 0.90f, mmax_x + 0.90f, 8.80f, 9.80f, mfz + 0.30f, mfz + ARENA_STAND_DEPTH + 0.80f);

    // Far-end scoreboard housing behind the back boards.
    const float sb_hw = ARENA_SCOREBOARD_WIDTH * 0.5f + 0.50f;
    add_arena_aabb(
        arena, ARENA_SCOREBOARD_X - sb_hw, ARENA_SCOREBOARD_X + sb_hw, ARENA_SCOREBOARD_BOTTOM_Y,
        ARENA_SCOREBOARD_BOTTOM_Y + ARENA_SCOREBOARD_HEIGHT + 0.50f, ARENA_SCOREBOARD_Z - 0.80f,
        ARENA_SCOREBOARD_Z + 0.60f
    );

    field_init_lake(&arena->lake);
}

void field_init_lake(ArenaLake* lake)
{
    lake->min_x = -28.0f;
    lake->step_x = 160.0f / ARENA_LAKE_SEGMENTS;
    lake->near_y = 1.15f;
    lake->far_y = 1.95f;
    lake->tip_y = 1.55f;
    for (int i = 0; i <= ARENA_LAKE_SEGMENTS; i++) {
        const float u = -1.0f + 2.0f * (float)i / ARENA_LAKE_SEGMENTS;
        const float cap = (i == 0 || i == ARENA_LAKE_SEGMENTS) ? 0.0f : powf(1.0f - u * u, 0.36f);
        const float mid_z = -193.0f - 2.40f * sinf(u * 2.5f);
        const float half_z = (26.0f + 2.80f * sinf(u * 4.8f + 0.7f)) * cap;
        lake->near_z[i] = mid_z + half_z;
        lake->far_z[i] = mid_z - half_z;
    }
}

void field_init_positions(FieldPositions* positions)
{
    // Official men's pesäpallo field (OKM/SLA ry drawings): 42 m wide, 96 m long from kotiraja
    // (HOME_LINE_Z = -1.30 m), with origin at the centre of the 0.60 m pitching plate and every
    // ground anchor stored at y = 0.0 m.

    positions->pitch_plate.x = 0.0f;
    positions->pitch_plate.y = 0.0f;
    positions->pitch_plate.z = 0.0f;

    positions->pitcher.x = 1.15f;
    positions->pitcher.y = 0.0f;
    positions->pitcher.z = 0.0f;

    // 1-pesä: 20.0 m along lähtöpolku from kotiraja -> across 11.70 m, depth 17.00 m (z = -18.30 m).
    positions->first_base.x = -11.70f;
    positions->first_base.y = 0.0f;
    positions->first_base.z = HOME_LINE_Z - 17.00f;

    // The base is the quarter circle beyond that corner, between the side line and the line to second base. Its
    // baseman stands out along the line to second, open to home and to the field; the runner stops just inside, where
    // the path from home leads him.
    positions->first_base_post.x = positions->first_base.x + 1.35f;
    positions->first_base_post.y = 0.0f;
    positions->first_base_post.z = positions->first_base.z - 1.45f;

    positions->first_base_run.x = positions->first_base.x + 0.05f;
    positions->first_base_run.y = 0.0f;
    positions->first_base_run.z = positions->first_base.z - 0.85f;

    // 2-pesä & 3-pesä: centres on the ±FIELD_HALF_WIDTH sidelines at depth 38.50 m (z = -39.80 m).
    positions->second_base.x = FIELD_HALF_WIDTH;
    positions->second_base.y = 0.0f;
    positions->second_base.z = HOME_LINE_Z - 38.50f;

    // These bases are half circles inside the line. A baseman stands at the front, a metre in from the line; a runner
    // stops just inside the edge he comes to.
    positions->second_base_post.x = positions->second_base.x - 1.00f;
    positions->second_base_post.y = 0.0f;
    positions->second_base_post.z = positions->second_base.z + 2.35f;

    positions->second_base_run.x = positions->second_base.x - 1.95f;
    positions->second_base_run.y = 0.0f;
    positions->second_base_run.z = positions->second_base.z + 1.25f;

    positions->third_base.x = -FIELD_HALF_WIDTH;
    positions->third_base.y = 0.0f;
    positions->third_base.z = HOME_LINE_Z - 38.50f;

    positions->third_base_post.x = positions->third_base.x + 1.00f;
    positions->third_base_post.y = 0.0f;
    positions->third_base_post.z = positions->third_base.z + 2.35f;

    positions->third_base_run.x = positions->third_base.x + 2.30f;
    positions->third_base_run.y = 0.0f;
    positions->third_base_run.z = positions->third_base.z;

    // Field corners: full 42 m width reached at depth 32.0 m; takaraja at depth 96.0 m.
    positions->left_point.x = -FIELD_HALF_WIDTH;
    positions->left_point.y = 0.0f;
    positions->left_point.z = HOME_LINE_Z - 32.0f;

    // Kotipolku turn point: leaves the x = -FIELD_HALF_WIDTH line at depth 20.0 m (z = -21.30 m) and runs
    // straight (25.0 m) to home_run_point (-6.0 m, HOME_LINE_Z), giving 40.5 m from 3rd's front edge.
    positions->run_left_point.x = -FIELD_HALF_WIDTH;
    positions->run_left_point.y = 0.0f;
    positions->run_left_point.z = HOME_LINE_Z - 20.0f;

    positions->back_left_point.x = -FIELD_HALF_WIDTH;
    positions->back_left_point.y = 0.0f;
    positions->back_left_point.z = HOME_LINE_Z - 96.0f;

    positions->right_point.x = FIELD_HALF_WIDTH;
    positions->right_point.y = 0.0f;
    positions->right_point.z = HOME_LINE_Z - 32.0f;

    positions->back_right_point.x = FIELD_HALF_WIDTH;
    positions->back_right_point.y = 0.0f;
    positions->back_right_point.z = HOME_LINE_Z - 96.0f;

    // Kotipolku meets kotiraja 6.0 m left of the field centreline.
    positions->home_run_point.x = -6.0f;
    positions->home_run_point.y = 0.0f;
    positions->home_run_point.z = HOME_LINE_Z;

    // Team benches behind home base, tucked inside the weathered-timber dugouts strictly clear of camera sightlines.
    positions->home_bench.x = -ARENA_BENCH_X;
    positions->home_bench.y = 0.0f;
    positions->home_bench.z = ARENA_BENCH_Z;

    positions->away_bench.x = ARENA_BENCH_X;
    positions->away_bench.y = 0.0f;
    positions->away_bench.z = ARENA_BENCH_Z;

    field_init_arena(&positions->arena);
}

Vector3D field_base_guard_point(const FieldPositions* field, BaseID base)
{
    switch (base) {
    case BASE_FIRST:
        return field->first_base_post;
    case BASE_SECOND:
        return field->second_base_post;
    case BASE_THIRD:
        return field->third_base_post;
    case BASE_HOME:
    default:
        return field->pitcher;
    }
}

Vector3D field_base_run_point(const FieldPositions* field, BaseID base)
{
    switch (base) {
    case BASE_FIRST:
        return field->first_base_run;
    case BASE_SECOND:
        return field->second_base_run;
    case BASE_THIRD:
        return field->third_base_run;
    case BASE_HOME:
    case BASE_HOME_SCORED:
    default:
        return field->home_run_point;
    }
}

// §15: a fielder is in a base when he touches it, and a foot touches this far from the middle of the body.
#define FOOT_REACH 0.40f

// Is (x, z) on the left of the line from `from` towards `towards`, or within a foot of it?
static bool on_left_of(Vector3D from, Vector3D towards, float x, float z)
{
    const float dx = towards.x - from.x;
    const float dz = towards.z - from.z;
    return dx * (z - from.z) - dz * (x - from.x) <= FOOT_REACH * sqrtf(dx * dx + dz * dz);
}

static bool in_circle(float x, float z, float centre_x, float centre_z, float radius)
{
    const float reach = radius + FOOT_REACH;
    return (x - centre_x) * (x - centre_x) + (z - centre_z) * (z - centre_z) <= reach * reach;
}

bool base_touched(const FieldPositions* field, BaseID base, float x, float z)
{
    switch (base) {
    case BASE_HOME: // the half circle behind the home line, round the line's middle
        return in_circle(x, z, field->pitch_plate.x, HOME_LINE_Z, HOME_RADIUS) && z >= HOME_LINE_Z - FOOT_REACH;
    case BASE_FIRST: // the quarter between the side line and the line to second base
        return in_circle(x, z, field->first_base.x, field->first_base.z, BASE_RADIUS) &&
               on_left_of(field->first_base, field->second_base, x, z) &&
               on_left_of(field->left_point, field->first_base, x, z);
    case BASE_SECOND: // the halves of their circles inside the field
        return in_circle(x, z, field->second_base.x, field->second_base.z, BASE_RADIUS) &&
               x <= field->second_base.x + FOOT_REACH;
    case BASE_THIRD:
        return in_circle(x, z, field->third_base.x, field->third_base.z, BASE_RADIUS) &&
               x >= field->third_base.x - FOOT_REACH;
    default:
        return false;
    }
}

bool runner_touches_base(const FieldPositions* field, BaseID base, float x, float z)
{
    if (base == BASE_HOME || base == BASE_HOME_SCORED) {
        // §14: home base and its 7 m kotipesän suoja-alue are equivalent for inside players.
        return in_circle(x, z, field->pitch_plate.x, HOME_LINE_Z, HOME_SAFETY_RADIUS) && z >= HOME_LINE_Z - FOOT_REACH;
    }
    return base_touched(field, base, x, z);
}

static float metres_to_touch(
    const FieldPositions* field, BaseID base, Vector3D from, Vector3D inside,
    bool (*touches)(const FieldPositions*, BaseID, float, float)
)
{
    if (touches(field, base, from.x, from.z)) return 0.0f;
    // Every base is convex, so the straight way crosses its edge once: halve the way until the edge is found.
    float off = 0.0f;
    float on = 1.0f;
    for (int i = 0; i < 10; i++) {
        const float middle = 0.5f * (off + on);
        const float x = from.x + middle * (inside.x - from.x);
        const float z = from.z + middle * (inside.z - from.z);
        if (touches(field, base, x, z)) {
            on = middle;
        } else {
            off = middle;
        }
    }
    return on * hypotf(inside.x - from.x, inside.z - from.z);
}

float metres_to_base(const FieldPositions* field, BaseID base, Vector3D from, Vector3D inside)
{
    return metres_to_touch(field, base, from, inside, base_touched);
}

float metres_to_runner_base(const FieldPositions* field, BaseID base, Vector3D from, Vector3D inside)
{
    return metres_to_touch(field, base, from, inside, runner_touches_base);
}

int arena_point_inside(const ArenaGeometry* arena, float x, float z, float inset)
{
    if (arena == NULL || arena->wall_count <= 0) return 1;
    for (int i = 0; i < arena->wall_count; i++) {
        const ArenaWall* w = &arena->walls[i];
        if (w->nx * x + w->nz * z > w->d - inset) {
            return 0;
        }
    }
    return 1;
}

Vector3D arena_clamp_point(const ArenaGeometry* arena, Vector3D point, float inset)
{
    if (arena == NULL || arena->wall_count <= 0) return point;
    for (int pass = 0; pass < 3; pass++) {
        int moved = 0;
        for (int i = 0; i < arena->wall_count; i++) {
            const ArenaWall* w = &arena->walls[i];
            float over = (w->nx * point.x + w->nz * point.z) - (w->d - inset);
            if (over > 0.0f) {
                point.x -= over * w->nx;
                point.z -= over * w->nz;
                moved = 1;
            }
        }
        if (!moved) break;
    }
    return point;
}

Vector3D arena_lake_shore_vertex(const ArenaLake* lake, int sample, int far_shore)
{
    const int tip = sample == 0 || sample == ARENA_LAKE_SEGMENTS;
    return (Vector3D){
        lake->min_x + sample * lake->step_x,
        tip ? lake->tip_y : (far_shore ? lake->far_y : lake->near_y),
        far_shore ? lake->far_z[sample] : lake->near_z[sample],
    };
}

static float lake_lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

int arena_lake_surface_height(const ArenaLake* lake, float x, float z, float* height)
{
    if (lake->step_x <= 0.0f) return 0;
    const float sample = (x - lake->min_x) / lake->step_x;
    if (sample < 0.0f || sample > ARENA_LAKE_SEGMENTS) return 0;
    const int i = sample == ARENA_LAKE_SEGMENTS ? ARENA_LAKE_SEGMENTS - 1 : (int)sample;
    const float t = sample - i;
    const Vector3D na = arena_lake_shore_vertex(lake, i, 0);
    const Vector3D nb = arena_lake_shore_vertex(lake, i + 1, 0);
    const Vector3D fa = arena_lake_shore_vertex(lake, i, 1);
    const Vector3D fb = arena_lake_shore_vertex(lake, i + 1, 1);
    const float near_z = lake_lerp(na.z, nb.z, t);
    const float far_z = lake_lerp(fa.z, fb.z, t);
    if (z < far_z || z > near_z) return 0;

    // The mesh splits each strip along the far-left to near-right diagonal.
    const float split_z = lake_lerp(fa.z, nb.z, t);
    const float split_y = lake_lerp(fa.y, nb.y, t);
    const float edge_z = z < split_z ? far_z : near_z;
    const float edge_y = z < split_z ? lake_lerp(fa.y, fb.y, t) : lake_lerp(na.y, nb.y, t);
    *height = z == split_z ? split_y : lake_lerp(split_y, edge_y, (z - split_z) / (edge_z - split_z));
    return 1;
}

int arena_point_in_lake(const ArenaLake* lake, float x, float z, float margin)
{
    if (lake == NULL || lake->step_x <= 0.0f) return 0;
    const float start = (x - margin - lake->min_x) / lake->step_x;
    const float end = (x + margin - lake->min_x) / lake->step_x;
    if (end < 0.0f || start > ARENA_LAKE_SEGMENTS) return 0;
    for (int i = 0; i < ARENA_LAKE_SEGMENTS; i++) {
        const float lo = fmaxf(0.0f, start - i);
        const float hi = fminf(1.0f, end - i);
        if (lo > hi) continue;

        const float far_delta = lake->far_z[i + 1] - lake->far_z[i];
        const float near_delta = lake->near_z[i + 1] - lake->near_z[i];
        const float far_z = lake->far_z[i] + far_delta * (far_delta >= 0.0f ? lo : hi);
        const float near_z = lake->near_z[i] + near_delta * (near_delta >= 0.0f ? hi : lo);
        if (z + margin >= far_z && z - margin <= near_z) return 1;
    }
    return 0;
}

int arena_segment_hits_box(Vector3D a, Vector3D b, ArenaBox box)
{
    const float dax = a.x - box.cx;
    const float daz = a.z - box.cz;
    const float dbx = b.x - box.cx;
    const float dbz = b.z - box.cz;

    const float o[3] = {
        dax * box.cos_yaw - daz * box.sin_yaw,
        a.y,
        dax * box.sin_yaw + daz * box.cos_yaw,
    };
    const float e[3] = {
        dbx * box.cos_yaw - dbz * box.sin_yaw,
        b.y,
        dbx * box.sin_yaw + dbz * box.cos_yaw,
    };
    const float d[3] = {e[0] - o[0], e[1] - o[1], e[2] - o[2]};
    const float mn[3] = {-box.hx, box.min_y, -box.hz};
    const float mx[3] = {box.hx, box.max_y, box.hz};

    float tmin = 0.0f;
    float tmax = 1.0f;
    for (int axis = 0; axis < 3; axis++) {
        if (fabsf(d[axis]) < 1e-7f) {
            if (o[axis] < mn[axis] || o[axis] > mx[axis]) {
                return 0;
            }
        } else {
            float inv = 1.0f / d[axis];
            float t1 = (mn[axis] - o[axis]) * inv;
            float t2 = (mx[axis] - o[axis]) * inv;
            if (t1 > t2) {
                float tmp = t1;
                t1 = t2;
                t2 = tmp;
            }
            if (t1 > tmin) tmin = t1;
            if (t2 < tmax) tmax = t2;
            if (tmin > tmax) return 0;
        }
    }
    return (tmax >= 0.0f && tmin <= 1.0f) ? 1 : 0;
}

Vector3D field_boundary_point_along(const ArenaGeometry* arena, const Vector3D* from, float dirX, float dirZ)
{
    Vector3D out = *from;
    if (arena == NULL || arena->wall_count <= 0) return out;

    float norm = (float)sqrt(dirX * dirX + dirZ * dirZ);
    if (norm < EPSILON) return out;
    dirX /= norm;
    dirZ /= norm;

    // Walk to whichever perimeter wall half-plane the heading meets first.
    int found = 0;
    float t = 0.0f;
    for (int i = 0; i < arena->wall_count; i++) {
        const ArenaWall* w = &arena->walls[i];
        float denom = w->nx * dirX + w->nz * dirZ;
        if (denom > EPSILON) {
            float ti = ((w->d - FENCE_OFFSET) - (w->nx * from->x + w->nz * from->z)) / denom;
            if (!found || ti < t) {
                t = ti;
                found = 1;
            }
        }
    }
    if (!found) return out;

    // Already at (or past) the fence and still pushing into it: the destination is where you stand,
    // which the engine reads as "stop" — the same nothing the fence would have given anyway.
    if (t < 0.0f) t = 0.0f;

    out.x = from->x + dirX * t;
    out.z = from->z + dirZ * t;
    return out;
}

#define DUGOUT_ROW_LENGTH 6

FieldFigure field_toss_captain(int side)
{
    const float sign = (side == 0) ? -1.0f : 1.0f;
    return (FieldFigure){{sign * 2.20f, 0.0f, -3.20f}, {-sign * 0.85f, 0.0f, 0.52f}};
}

FieldFigure field_toss_referee(void)
{
    return (FieldFigure){{0.0f, 0.0f, -4.60f}, {0.0f, 0.0f, 1.0f}};
}

Vector3D field_dugout_offset(int slot)
{
    const int row = slot / DUGOUT_ROW_LENGTH;
    const int col = slot % DUGOUT_ROW_LENGTH;
    const float dx = ((float)col - 0.5f * (float)(DUGOUT_ROW_LENGTH - 1) + 0.5f * (float)row) * 1.42f;
    const float dz = (float)row * 1.42f;
    return (Vector3D){dx, 0.0f, dz};
}

Vector3D field_voittorinki_offset(int slot)
{
    const float radius = 2.70f;
    const float angle = 2.0f * (float)PI * (float)slot / (float)ROSTER_SIZE;
    return (Vector3D){radius * cosf(angle), 0.0f, radius * sinf(angle)};
}
