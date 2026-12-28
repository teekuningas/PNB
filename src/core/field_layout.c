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

static void add_corner_stand_steps(ArenaGeometry* arena, float cx, float cz, float yaw_rad)
{
    // Three stepped tiers behind the angled horseshoe corner kick-wall (matches stadium_mesh.c).
    const float half_len = 15.015f;
    const float cos_y = cosf(yaw_rad);
    const float sin_y = sinf(yaw_rad);
    static const float STEPS[3][3] = {
        {2.48325f, 1.90575f, 2.48325f},
        {6.29475f, 1.90575f, 4.28505f},
        {9.99075f, 1.79025f, 6.0291f},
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
    // low outfield wooden boards (height 1.65) and grandstand front kick-walls (height 1.05).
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
    add_arena_aabb(arena, lx - 4.389f, lx - 0.5775f, 0.0f, 2.48325f, wmin_z, wmax_z);
    add_arena_aabb(arena, lx - 8.2005f, lx - 4.389f, 0.0f, 4.28505f, wmin_z, wmax_z);
    add_arena_aabb(arena, lx - ARENA_STAND_DEPTH, lx - 8.2005f, 0.0f, 6.0291f, wmin_z, wmax_z);

    // Right wing grandstand: 3 stepped tiers behind x = ARENA_RIGHT_WALL_X.
    add_arena_aabb(arena, rx + 0.5775f, rx + 4.389f, 0.0f, 2.48325f, wmin_z, wmax_z);
    add_arena_aabb(arena, rx + 4.389f, rx + 8.2005f, 0.0f, 4.28505f, wmin_z, wmax_z);
    add_arena_aabb(arena, rx + 8.2005f, rx + ARENA_STAND_DEPTH, 0.0f, 6.0291f, wmin_z, wmax_z);

    // Angled horseshoe corners: 3 stepped oriented tiers strictly outside each diagonal kick-wall.
    const float corner_yaw = atan2f(mfz - wmax_z, rx - mmax_x);
    add_corner_stand_steps(arena, 0.5f * (lx + mmin_x), 0.5f * (wmax_z + mfz), -corner_yaw);
    add_corner_stand_steps(arena, 0.5f * (rx + mmax_x), 0.5f * (wmax_z + mfz), corner_yaw);

    // Main stand behind home: 3 stepped seating tiers + open-back cantilevered timber canopy roof.
    add_arena_aabb(arena, mmin_x, mmax_x, 0.0f, 2.541f, mfz + 0.5775f, mfz + 4.62f);
    add_arena_aabb(arena, mmin_x, mmax_x, 0.0f, 4.389f, mfz + 4.62f, mfz + 9.24f);
    add_arena_aabb(arena, mmin_x, mmax_x, 0.0f, 5.71725f, mfz + 9.24f, mfz + ARENA_STAND_DEPTH);
    add_arena_aabb(
        arena, mmin_x - 1.155f, mmax_x + 1.155f, 9.24f, 10.7415f, mfz + 0.3465f, mfz + ARENA_STAND_DEPTH + 0.924f
    );

    // Far-end scoreboard housing behind the back boards.
    const float sb_hw = ARENA_SCOREBOARD_WIDTH * 0.5f + 0.5775f;
    add_arena_aabb(
        arena, ARENA_SCOREBOARD_X - sb_hw, ARENA_SCOREBOARD_X + sb_hw, ARENA_SCOREBOARD_BOTTOM_Y,
        ARENA_SCOREBOARD_BOTTOM_Y + ARENA_SCOREBOARD_HEIGHT + 0.5775f, ARENA_SCOREBOARD_Z - 0.924f,
        ARENA_SCOREBOARD_Z + 0.693f
    );

    field_init_lake(&arena->lake);
}

void field_init_lake(ArenaLake* lake)
{
    lake->min_x = -32.34f;
    lake->step_x = 189.42f / ARENA_LAKE_SEGMENTS;
    lake->near_y = 1.32825f;
    lake->far_y = 2.25225f;
    lake->tip_y = 1.79025f;
    for (int i = 0; i <= ARENA_LAKE_SEGMENTS; i++) {
        const float u = -1.0f + 2.0f * (float)i / ARENA_LAKE_SEGMENTS;
        const float cap = (i == 0 || i == ARENA_LAKE_SEGMENTS) ? 0.0f : powf(1.0f - u * u, 0.36f);
        const float mid_z = -194.04f - 2.772f * sinf(u * 2.5f);
        const float half_z = (31.7625f + 3.234f * sinf(u * 4.8f + 0.7f)) * cap;
        lake->near_z[i] = mid_z + half_z;
        lake->far_z[i] = mid_z - half_z;
    }
}

void field_init_positions(FieldPositions* positions)
{
    // y-coordinate here is adjusted to be height of a ball when player has it, just because thats basically only way it
    // is used. some of the values are hard coded, which is fine. cannot expect to calculate all players' positions
    // relative to something.

    positions->pitch_plate.x = 0.0f;
    positions->pitch_plate.y = BALL_HEIGHT_WITH_PLAYER;
    positions->pitch_plate.z = 0.0f;

    positions->pitcher.x = 1.7325f;
    positions->pitcher.y = BALL_HEIGHT_WITH_PLAYER;
    positions->pitcher.z = 0.0f;

    positions->first_base_run.x = -23.1f;
    positions->first_base_run.y = BALL_HEIGHT_WITH_PLAYER;
    positions->first_base_run.z = -27.1425f;

    positions->first_base.x = positions->first_base_run.x;
    positions->first_base.y = BALL_HEIGHT_WITH_PLAYER;
    positions->first_base.z = positions->first_base_run.z + 0.5775f;

    positions->second_base_run.x = +34.65f;
    positions->second_base_run.y = BALL_HEIGHT_WITH_PLAYER;
    positions->second_base_run.z = -50.589f;

    positions->second_base.x = positions->second_base_run.x;
    positions->second_base.y = BALL_HEIGHT_WITH_PLAYER;
    positions->second_base.z = positions->second_base_run.z + 1.155f;

    positions->third_base_run.x = -34.65f;
    positions->third_base_run.y = BALL_HEIGHT_WITH_PLAYER;
    positions->third_base_run.z = -50.589f;

    positions->third_base.x = positions->third_base_run.x;
    positions->third_base.y = BALL_HEIGHT_WITH_PLAYER;
    positions->third_base.z = positions->third_base_run.z + 1.155f;

    positions->left_point.x = -36.036f;
    positions->left_point.y = BALL_HEIGHT_WITH_PLAYER;
    positions->left_point.z = -38.115f;

    positions->run_left_point.x = positions->left_point.x;
    positions->run_left_point.y = BALL_HEIGHT_WITH_PLAYER;
    positions->run_left_point.z = -28.875f;

    positions->back_left_point.x = positions->left_point.x;
    positions->back_left_point.y = BALL_HEIGHT_WITH_PLAYER;
    positions->back_left_point.z = -96.789f;

    positions->right_point.x = 36.3825f;
    positions->right_point.y = BALL_HEIGHT_WITH_PLAYER;
    positions->right_point.z = -36.96f;

    positions->back_right_point.x = positions->right_point.x;
    positions->back_right_point.y = BALL_HEIGHT_WITH_PLAYER;
    positions->back_right_point.z = positions->back_left_point.z;

    positions->bottom_right_catcher.x = positions->second_base.x - 24.255f;
    positions->bottom_right_catcher.y = BALL_HEIGHT_WITH_PLAYER;
    positions->bottom_right_catcher.z = positions->second_base.z + 25.41f;

    positions->middle_left_catcher.x = positions->third_base.x + 20.79f;
    positions->middle_left_catcher.y = BALL_HEIGHT_WITH_PLAYER;
    positions->middle_left_catcher.z = positions->third_base.z + 6.93f;

    positions->middle_right_catcher.x = -positions->middle_left_catcher.x - 10.395f;
    positions->middle_right_catcher.y = BALL_HEIGHT_WITH_PLAYER;
    positions->middle_right_catcher.z = positions->second_base.z - 6.93f;

    positions->back_left_catcher.x = positions->back_left_point.x + 23.1f;
    positions->back_left_catcher.y = BALL_HEIGHT_WITH_PLAYER;
    positions->back_left_catcher.z = positions->back_left_point.z + 11.55f;

    positions->back_right_catcher.x = -positions->back_left_catcher.x;
    positions->back_right_catcher.y = BALL_HEIGHT_WITH_PLAYER;
    positions->back_right_catcher.z = positions->back_left_catcher.z;

    positions->home_run_point.x = positions->pitch_plate.x - HOME_RADIUS;
    positions->home_run_point.y = BALL_HEIGHT_WITH_PLAYER;
    positions->home_run_point.z = HOME_LINE_Z;

    // Team benches behind home base, tucked inside the weathered-timber dugouts strictly clear of camera sightlines.
    positions->home_bench.x = -ARENA_BENCH_X;
    positions->home_bench.y = BALL_HEIGHT_WITH_PLAYER;
    positions->home_bench.z = ARENA_BENCH_Z;

    positions->away_bench.x = ARENA_BENCH_X;
    positions->away_bench.y = BALL_HEIGHT_WITH_PLAYER;
    positions->away_bench.z = ARENA_BENCH_Z;

    field_init_arena(&positions->arena);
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
    return (FieldFigure){{sign * 2.94525f, BALL_HEIGHT_WITH_PLAYER, -3.696f}, {-sign * 0.85f, 0.0f, 0.52f}};
}

FieldFigure field_toss_referee(void)
{
    return (FieldFigure){{0.0f, BALL_HEIGHT_WITH_PLAYER, -5.313f}, {0.0f, 0.0f, 1.0f}};
}

Vector3D field_dugout_offset(int slot)
{
    const int row = slot / DUGOUT_ROW_LENGTH;
    const int col = slot % DUGOUT_ROW_LENGTH;
    const float dx = ((float)col - 0.5f * (float)(DUGOUT_ROW_LENGTH - 1) + 0.5f * (float)row) * 1.617f;
    const float dz = (float)row * 1.848f;
    return (Vector3D){dx, 0.0f, dz};
}

Vector3D field_voittorinki_offset(int slot)
{
    const float radius = 3.234f;
    const float angle = 2.0f * (float)PI * (float)slot / (float)ROSTER_SIZE;
    return (Vector3D){radius * cosf(angle), 0.0f, radius * sinf(angle)};
}
