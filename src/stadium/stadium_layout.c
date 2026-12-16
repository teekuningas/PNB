#include "stadium_layout.h"
#include "field_layout.h"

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
    ArenaGeometry arena;
    field_init_arena(&arena);
    return arena_point_in_lake(&arena, x, z, margin);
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
        {STADIUM_LEFT_WALL_X, STADIUM_RIGHT_WALL_X, 0.0f, STADIUM_BOARD_HEIGHT, STADIUM_BACK_BOARD_Z - 1.0f,
         STADIUM_BACK_BOARD_Z},
        {STADIUM_LEFT_WALL_X - 1.0f, STADIUM_LEFT_WALL_X, 0.0f, STADIUM_BOARD_HEIGHT, STADIUM_BACK_BOARD_Z,
         STADIUM_WING_MIN_Z},
        {STADIUM_RIGHT_WALL_X, STADIUM_RIGHT_WALL_X + 1.0f, 0.0f, STADIUM_BOARD_HEIGHT, STADIUM_BACK_BOARD_Z,
         STADIUM_WING_MIN_Z},
        {STADIUM_FLAGPOLE_X - 0.8f, STADIUM_FLAGPOLE_X + 0.8f, 0.0f, STADIUM_FLAGPOLE_HEIGHT + 0.5f,
         STADIUM_FLAGPOLE_Z - 0.8f, STADIUM_FLAGPOLE_Z + 0.8f},
        {-STADIUM_BENCH_X - STADIUM_DUGOUT_HALF_W - STADIUM_DUGOUT_OVERHANG,
         -STADIUM_BENCH_X + STADIUM_DUGOUT_HALF_W + STADIUM_DUGOUT_OVERHANG, 0.0f, STADIUM_DUGOUT_FRONT_Y + 0.1f,
         STADIUM_DUGOUT_FRONT_Z - STADIUM_DUGOUT_OVERHANG, STADIUM_DUGOUT_BACK_Z + STADIUM_DUGOUT_OVERHANG},
        {STADIUM_BENCH_X - STADIUM_DUGOUT_HALF_W - STADIUM_DUGOUT_OVERHANG,
         STADIUM_BENCH_X + STADIUM_DUGOUT_HALF_W + STADIUM_DUGOUT_OVERHANG, 0.0f, STADIUM_DUGOUT_FRONT_Y + 0.1f,
         STADIUM_DUGOUT_FRONT_Z - STADIUM_DUGOUT_OVERHANG, STADIUM_DUGOUT_BACK_Z + STADIUM_DUGOUT_OVERHANG},
        {STADIUM_CHURCH_X - 20.0f, STADIUM_CHURCH_X + 14.0f, 0.0f, 37.0f, STADIUM_CHURCH_Z - 14.0f,
         STADIUM_CHURCH_Z + 14.0f},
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
    int cols, StadiumAllegiance allegiance, unsigned int salt
)
{
    const float seat_base_y = STADIUM_BASE_Y + 0.18f;
    const float yaw = (outward_sign < 0.0f) ? (-0.5f * STADIUM_PI) : (0.5f * STADIUM_PI);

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
    // Angled horseshoe corners wrapping smoothly around home (same yaw as ArenaGeometry & stadium_mesh.c)
    const float corner_yaw =
        atan2f(STADIUM_MAIN_FRONT_Z - STADIUM_WING_MAX_Z, STADIUM_RIGHT_WALL_X - STADIUM_MAIN_MAX_X);
    add_corner_seats(
        out, &count, max_seats, -STADIUM_CORNER_CX, STADIUM_CORNER_CZ, -corner_yaw, 9.5f, rows, 7,
        STADIUM_ALLEGIANCE_HOME, 5501u
    );
    add_corner_seats(
        out, &count, max_seats, STADIUM_CORNER_CX, STADIUM_CORNER_CZ, corner_yaw, 9.5f, rows, 7,
        STADIUM_ALLEGIANCE_NEUTRAL, 6103u
    );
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

    // 2. Deeper back-left pines for gentle silhouette depth (staggered cleanly into the front-row gaps from home).
    for (int i = 0; i < 5; i++) {
        float t = (float)i / 4.0f;
        float x = -142.0f + t * 110.0f + (hash_unit((unsigned int)i * 31u + 5u) - 0.5f) * 9.0f;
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

    // 4. Dry far-shore grove framing the Alajärvi-inspired church & detached kellotapuli (z <= STADIUM_LAKE_MIN_Z - 9).
    static const float CHURCH_TREES[][4] = {
        {14.0f, -206.0f, 1.32f, 1.0f}, {25.0f, -211.0f, 1.48f, 0.0f},  {69.0f, -209.0f, 1.44f, 0.0f},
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

    // 6. Deeper side-meadow pines & birches so side camera angles see real forest depth out to the hills.
    static const float OUTER_SIDES[][4] = {
        {-122.0f, -68.0f, 1.44f, 0.0f}, {-138.0f, -18.0f, 1.32f, 1.0f}, {-118.0f, 22.0f, 1.48f, 0.0f},
        {122.0f, -62.0f, 1.42f, 0.0f},  {136.0f, -12.0f, 1.30f, 1.0f},  {118.0f, 24.0f, 1.46f, 0.0f},
    };
    const int n_os = (int)(sizeof(OUTER_SIDES) / sizeof(OUTER_SIDES[0]));
    for (int i = 0; i < n_os; i++) {
        try_add_tree(
            out, &count, max_trees, OUTER_SIDES[i][0], 0.0f, OUTER_SIDES[i][1], OUTER_SIDES[i][2], (float)i * 1.3f,
            OUTER_SIDES[i][3] > 0.5f
        );
    }

    // 7. Calm Finnish pine & birch grove across the country road behind the main stand (z >= 62, well behind
    // every batting/behind-home camera eye so reverse shots look grounded rather than empty).
    static const float BEHIND_HOME[][4] = {
        {-78.0f, 64.0f, 1.38f, 0.0f}, {-46.0f, 70.0f, 1.28f, 1.0f}, {-16.0f, 66.0f, 1.46f, 0.0f},
        {20.0f, 68.0f, 1.32f, 1.0f},  {52.0f, 64.0f, 1.44f, 0.0f},  {84.0f, 60.0f, 1.36f, 0.0f},
    };
    const int n_bh = (int)(sizeof(BEHIND_HOME) / sizeof(BEHIND_HOME[0]));
    for (int i = 0; i < n_bh; i++) {
        try_add_tree(
            out, &count, max_trees, BEHIND_HOME[i][0], 0.0f, BEHIND_HOME[i][1], BEHIND_HOME[i][2], (float)i * 1.7f,
            BEHIND_HOME[i][3] > 0.5f
        );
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
    mood->hush = 0.0f;
    mood->clock_seconds = 0.0f;
}

void crowd_mood_after_tick(CrowdMood* mood, const CrowdMoodInput* input)
{
    if (mood == NULL) return;

    const CrowdMoodInput empty = {0};
    const CrowdMoodInput* in = (input != NULL) ? input : &empty;

    mood->clock_seconds += TICK_DT_SECONDS;
    const float batting_sign = (in->batting_team_slot == 0) ? 1.0f : -1.0f;
    const float baseline = in->decisive_moment ? 0.22f : BASELINE_EXCITEMENT;

    // Gentle decay back toward a warm summer-evening baseline (slightly tenser in decisive moments).
    mood->target_excitement += (baseline - mood->target_excitement) * 0.015f;
    mood->cheer_bias *= 0.985f;

    if (in->facts != NULL) {
        if (in->facts->bat_met_ball) {
            if (mood->target_excitement < 0.52f) mood->target_excitement = 0.52f;
            mood->cheer_bias = clampf(mood->cheer_bias + batting_sign * 0.35f, -1.0f, 1.0f);
        }
        if (in->facts->ball_caught) {
            if (mood->target_excitement < 0.36f) mood->target_excitement = 0.36f;
        }
        if (in->facts->ball_splashed_lake) {
            if (mood->target_excitement < 0.48f) mood->target_excitement = 0.48f;
        }
    }

    if (in->free_walk_awarded) {
        if (mood->target_excitement < 0.58f) mood->target_excitement = 0.58f;
        mood->cheer_bias = batting_sign;
    } else if (in->facts != NULL && in->facts->verdicts.reached_base_safely) {
        if (mood->target_excitement < 0.52f) mood->target_excitement = 0.52f;
        mood->cheer_bias = batting_sign;
    }

    // Dramatic events from the referee's announcement (same tick-derived facts the HUD reads).
    switch (in->announcement) {
    case EVENT_RUN_SCORED:
    case EVENT_TWO_RUNS_SCORED:
    case EVENT_DECISIVE_RUN:
        mood->target_excitement = 1.0f;
        mood->cheer_bias = batting_sign;
        break;
    case EVENT_MATCH_ENDING:
        // The whole ground rises for the end of a match; which side cheers loudest is the celebration's, below.
        mood->target_excitement = 1.0f;
        break;
    case EVENT_OUT:
    case EVENT_INNING_ENDING:
        mood->target_excitement = 0.68f;
        mood->cheer_bias = -batting_sign;
        break;
    case EVENT_WOUNDED:
        mood->target_excitement = 0.56f;
        mood->cheer_bias = -batting_sign * 0.85f;
        break;
    case EVENT_BALL:
        if (mood->target_excitement < 0.42f) mood->target_excitement = 0.42f;
        mood->cheer_bias = batting_sign * 0.65f;
        break;
    case EVENT_OUT_OF_BOUNDS:
        if (mood->target_excitement < 0.30f) mood->target_excitement = 0.30f;
        break;
    default:
        break;
    }

    // For as long as the winners celebrate, the ground stays on its feet and their supporters cheer hardest.
    if (in->winner_bias != 0.0f) {
        if (mood->target_excitement < 0.9f) mood->target_excitement = 0.9f;
        mood->cheer_bias = clampf(in->winner_bias, -1.0f, 1.0f);
    }

    // Classic Finnish pesäpallo *taputus* (steady on 3rd-base threat, full-stadium during §40 ajolähtö or decisive
    // moments), gently leaning cheer_bias toward the batting team's supporters when neutral.
    float taputus_goal = 0.0f;
    if (in->scoring_threat) {
        taputus_goal = (in->ajolahto || in->decisive_moment) ? 1.0f : 0.58f;
        mood->cheer_bias += (batting_sign * 0.65f - mood->cheer_bias) * 0.04f;
    }
    mood->taputus += (taputus_goal - mood->taputus) * 0.08f;
    if (in->scoring_threat) {
        const float threat_floor = (in->ajolahto || in->decisive_moment) ? 0.40f : 0.32f;
        if (mood->target_excitement < threat_floor) {
            mood->target_excitement = threat_floor;
        }
    }

    // Sacred pre-pitch hush during lukkari windup and vertical pitch flight; snaps open on contact.
    const float hush_goal = (in->pitch_hush && !(in->facts != NULL && in->facts->bat_met_ball)) ? 1.0f : 0.0f;
    const float hush_rate = (hush_goal > mood->hush) ? 0.22f : 0.30f;
    mood->hush = clampf(mood->hush + (hush_goal - mood->hush) * hush_rate, 0.0f, 1.0f);

    // Smooth spring-like blend so crowd motion rises briskly and settles naturally.
    float rise = (mood->target_excitement > mood->excitement) ? 0.14f : 0.04f;
    mood->excitement = clampf(mood->excitement + (mood->target_excitement - mood->excitement) * rise, 0.0f, 1.0f);
}

void stadium_layout_ceremony_view(float seconds, Vector3D* eye, Vector3D* target)
{
    // Opens from the field looking back down into the ring with the main stand behind it, high enough to see the
    // trophy over the champions' shoulders, then turns once in ~100 s.
    const float radius = 10.5f;
    const float azimuth = (float)PI + 0.063f * seconds;
    *eye = (Vector3D){radius * sinf(azimuth), 5.4f + 0.4f * sinf(0.21f * seconds), radius * cosf(azimuth)};
    *target = (Vector3D){0.0f, 1.0f, 0.0f};
}
