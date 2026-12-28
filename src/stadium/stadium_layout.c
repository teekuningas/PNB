#include "stadium_layout.h"
#include "field_layout.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>

static unsigned int hash_u32(unsigned int x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static float hash_unit(unsigned int x)
{
    return (float)(hash_u32(x) & 0x00FFFFFFu) / 16777216.0f;
}

static ArenaBox aabb_to_arena_box(StadiumObstacle box)
{
    return (ArenaBox){
        .cx = 0.5f * (box.min_x + box.max_x),
        .cz = 0.5f * (box.min_z + box.max_z),
        .hx = 0.5f * (box.max_x - box.min_x),
        .hz = 0.5f * (box.max_z - box.min_z),
        .min_y = box.min_y,
        .max_y = box.max_y,
        .cos_yaw = 1.0f,
        .sin_yaw = 0.0f,
    };
}

int stadium_segment_hits_box(Vector3D a, Vector3D b, StadiumObstacle box)
{
    return arena_segment_hits_box(a, b, aabb_to_arena_box(box));
}

int stadium_layout_clear_view(Vector3D eye, Vector3D target)
{
    // Shared stands, angled corners, canopy roof, and scoreboard live once in ArenaGeometry.
    ArenaGeometry arena;
    field_init_arena(&arena);
    for (int i = 0; i < arena.obstacle_count; i++) {
        if (arena_segment_hits_box(eye, target, arena.obstacles[i])) {
            return 0;
        }
    }

    // Purely visual outfield boards, flagpole, and lakeside church complete the sightline check.
    static const StadiumObstacle VISUAL_BOXES[] = {
        {STADIUM_LEFT_WALL_X, STADIUM_RIGHT_WALL_X, 0.0f, STADIUM_BOARD_HEIGHT, STADIUM_BACK_BOARD_Z - 1.155f,
         STADIUM_BACK_BOARD_Z},
        {STADIUM_LEFT_WALL_X - 1.155f, STADIUM_LEFT_WALL_X, 0.0f, STADIUM_BOARD_HEIGHT, STADIUM_BACK_BOARD_Z,
         STADIUM_WING_MIN_Z},
        {STADIUM_RIGHT_WALL_X, STADIUM_RIGHT_WALL_X + 1.155f, 0.0f, STADIUM_BOARD_HEIGHT, STADIUM_BACK_BOARD_Z,
         STADIUM_WING_MIN_Z},
        {STADIUM_FLAGPOLE_X - 0.924f, STADIUM_FLAGPOLE_X + 0.924f, 0.0f, STADIUM_FLAGPOLE_HEIGHT + 0.5775f,
         STADIUM_FLAGPOLE_Z - 0.924f, STADIUM_FLAGPOLE_Z + 0.924f},
        {-STADIUM_BENCH_X - STADIUM_DUGOUT_HALF_W - STADIUM_DUGOUT_OVERHANG,
         -STADIUM_BENCH_X + STADIUM_DUGOUT_HALF_W + STADIUM_DUGOUT_OVERHANG, 0.0f, STADIUM_DUGOUT_FRONT_Y + 0.1155f,
         STADIUM_DUGOUT_FRONT_Z - STADIUM_DUGOUT_OVERHANG, STADIUM_DUGOUT_BACK_Z + STADIUM_DUGOUT_OVERHANG},
        {STADIUM_BENCH_X - STADIUM_DUGOUT_HALF_W - STADIUM_DUGOUT_OVERHANG,
         STADIUM_BENCH_X + STADIUM_DUGOUT_HALF_W + STADIUM_DUGOUT_OVERHANG, 0.0f, STADIUM_DUGOUT_FRONT_Y + 0.1155f,
         STADIUM_DUGOUT_FRONT_Z - STADIUM_DUGOUT_OVERHANG, STADIUM_DUGOUT_BACK_Z + STADIUM_DUGOUT_OVERHANG},
        {STADIUM_CHURCH_X - 23.1f, STADIUM_CHURCH_X + 16.17f, 0.0f, 42.735f, STADIUM_CHURCH_Z - 16.17f,
         STADIUM_CHURCH_Z + 16.17f},
    };
    const int n_vis = (int)(sizeof(VISUAL_BOXES) / sizeof(VISUAL_BOXES[0]));
    for (int i = 0; i < n_vis; i++) {
        if (stadium_segment_hits_box(eye, target, VISUAL_BOXES[i])) {
            return 0;
        }
    }
    return 1;
}

static int pick_shirt_role(StadiumAllegiance allegiance, unsigned int h)
{
    unsigned int r = h % 100u;
    if (allegiance == STADIUM_ALLEGIANCE_HOME) {
        if (r < 54u) return 1;
        if (r < 76u) return 2;
        return 0;
    }
    if (allegiance == STADIUM_ALLEGIANCE_AWAY) {
        if (r < 52u) return 3;
        if (r < 72u) return 4;
        return 0;
    }
    if (r < 34u) return 1;
    if (r < 52u) return 3;
    if (r < 64u) return 2;
    return 0;
}

static void add_wing_seats(
    StadiumSeat* out, int* count, int max_seats, float front_x, float outward_sign, float z0, float z1, int rows,
    int cols, unsigned int salt
)
{
    const float seat_base_y = STADIUM_BASE_Y + 0.2079f;
    const float yaw = (outward_sign < 0.0f) ? (-0.5f * STADIUM_PI) : (0.5f * STADIUM_PI);

    for (int r = 0; r < rows && *count < max_seats; r++) {
        for (int c = 0; c < cols && *count < max_seats; c++) {
            unsigned int key = salt + (unsigned int)(r * 97 + c * 17);
            unsigned int h = hash_u32(key);
            if ((h % 100u) < 16u) continue;
            if (c == cols / 2) continue;

            float t = ((float)c + 0.5f) / (float)cols;
            float jitter_z = (hash_unit(key + 3u) - 0.5f) * 1.0395f;
            float x = front_x + outward_sign * (1.2705f + (float)r * STADIUM_ROW_DEPTH);
            float y = seat_base_y + (float)r * STADIUM_ROW_RISE;
            float z = z0 + t * (z1 - z0) + jitter_z;

            StadiumSeat s = {0};
            s.position = (Vector3D){x, y, z};
            s.yaw_rad = yaw + (hash_unit(key + 7u) - 0.5f) * 0.14f;
            s.seed = hash_unit(key + 11u);
            out[(*count)++] = s;
        }
    }
}

static void add_corner_seats(
    StadiumSeat* out, int* count, int max_seats, float cx, float cz, float yaw_rad, float half_len, int rows, int cols,
    unsigned int salt
)
{
    const float seat_base_y = STADIUM_BASE_Y + 0.2079f;
    const float cos_y = cosf(yaw_rad);
    const float sin_y = sinf(yaw_rad);

    for (int r = 0; r < rows && *count < max_seats; r++) {
        for (int c = 0; c < cols && *count < max_seats; c++) {
            unsigned int key = salt + (unsigned int)(r * 89 + c * 19);
            unsigned int h = hash_u32(key);
            if ((h % 100u) < 22u) continue;

            float t = ((float)c + 0.5f) / (float)cols;
            float lx = -half_len + t * (2.0f * half_len) + (hash_unit(key + 5u) - 0.5f) * 0.8085f;
            float lz = 1.2705f + (float)r * STADIUM_ROW_DEPTH;
            float y = seat_base_y + (float)r * STADIUM_ROW_RISE;

            StadiumSeat s = {0};
            s.position = (Vector3D){cx + lx * cos_y + lz * sin_y, y, cz - lx * sin_y + lz * cos_y};
            s.yaw_rad = yaw_rad + (hash_unit(key + 9u) - 0.5f) * 0.12f;
            s.seed = hash_unit(key + 13u);
            out[(*count)++] = s;
        }
    }
}

static void add_main_stand_seats(
    StadiumSeat* out, int* count, int max_seats, float x0, float x1, float front_z, int rows, int cols,
    unsigned int salt
)
{
    const float seat_base_y = STADIUM_BASE_Y + 0.2079f;

    for (int r = 0; r < rows && *count < max_seats; r++) {
        for (int c = 0; c < cols && *count < max_seats; c++) {
            unsigned int key = salt + (unsigned int)(r * 131 + c * 23);
            unsigned int h = hash_u32(key);
            if ((h % 100u) < 18u) continue;
            if (c == cols / 3 || c == (2 * cols) / 3) continue;

            float t = ((float)c + 0.5f) / (float)cols;
            float jitter_x = (hash_unit(key + 5u) - 0.5f) * 0.86625f;
            float x = x0 + t * (x1 - x0) + jitter_x;
            float y = seat_base_y + (float)r * STADIUM_ROW_RISE;
            float z = front_z + 1.2705f + (float)r * STADIUM_ROW_DEPTH;

            StadiumSeat s = {0};
            s.position = (Vector3D){x, y, z};
            s.yaw_rad = (hash_unit(key + 9u) - 0.5f) * 0.14f;
            s.seed = hash_unit(key + 13u);
            out[(*count)++] = s;
        }
    }
}

static void assign_supporters(StadiumSeat* seats, int count, StadiumAllegiance team, int supporters, unsigned int salt)
{
    // Draw without replacement from each section's quota, so empty seats cannot skew the mix.
    for (int i = 0; i < count; i++) {
        const unsigned int h = hash_u32(salt + (unsigned int)i);
        const bool supporter = h % (unsigned int)(count - i) < (unsigned int)supporters;
        seats[i].allegiance = supporter ? team : STADIUM_ALLEGIANCE_NEUTRAL;
        seats[i].shirt_role = pick_shirt_role(seats[i].allegiance, h >> 8);
        supporters -= supporter;
    }
}

int stadium_layout_generate_seats(StadiumSeat* out, int max_seats)
{
    if (out == NULL || max_seats <= 0) return 0;

    int count = 0;
    const int rows = STADIUM_TIER_COUNT;

    add_wing_seats(
        out, &count, max_seats, STADIUM_LEFT_WALL_X, -1.0f, STADIUM_WING_MIN_Z + 2.8875f, STADIUM_WING_MAX_Z - 2.8875f,
        rows, 19, 1001u
    );
    const int away_begin = count;
    add_wing_seats(
        out, &count, max_seats, STADIUM_RIGHT_WALL_X, 1.0f, STADIUM_WING_MIN_Z + 2.8875f, STADIUM_WING_MAX_Z - 2.8875f,
        rows, 19, 4007u
    );
    const int middle_begin = count;
    // Angled horseshoe corners wrapping smoothly around home (same yaw as ArenaGeometry & stadium_mesh.c)
    const float corner_yaw =
        atan2f(STADIUM_MAIN_FRONT_Z - STADIUM_WING_MAX_Z, STADIUM_RIGHT_WALL_X - STADIUM_MAIN_MAX_X);
    add_corner_seats(
        out, &count, max_seats, -STADIUM_CORNER_CX, STADIUM_CORNER_CZ, -corner_yaw, 10.9725f, rows, 7, 5501u
    );
    add_corner_seats(
        out, &count, max_seats, STADIUM_CORNER_CX, STADIUM_CORNER_CZ, corner_yaw, 10.9725f, rows, 7, 6103u
    );
    // Roofed main stand behind home
    add_main_stand_seats(
        out, &count, max_seats, STADIUM_MAIN_MIN_X + 2.8875f, STADIUM_MAIN_MAX_X - 2.8875f, STADIUM_MAIN_FRONT_Z, rows,
        17, 7013u
    );
    const int away_count = middle_begin - away_begin;
    const int middle_count = count - middle_begin;
    assign_supporters(out, away_begin, STADIUM_ALLEGIANCE_HOME, (3 * away_begin + 2) / 4, 8107u);
    assign_supporters(out + away_begin, away_count, STADIUM_ALLEGIANCE_AWAY, (3 * away_count + 2) / 4, 9209u);
    assign_supporters(out + middle_begin, middle_count, STADIUM_ALLEGIANCE_HOME, (middle_count + 1) / 2, 9413u);
    return count;
}

static void try_add_tree(
    const ArenaLake* lake, StadiumTree* out, int* count, int max_trees, float x, float y, float z, float scale,
    float twist, int is_birch
)
{
    if (*count >= max_trees) return;
    // Never place a tree in the lake or within an 8.085 m shoreline strip of the water.
    if (arena_point_in_lake(lake, x, z, 8.085f)) return;
    // Never place a tree inside the stadium interior or stands footprint.
    if (x > STADIUM_LEFT_WALL_X - 15.015f && x < STADIUM_RIGHT_WALL_X + 15.015f && z > STADIUM_BACK_BOARD_Z - 4.62f &&
        z < STADIUM_MAIN_FRONT_Z + 16.17f) {
        return;
    }
    out[*count] = (StadiumTree){
        .x = x,
        .y = y,
        .z = z,
        .scale = scale,
        .twist = twist,
        .is_birch = is_birch,
    };
    (*count)++;
}

int stadium_layout_generate_trees(const ArenaLake* lake, StadiumTree* out, int max_trees)
{
    if (out == NULL || max_trees <= 0) return 0;

    int count = 0;

    // Calm, breathable Finnish countryside (~34 trees): evenly spaced with gentle organic jitter and
    // natural asymmetry so the rolling hills, shimmering lake, and wooden church breathe cleanly.

    // 1. Back-left & center-left horizon treeline (strictly clear of the lake & church vista).
    for (int i = 0; i < 9; i++) {
        float t = (float)i / 8.0f;
        float x = -143.22f + t * 133.98f + (hash_unit((unsigned int)i * 11u + 1u) - 0.5f) * 8.085f;
        float depth = ((i % 2) == 0) ? 0.0f : 13.86f;
        float z = STADIUM_BACK_BOARD_Z - 10.395f - depth - hash_unit((unsigned int)i * 17u + 3u) * 9.24f;
        float scale = 1.18f + hash_unit((unsigned int)i * 23u + 5u) * 0.52f;
        float twist = hash_unit((unsigned int)i * 29u + 7u) * 6.283f;
        try_add_tree(lake, out, &count, max_trees, x, 0.0f, z, scale, twist, (i % 3) == 1);
    }

    // 2. Deeper back-left pines for gentle silhouette depth (staggered cleanly into the front-row gaps from home).
    for (int i = 0; i < 5; i++) {
        float t = (float)i / 4.0f;
        float x = -164.01f + t * 127.05f + (hash_unit((unsigned int)i * 31u + 5u) - 0.5f) * 10.395f;
        float z = -182.49f - hash_unit((unsigned int)i * 37u + 9u) * 20.79f;
        float scale = 1.42f + hash_unit((unsigned int)i * 41u + 13u) * 0.45f;
        float twist = hash_unit((unsigned int)i * 43u + 17u) * 6.283f;
        try_add_tree(lake, out, &count, max_trees, x, 0.231f, z, scale, twist, (i % 4) == 2);
    }

    // 3. Calm near-bank grove right of the lake vista (strictly in front of the water's edge).
    static const float RIGHT_BANK[][4] = {
        {110.88f, -151.305f, 1.38f, 0.0f},
        {131.67f, -147.84f, 1.24f, 1.0f},
        {152.46f, -153.615f, 1.48f, 0.0f},
    };
    for (int i = 0; i < 3; i++) {
        try_add_tree(
            lake, out, &count, max_trees, RIGHT_BANK[i][0], 0.0f, RIGHT_BANK[i][1], RIGHT_BANK[i][2], (float)i * 1.4f,
            RIGHT_BANK[i][3] > 0.5f
        );
    }

    // 4. Dry far-shore grove framing the Alajärvi-inspired church & detached kellotapuli.
    static const float CHURCH_TREES[][4] = {
        {16.17f, -237.93f, 1.32f, 1.0f}, {28.875f, -243.705f, 1.48f, 0.0f}, {79.695f, -241.395f, 1.44f, 0.0f},
        {97.02f, -237.93f, 1.28f, 1.0f}, {118.965f, -242.55f, 1.52f, 0.0f},
    };
    const int n_ct = (int)(sizeof(CHURCH_TREES) / sizeof(CHURCH_TREES[0]));
    for (int i = 0; i < n_ct; i++) {
        try_add_tree(
            lake, out, &count, max_trees, CHURCH_TREES[i][0], 2.59875f, CHURCH_TREES[i][1], CHURCH_TREES[i][2],
            (float)i * 1.25f, CHURCH_TREES[i][3] > 0.5f
        );
    }

    // 5. Evenly-paced asymmetric meadow groves flanking the left and right sides of the ballpark.
    for (int i = 0; i < 6; i++) {
        float zl = -124.74f + (float)i * 28.875f + (hash_unit((unsigned int)i * 47u + 3u) - 0.5f) * 6.93f;
        float zr = -110.88f + (float)i * 28.875f + (hash_unit((unsigned int)i * 51u + 7u) - 0.5f) * 6.93f;
        float xl = ((zl < STADIUM_WING_MIN_Z) ? -76.23f : -85.47f) - hash_unit((unsigned int)i * 53u + 1u) * 20.79f;
        float xr = ((zr < STADIUM_WING_MIN_Z) ? 76.23f : 85.47f) + hash_unit((unsigned int)i * 59u + 2u) * 20.79f;
        float sl = 1.22f + hash_unit((unsigned int)i * 61u) * 0.48f;
        float sr = 1.20f + hash_unit((unsigned int)i * 67u) * 0.50f;
        try_add_tree(lake, out, &count, max_trees, xl, 0.0f, zl, sl, (float)i * 1.1f, (i % 3) == 1);
        try_add_tree(lake, out, &count, max_trees, xr, 0.0f, zr, sr, (float)i * 1.6f, (i % 3) == 2);
    }

    // 6. Deeper side-meadow pines & birches so side camera angles see real forest depth out to the hills.
    static const float OUTER_SIDES[][4] = {
        {-140.91f, -78.54f, 1.44f, 0.0f}, {-159.39f, -20.79f, 1.32f, 1.0f}, {-136.29f, 25.41f, 1.48f, 0.0f},
        {140.91f, -71.61f, 1.42f, 0.0f},  {157.08f, -13.86f, 1.30f, 1.0f},  {136.29f, 27.72f, 1.46f, 0.0f},
    };
    const int n_os = (int)(sizeof(OUTER_SIDES) / sizeof(OUTER_SIDES[0]));
    for (int i = 0; i < n_os; i++) {
        try_add_tree(
            lake, out, &count, max_trees, OUTER_SIDES[i][0], 0.0f, OUTER_SIDES[i][1], OUTER_SIDES[i][2],
            (float)i * 1.3f, OUTER_SIDES[i][3] > 0.5f
        );
    }

    // 7. Calm Finnish pine & birch grove across the country road behind the main stand (z >= 71.6 m, well behind
    // every batting/behind-home camera eye so reverse shots look grounded rather than empty).
    static const float BEHIND_HOME[][4] = {
        {-90.09f, 73.92f, 1.38f, 0.0f}, {-53.13f, 80.85f, 1.28f, 1.0f}, {-18.48f, 76.23f, 1.46f, 0.0f},
        {23.1f, 78.54f, 1.32f, 1.0f},   {60.06f, 73.92f, 1.44f, 0.0f},  {97.02f, 69.3f, 1.36f, 0.0f},
    };
    const int n_bh = (int)(sizeof(BEHIND_HOME) / sizeof(BEHIND_HOME[0]));
    for (int i = 0; i < n_bh; i++) {
        try_add_tree(
            lake, out, &count, max_trees, BEHIND_HOME[i][0], 0.0f, BEHIND_HOME[i][1], BEHIND_HOME[i][2],
            (float)i * 1.7f, BEHIND_HOME[i][3] > 0.5f
        );
    }

    return count;
}
