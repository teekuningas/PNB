#include "stadium_layout.h"

#include <math.h>
#include <stddef.h>

#define TICK_DT_SECONDS 0.02f
#define BASELINE_EXCITEMENT 0.14f

static float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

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

int stadium_point_in_lake(float x, float z, float margin)
{
    return (x >= STADIUM_LAKE_MIN_X - margin && x <= STADIUM_LAKE_MAX_X + margin && z >= STADIUM_LAKE_MIN_Z - margin &&
            z <= STADIUM_LAKE_MAX_Z + margin)
               ? 1
               : 0;
}

static int stadium_layout_obstacles(StadiumObstacle* out, int max_count)
{
    if (out == NULL || max_count <= 0) return 0;

    // Obstacle envelopes match the exact built architecture in stadium_mesh.c.
    // The Saarikenttä-style main stand behind home has an open back between its top balustrade (y=4.95)
    // and cantilevered canopy roof (y=7.6..8.7), so deck and roof are modeled as separate solid boxes.
    static const StadiumObstacle BOXES[] = {
        // Left wing grandstand
        {STADIUM_LEFT_WALL_X - STADIUM_STAND_DEPTH, STADIUM_LEFT_WALL_X, 0.0f, 5.4f, STADIUM_WING_MIN_Z,
         STADIUM_WING_MAX_Z},
        // Right wing grandstand
        {STADIUM_RIGHT_WALL_X, STADIUM_RIGHT_WALL_X + STADIUM_STAND_DEPTH, 0.0f, 5.4f, STADIUM_WING_MIN_Z,
         STADIUM_WING_MAX_Z},
        // Left angled horseshoe corner (joins left wing at (-50, +8) to main stand at (-27, +20))
        {-52.0f, STADIUM_MAIN_MIN_X, 0.0f, 5.4f, 10.5f, 26.5f},
        // Right angled horseshoe corner (joins main stand at (+27, +20) to right wing at (+50, +8))
        {STADIUM_MAIN_MAX_X, 52.0f, 0.0f, 5.4f, 10.5f, 26.5f},
        // Main stand behind home: stepped seating deck (3 accurate height tiers matching stadium_mesh.c)
        {STADIUM_MAIN_MIN_X, STADIUM_MAIN_MAX_X, 0.0f, 2.20f, STADIUM_MAIN_FRONT_Z, STADIUM_MAIN_FRONT_Z + 4.0f},
        {STADIUM_MAIN_MIN_X, STADIUM_MAIN_MAX_X, 0.0f, 3.80f, STADIUM_MAIN_FRONT_Z + 4.0f, STADIUM_MAIN_FRONT_Z + 8.0f},
        {STADIUM_MAIN_MIN_X, STADIUM_MAIN_MAX_X, 0.0f, 4.95f, STADIUM_MAIN_FRONT_Z + 8.0f,
         STADIUM_MAIN_FRONT_Z + STADIUM_STAND_DEPTH},
        // Main stand behind home: cantilevered timber canopy roof (open sightline underneath)
        {STADIUM_MAIN_MIN_X - 1.0f, STADIUM_MAIN_MAX_X + 1.0f, 8.0f, 9.3f, STADIUM_MAIN_FRONT_Z + 0.3f,
         STADIUM_MAIN_FRONT_Z + STADIUM_STAND_DEPTH + 0.8f},
        // Back outfield low boards
        {STADIUM_LEFT_WALL_X, STADIUM_RIGHT_WALL_X, 0.0f, STADIUM_BOARD_HEIGHT, STADIUM_BACK_BOARD_Z - 1.0f,
         STADIUM_BACK_BOARD_Z},
        // Left outfield low boards
        {STADIUM_LEFT_WALL_X - 1.0f, STADIUM_LEFT_WALL_X, 0.0f, STADIUM_BOARD_HEIGHT, STADIUM_BACK_BOARD_Z,
         STADIUM_WING_MIN_Z},
        // Right outfield low boards
        {STADIUM_RIGHT_WALL_X, STADIUM_RIGHT_WALL_X + 1.0f, 0.0f, STADIUM_BOARD_HEIGHT, STADIUM_BACK_BOARD_Z,
         STADIUM_WING_MIN_Z},
        // Far-end scoreboard + pillars
        {STADIUM_SCOREBOARD_X - STADIUM_SCOREBOARD_WIDTH * 0.5f - 0.8f,
         STADIUM_SCOREBOARD_X + STADIUM_SCOREBOARD_WIDTH * 0.5f + 0.8f, 0.0f,
         STADIUM_SCOREBOARD_BOTTOM_Y + STADIUM_SCOREBOARD_HEIGHT + 0.8f, STADIUM_SCOREBOARD_Z - 1.2f,
         STADIUM_SCOREBOARD_Z + 0.8f},
        // Single Finnish flagpole left of the scoreboard
        {STADIUM_FLAGPOLE_X - 0.8f, STADIUM_FLAGPOLE_X + 0.8f, 0.0f, STADIUM_FLAGPOLE_HEIGHT + 0.5f,
         STADIUM_FLAGPOLE_Z - 0.8f, STADIUM_FLAGPOLE_Z + 0.8f},
        // Far lakeside wooden church
        {STADIUM_CHURCH_X - 14.0f, STADIUM_CHURCH_X + 14.0f, 0.0f, 37.0f, STADIUM_CHURCH_Z - 14.0f,
         STADIUM_CHURCH_Z + 14.0f},
    };

    const int total = (int)(sizeof(BOXES) / sizeof(BOXES[0]));
    const int n = (total < max_count) ? total : max_count;
    for (int i = 0; i < n; i++) {
        out[i] = BOXES[i];
    }
    return n;
}

int stadium_segment_hits_box(Vector3D a, Vector3D b, StadiumObstacle box)
{
    const float o[3] = {a.x, a.y, a.z};
    const float d[3] = {b.x - a.x, b.y - a.y, b.z - a.z};
    const float mn[3] = {box.min_x, box.min_y, box.min_z};
    const float mx[3] = {box.max_x, box.max_y, box.max_z};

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

int stadium_layout_clear_view(Vector3D eye, Vector3D target)
{
    StadiumObstacle boxes[STADIUM_MAX_OBSTACLES];
    int count = stadium_layout_obstacles(boxes, STADIUM_MAX_OBSTACLES);
    for (int i = 0; i < count; i++) {
        if (stadium_segment_hits_box(eye, target, boxes[i])) {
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
    int cols, StadiumAllegiance allegiance, unsigned int salt
)
{
    const float seat_base_y = STADIUM_BASE_Y + 0.18f;
    const float yaw = (outward_sign < 0.0f) ? (-0.5f * (float)PI) : (0.5f * (float)PI);

    for (int r = 0; r < rows && *count < max_seats; r++) {
        for (int c = 0; c < cols && *count < max_seats; c++) {
            unsigned int key = salt + (unsigned int)(r * 97 + c * 17);
            unsigned int h = hash_u32(key);
            if ((h % 100u) < 16u) continue;
            if (c == cols / 2) continue;

            float t = ((float)c + 0.5f) / (float)cols;
            float jitter_z = (hash_unit(key + 3u) - 0.5f) * 0.9f;
            float x = front_x + outward_sign * (1.10f + (float)r * STADIUM_ROW_DEPTH);
            float y = seat_base_y + (float)r * STADIUM_ROW_RISE;
            float z = z0 + t * (z1 - z0) + jitter_z;

            StadiumSeat s;
            s.position = (Vector3D){x, y, z};
            s.yaw_rad = yaw + (hash_unit(key + 7u) - 0.5f) * 0.14f;
            s.seed = hash_unit(key + 11u);
            s.allegiance = allegiance;
            s.shirt_role = pick_shirt_role(allegiance, h >> 8);
            out[(*count)++] = s;
        }
    }
}

static void add_corner_seats(
    StadiumSeat* out, int* count, int max_seats, float cx, float cz, float yaw_rad, float half_len, int rows, int cols,
    StadiumAllegiance allegiance, unsigned int salt
)
{
    const float seat_base_y = STADIUM_BASE_Y + 0.18f;
    const float cos_y = cosf(yaw_rad);
    const float sin_y = sinf(yaw_rad);

    for (int r = 0; r < rows && *count < max_seats; r++) {
        for (int c = 0; c < cols && *count < max_seats; c++) {
            unsigned int key = salt + (unsigned int)(r * 89 + c * 19);
            unsigned int h = hash_u32(key);
            if ((h % 100u) < 22u) continue;

            float t = ((float)c + 0.5f) / (float)cols;
            float lx = -half_len + t * (2.0f * half_len) + (hash_unit(key + 5u) - 0.5f) * 0.7f;
            float lz = 1.10f + (float)r * STADIUM_ROW_DEPTH;
            float y = seat_base_y + (float)r * STADIUM_ROW_RISE;

            StadiumSeat s;
            s.position = (Vector3D){cx + lx * cos_y + lz * sin_y, y, cz - lx * sin_y + lz * cos_y};
            s.yaw_rad = yaw_rad + (hash_unit(key + 9u) - 0.5f) * 0.12f;
            s.seed = hash_unit(key + 13u);
            s.allegiance = allegiance;
            s.shirt_role = pick_shirt_role(allegiance, h >> 8);
            out[(*count)++] = s;
        }
    }
}

static void add_main_stand_seats(
    StadiumSeat* out, int* count, int max_seats, float x0, float x1, float front_z, int rows, int cols,
    unsigned int salt
)
{
    const float seat_base_y = STADIUM_BASE_Y + 0.18f;

    for (int r = 0; r < rows && *count < max_seats; r++) {
        for (int c = 0; c < cols && *count < max_seats; c++) {
            unsigned int key = salt + (unsigned int)(r * 131 + c * 23);
            unsigned int h = hash_u32(key);
            if ((h % 100u) < 18u) continue;
            if (c == cols / 3 || c == (2 * cols) / 3) continue;

            float t = ((float)c + 0.5f) / (float)cols;
            float jitter_x = (hash_unit(key + 5u) - 0.5f) * 0.75f;
            float x = x0 + t * (x1 - x0) + jitter_x;
            float y = seat_base_y + (float)r * STADIUM_ROW_RISE;
            float z = front_z + 1.10f + (float)r * STADIUM_ROW_DEPTH;

            StadiumAllegiance alleg = (t < 0.72f) ? STADIUM_ALLEGIANCE_HOME : STADIUM_ALLEGIANCE_NEUTRAL;
            StadiumSeat s;
            s.position = (Vector3D){x, y, z};
            s.yaw_rad = (hash_unit(key + 9u) - 0.5f) * 0.14f;
            s.seed = hash_unit(key + 13u);
            s.allegiance = alleg;
            s.shirt_role = pick_shirt_role(alleg, h >> 8);
            out[(*count)++] = s;
        }
    }
}

int stadium_layout_generate_seats(StadiumSeat* out, int max_seats)
{
    if (out == NULL || max_seats <= 0) return 0;

    int count = 0;
    const int rows = STADIUM_TIER_COUNT;

    // Left wing (home supporters flanking 1st & 3rd base)
    add_wing_seats(
        out, &count, max_seats, STADIUM_LEFT_WALL_X, -1.0f, STADIUM_WING_MIN_Z + 2.5f, STADIUM_WING_MAX_Z - 2.5f, rows,
        19, STADIUM_ALLEGIANCE_HOME, 1001u
    );
    // Right wing (visiting supporters & neutral fans flanking 2nd base)
    add_wing_seats(
        out, &count, max_seats, STADIUM_RIGHT_WALL_X, 1.0f, STADIUM_WING_MIN_Z + 2.5f, STADIUM_WING_MAX_Z - 2.5f, rows,
        19, STADIUM_ALLEGIANCE_AWAY, 4007u
    );
    // Angled horseshoe corners wrapping smoothly around home
    add_corner_seats(out, &count, max_seats, -38.5f, 14.0f, -0.4809f, 9.5f, rows, 7, STADIUM_ALLEGIANCE_HOME, 5501u);
    add_corner_seats(out, &count, max_seats, 38.5f, 14.0f, 0.4809f, 9.5f, rows, 7, STADIUM_ALLEGIANCE_NEUTRAL, 6103u);
    // Roofed main stand behind home
    add_main_stand_seats(
        out, &count, max_seats, STADIUM_MAIN_MIN_X + 2.5f, STADIUM_MAIN_MAX_X - 2.5f, STADIUM_MAIN_FRONT_Z, rows, 17,
        7013u
    );
    return count;
}

static void try_add_tree(
    StadiumTree* out, int* count, int max_trees, float x, float y, float z, float scale, float twist, int is_birch
)
{
    if (*count >= max_trees) return;
    // Never place a tree in the lake or within a 7-unit shoreline strip of the water.
    if (stadium_point_in_lake(x, z, 7.0f)) return;
    // Never place a tree inside the stadium interior or stands footprint.
    if (x > STADIUM_LEFT_WALL_X - 13.0f && x < STADIUM_RIGHT_WALL_X + 13.0f && z > STADIUM_BACK_BOARD_Z - 4.0f &&
        z < STADIUM_MAIN_FRONT_Z + 14.0f) {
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

int stadium_layout_generate_trees(StadiumTree* out, int max_trees)
{
    if (out == NULL || max_trees <= 0) return 0;

    int count = 0;

    // Calm, breathable Finnish countryside (~34 trees): evenly spaced with gentle organic jitter and
    // natural asymmetry so the rolling hills, shimmering lake, and wooden church breathe cleanly.

    // 1. Back-left & center-left horizon treeline (strictly clear of the lake & church vista).
    for (int i = 0; i < 9; i++) {
        float t = (float)i / 8.0f;
        float x = -124.0f + t * 116.0f + (hash_unit((unsigned int)i * 11u + 1u) - 0.5f) * 7.0f;
        float depth = ((i % 2) == 0) ? 0.0f : 12.0f;
        float z = STADIUM_BACK_BOARD_Z - 9.0f - depth - hash_unit((unsigned int)i * 17u + 3u) * 8.0f;
        float scale = 1.18f + hash_unit((unsigned int)i * 23u + 5u) * 0.52f;
        float twist = hash_unit((unsigned int)i * 29u + 7u) * 6.283f;
        try_add_tree(out, &count, max_trees, x, 0.0f, z, scale, twist, (i % 3) == 1);
    }

    // 2. Deeper back-left pines for gentle silhouette depth (leaving airy gaps to the hills).
    for (int i = 0; i < 5; i++) {
        float t = (float)i / 4.0f;
        float x = -130.0f + t * 110.0f + (hash_unit((unsigned int)i * 31u + 5u) - 0.5f) * 9.0f;
        float z = -158.0f - hash_unit((unsigned int)i * 37u + 9u) * 18.0f;
        float scale = 1.42f + hash_unit((unsigned int)i * 41u + 13u) * 0.45f;
        float twist = hash_unit((unsigned int)i * 43u + 17u) * 6.283f;
        try_add_tree(out, &count, max_trees, x, 0.2f, z, scale, twist, (i % 4) == 2);
    }

    // 3. Calm near-bank grove right of the lake vista (strictly in front of the water's edge).
    static const float RIGHT_BANK[][4] = {
        {96.0f, -131.0f, 1.38f, 0.0f},
        {114.0f, -128.0f, 1.24f, 1.0f},
        {132.0f, -133.0f, 1.48f, 0.0f},
    };
    for (int i = 0; i < 3; i++) {
        try_add_tree(
            out, &count, max_trees, RIGHT_BANK[i][0], 0.0f, RIGHT_BANK[i][1], RIGHT_BANK[i][2], (float)i * 1.4f,
            RIGHT_BANK[i][3] > 0.5f
        );
    }

    // 4. Dry far-shore grove framing the wooden parish church (z <= STADIUM_LAKE_MIN_Z - 9).
    static const float CHURCH_TREES[][4] = {
        {16.0f, -206.0f, 1.32f, 1.0f}, {31.0f, -211.0f, 1.48f, 0.0f},  {69.0f, -209.0f, 1.44f, 0.0f},
        {84.0f, -206.0f, 1.28f, 1.0f}, {103.0f, -210.0f, 1.52f, 0.0f},
    };
    const int n_ct = (int)(sizeof(CHURCH_TREES) / sizeof(CHURCH_TREES[0]));
    for (int i = 0; i < n_ct; i++) {
        try_add_tree(
            out, &count, max_trees, CHURCH_TREES[i][0], 2.25f, CHURCH_TREES[i][1], CHURCH_TREES[i][2], (float)i * 1.25f,
            CHURCH_TREES[i][3] > 0.5f
        );
    }

    // 5. Evenly-paced asymmetric meadow groves flanking the left and right sides of the ballpark.
    for (int i = 0; i < 6; i++) {
        float zl = -108.0f + (float)i * 25.0f + (hash_unit((unsigned int)i * 47u + 3u) - 0.5f) * 6.0f;
        float zr = -96.0f + (float)i * 25.0f + (hash_unit((unsigned int)i * 51u + 7u) - 0.5f) * 6.0f;
        float xl = ((zl < STADIUM_WING_MIN_Z) ? -66.0f : -74.0f) - hash_unit((unsigned int)i * 53u + 1u) * 18.0f;
        float xr = ((zr < STADIUM_WING_MIN_Z) ? 66.0f : 74.0f) + hash_unit((unsigned int)i * 59u + 2u) * 18.0f;
        float sl = 1.22f + hash_unit((unsigned int)i * 61u) * 0.48f;
        float sr = 1.20f + hash_unit((unsigned int)i * 67u) * 0.50f;
        try_add_tree(out, &count, max_trees, xl, 0.0f, zl, sl, (float)i * 1.1f, (i % 3) == 1);
        try_add_tree(out, &count, max_trees, xr, 0.0f, zr, sr, (float)i * 1.6f, (i % 3) == 2);
    }

    return count;
}

void crowd_mood_init(CrowdMood* mood)
{
    if (mood == NULL) return;
    mood->excitement = BASELINE_EXCITEMENT;
    mood->target_excitement = BASELINE_EXCITEMENT;
    mood->cheer_bias = 0.0f;
    mood->taputus = 0.0f;
    mood->clock_seconds = 0.0f;
}

void crowd_mood_after_tick(
    CrowdMood* mood, const TickFacts* facts, GameEventType announcement, int batting_team_slot, int scoring_threat
)
{
    if (mood == NULL) return;

    mood->clock_seconds += TICK_DT_SECONDS;
    const float batting_sign = (batting_team_slot == 0) ? 1.0f : -1.0f;

    // Gentle decay back toward a warm summer-evening baseline.
    mood->target_excitement += (BASELINE_EXCITEMENT - mood->target_excitement) * 0.015f;
    mood->cheer_bias *= 0.985f;

    if (facts != NULL) {
        if (facts->bat_met_ball) {
            if (mood->target_excitement < 0.52f) mood->target_excitement = 0.52f;
            mood->cheer_bias = clampf(mood->cheer_bias + batting_sign * 0.35f, -1.0f, 1.0f);
        }
        if (facts->ball_caught) {
            if (mood->target_excitement < 0.36f) mood->target_excitement = 0.36f;
        }
    }

    // Dramatic events from the referee's announcement (same tick-derived facts the HUD reads).
    switch (announcement) {
    case EVENT_RUN_SCORED:
    case EVENT_TWO_RUNS_SCORED:
        mood->target_excitement = 1.0f;
        mood->cheer_bias = batting_sign;
        break;
    case EVENT_OUT:
    case EVENT_INNING_ENDING:
        mood->target_excitement = 0.68f;
        mood->cheer_bias = -batting_sign;
        break;
    case EVENT_WOUNDED:
        mood->target_excitement = 0.56f;
        mood->cheer_bias = -batting_sign * 0.7f;
        break;
    case EVENT_BALL:
        if (mood->target_excitement < 0.42f) mood->target_excitement = 0.42f;
        mood->cheer_bias = batting_sign * 0.45f;
        break;
    case EVENT_OUT_OF_BOUNDS:
        if (mood->target_excitement < 0.30f) mood->target_excitement = 0.30f;
        break;
    default:
        break;
    }

    // Classic Finnish pesäpallo *taputus* (rhythmic clapping when a runner threatens to score from 3rd).
    float taputus_goal = scoring_threat ? 1.0f : 0.0f;
    mood->taputus += (taputus_goal - mood->taputus) * 0.08f;
    if (scoring_threat && mood->target_excitement < 0.32f) {
        mood->target_excitement = 0.32f;
    }

    // Smooth spring-like blend so crowd motion rises briskly and settles naturally.
    float rise = (mood->target_excitement > mood->excitement) ? 0.14f : 0.04f;
    mood->excitement = clampf(mood->excitement + (mood->target_excitement - mood->excitement) * rise, 0.0f, 1.0f);
}
