#include "ball_view.h"

#include <math.h>
#include <string.h>
#include "display.h"
#include "field.h"

// The ball keeps its real 7 cm size at every distance. Far out in the field, a subtle warm sunlit halo helps the eye
// track it without inflating the sphere or its shadow; the trail widens only gently with distance.
#define BALL_GLOW_FROM 20.0f
#define BALL_GLOW_FULL 55.0f
#define BALL_GLOW_ALPHA 0.42f
#define BALL_GLOW_SCREEN_RADIUS 0.0045f
#define BALL_GLOW_SEGMENTS 12
#define TRAIL_SCREEN_RADIUS 0.0020f
// How the marks look. The trail is warm white, as a sunlit ball is.
#define TRAIL_ALPHA 0.85f
#define TRAIL_FAINT_WEIGHT 0.22f
#define PUFF_BLOBS 3
#define DISC_SEGMENTS 10
#define SHADOW_DISC_SEGMENTS 16
// A ball higher than this casts a soft shadow under it, full by the second height: the planar shadow alone is a
// small hard spot far from a high ball, which the eye cannot tie to it.
#define SOFT_SHADOW_FROM 1.2f
#define SOFT_SHADOW_FULL 6.0f

static const float TRAIL_COLOR[3] = {1.0f, 0.97f, 0.90f};
static const float GLOW_COLOR[3] = {1.0f, 0.96f, 0.80f};
static const float SAND_DUST_ALBEDO[3] = {0.80f, 0.56f, 0.42f};

static float clampf(float v, float lo, float hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static float smoothstepf(float e0, float e1, float x)
{
    const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static Vector3D v_sub(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x - b.x, a.y - b.y, a.z - b.z};
}

static Vector3D v_add(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x + b.x, a.y + b.y, a.z + b.z};
}

static Vector3D v_scale(Vector3D a, float s)
{
    return (Vector3D){a.x * s, a.y * s, a.z * s};
}

static Vector3D v_lerp(Vector3D a, Vector3D b, float t)
{
    return (Vector3D){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

static Vector3D v_cross(Vector3D a, Vector3D b)
{
    return (Vector3D){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static float v_len(Vector3D a)
{
    return sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
}

static Vector3D v_norm(Vector3D a, Vector3D fallback)
{
    const float l = v_len(a);
    return (l > 1e-6f) ? v_scale(a, 1.0f / l) : fallback;
}

float ball_view_glow_strength(float distance)
{
    return smoothstepf(BALL_GLOW_FROM, BALL_GLOW_FULL, distance);
}

float ball_view_flight_weight(const BallInfo* ball)
{
    if (ball == NULL || ball->holder != -1 || ball->visible != 1 || ball->on_ground) return 0.0f;
    if (!ball->batted_in_flight) return TRAIL_FAINT_WEIGHT;
    // A batted ball: the harder it was hit, the crisper its trail, from a bunt's 15 m/s to a full swing's 45.
    const Vector3D v = ball->velocity;
    const float speed = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    return 0.55f + 0.45f * smoothstepf(0.3f, 0.9f, speed);
}

void ball_view_after_tick(BallView* view, const BallInfo* ball, const TickFacts* facts)
{
    if (view == NULL) return;
    if (facts != NULL && facts->world_reset) {
        memset(view, 0, sizeof(*view));
    }

    // Every puff grows older, and the spent ones leave.
    int kept = 0;
    for (int i = 0; i < view->puff_count; i++) {
        BallSandPuff p = view->puffs[i];
        p.ticks++;
        if (p.ticks < BALL_PUFF_TICKS) view->puffs[kept++] = p;
    }
    view->puff_count = kept;

    // The trail moves one tick older; the newest sample is the ball as this tick left it. A ball nobody tracks any
    // more marks nothing, so the trail retracts behind it.
    memmove(&view->trail[1], &view->trail[0], sizeof(BallTrailSample) * (BALL_TRAIL_TICKS - 1));
    if (ball != NULL) {
        const float weight = ball_view_flight_weight(ball);
        view->trail[0] = (BallTrailSample){
            .location = ball->location,
            .weight = weight,
            .batted = weight > 0.0f && ball->batted_in_flight,
            .visible = ball->holder == -1 && ball->visible == 1,
        };
    } else {
        view->trail[0] = (BallTrailSample){.location = view->trail[1].location, .weight = 0.0f, .visible = false};
    }
    if (view->trail_count < BALL_TRAIL_TICKS) view->trail_count++;

    // Sand is thrown up where the ball comes down on the field, never on the grass beyond its boards.
    if (ball != NULL && facts != NULL && facts->ball_bounced_ground && !ball->left_arena) {
        const Vector3D v = ball->velocity;
        const float speed = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
        if (view->puff_count == BALL_PUFFS) {
            memmove(&view->puffs[0], &view->puffs[1], sizeof(BallSandPuff) * (BALL_PUFFS - 1));
            view->puff_count--;
        }
        view->puffs[view->puff_count++] = (BallSandPuff){
            .location = {ball->location.x, 0.0f, ball->location.z},
            .strength = clampf(speed / 0.5f, 0.25f, 1.0f),
            .ticks = 0,
        };
    }
}

typedef struct {
    RenderEffectVertex* out;
    int count;
    int max;
} MarkWriter;

static void emit_triangle(
    MarkWriter* w, Vector3D a, const float ca[4], Vector3D b, const float cb[4], Vector3D c, const float cc[4]
)
{
    if (w->count + 3 > w->max) return;
    const Vector3D p[3] = {a, b, c};
    const float* col[3] = {ca, cb, cc};
    for (int i = 0; i < 3; i++) {
        RenderEffectVertex* v = &w->out[w->count++];
        v->pos[0] = p[i].x;
        v->pos[1] = p[i].y;
        v->pos[2] = p[i].z;
        memcpy(v->color, col[i], sizeof(v->color));
    }
}

// A soft disc: opaque as `rgba` at its centre and clear at its rim, spanned by the two unit axes.
static void emit_soft_disc(
    MarkWriter* w, Vector3D centre, Vector3D axis_u, Vector3D axis_v, float radius, const float rgba[4], int segments
)
{
    const float rim[4] = {rgba[0], rgba[1], rgba[2], 0.0f};
    for (int s = 0; s < segments; s++) {
        const float a0 = (float)s / (float)segments * 2.0f * (float)PI;
        const float a1 = (float)(s + 1) / (float)segments * 2.0f * (float)PI;
        const Vector3D p0 =
            v_add(centre, v_add(v_scale(axis_u, cosf(a0) * radius), v_scale(axis_v, sinf(a0) * radius)));
        const Vector3D p1 =
            v_add(centre, v_add(v_scale(axis_u, cosf(a1) * radius), v_scale(axis_v, sinf(a1) * radius)));
        emit_triangle(w, centre, rgba, p0, rim, p1, rim);
    }
}

// The trail through the remembered ball, from where it is drawn now back along its flight. Each segment is the flight
// of one tick and carries that tick's weight; it fades with age and narrows toward the tail, and is soft at its edges.
static void build_trail(MarkWriter* w, const BallView* view, float alpha, Vector3D eye)
{
    if (view->trail_count < 2) return;
    const int n = view->trail_count;
    for (int i = 0; i + 1 < n; i++) {
        const float weight = view->trail[i].weight;
        if (weight <= 0.0f) continue;
        // The newest end moves with the drawn ball; the oldest end slides after it, so the trail never steps.
        const Vector3D head =
            (i == 0) ? v_lerp(view->trail[1].location, view->trail[0].location, alpha) : view->trail[i].location;
        const Vector3D tail = (i + 2 == n) ? v_lerp(view->trail[i + 1].location, view->trail[i].location, alpha)
                                           : view->trail[i + 1].location;
        const float age_head = (i == 0) ? 0.0f : (float)i - alpha;
        const float age_tail = (float)(i + 1) - alpha;
        const float span = (float)(BALL_TRAIL_TICKS - 1);
        const float fade_head = powf(clampf(1.0f - age_head / span, 0.0f, 1.0f), 2.0f);
        const float fade_tail = powf(clampf(1.0f - age_tail / span, 0.0f, 1.0f), 2.0f);

        const Vector3D dir = v_sub(head, tail);
        if (v_len(dir) < 1e-4f) continue;
        const Vector3D side_head = v_norm(v_cross(dir, v_sub(head, eye)), (Vector3D){1.0f, 0.0f, 0.0f});
        const Vector3D side_tail = v_norm(v_cross(dir, v_sub(tail, eye)), side_head);
        const float radius_head = fmaxf(BALL_RADIUS, v_len(v_sub(head, eye)) * TRAIL_SCREEN_RADIUS);
        const float radius_tail = fmaxf(BALL_RADIUS, v_len(v_sub(tail, eye)) * TRAIL_SCREEN_RADIUS);
        const float width_head = 2.0f * radius_head * (0.4f + 0.6f * fade_head);
        const float width_tail = 2.0f * radius_tail * (0.4f + 0.6f * fade_tail);

        const float core_head[4] = {TRAIL_COLOR[0], TRAIL_COLOR[1], TRAIL_COLOR[2], TRAIL_ALPHA * weight * fade_head};
        const float core_tail[4] = {TRAIL_COLOR[0], TRAIL_COLOR[1], TRAIL_COLOR[2], TRAIL_ALPHA * weight * fade_tail};
        const float edge[4] = {TRAIL_COLOR[0], TRAIL_COLOR[1], TRAIL_COLOR[2], 0.0f};
        for (int side = -1; side <= 1; side += 2) {
            const Vector3D eh = v_add(head, v_scale(side_head, 0.5f * width_head * (float)side));
            const Vector3D et = v_add(tail, v_scale(side_tail, 0.5f * width_tail * (float)side));
            emit_triangle(w, head, core_head, tail, core_tail, et, edge);
            emit_triangle(w, head, core_head, et, edge, eh, edge);
        }
    }
}

// Each bounce throws up a few soft blobs of sand dust that rise, spread and settle within a second, lit as the sand
// is lit.
static void build_puffs(MarkWriter* w, const BallView* view, float alpha, Vector3D eye, const SceneLight* light)
{
    float dust[3];
    for (int c = 0; c < 3; c++) {
        const float sun = (c == 0) ? light->sun_color.r : ((c == 1) ? light->sun_color.g : light->sun_color.b);
        const float sky = (c == 0) ? light->sky_ambient.r : ((c == 1) ? light->sky_ambient.g : light->sky_ambient.b);
        dust[c] = clampf(SAND_DUST_ALBEDO[c] * (sky + sun * 0.7f), 0.0f, 1.0f);
    }
    for (int i = 0; i < view->puff_count; i++) {
        const BallSandPuff* p = &view->puffs[i];
        const float t = clampf(((float)p->ticks + alpha) / (float)BALL_PUFF_TICKS, 0.0f, 1.0f);
        const float opacity = 0.55f * p->strength * powf(1.0f - t, 1.5f) * clampf(t * 8.0f, 0.0f, 1.0f);
        if (opacity <= 0.0f) continue;
        const Vector3D to_eye = v_norm(v_sub(eye, p->location), (Vector3D){0.0f, 0.0f, 1.0f});
        const Vector3D right = v_norm(v_cross((Vector3D){0.0f, 1.0f, 0.0f}, to_eye), (Vector3D){1.0f, 0.0f, 0.0f});
        const Vector3D up = v_norm(v_cross(to_eye, right), (Vector3D){0.0f, 1.0f, 0.0f});
        const float rgba[4] = {dust[0], dust[1], dust[2], opacity};
        for (int b = 0; b < PUFF_BLOBS; b++) {
            const float angle = (float)b * 2.1f + (float)i * 0.7f;
            const float spread = 0.25f * t * p->strength;
            const Vector3D centre = {
                p->location.x + cosf(angle) * spread,
                0.07f + 0.44f * t * (0.6f + 0.4f * p->strength),
                p->location.z + sinf(angle) * spread,
            };
            const float radius = (0.12f + 0.46f * t) * (0.6f + 0.6f * p->strength);
            emit_soft_disc(w, centre, right, up, radius, rgba, DISC_SEGMENTS);
        }
    }
}

// A batted ball flying high casts a soft shadow where the sun puts it, wider and softer the higher it is.
static void build_soft_shadow(MarkWriter* w, const BallView* view, float alpha, const SceneLight* light)
{
    if (view->trail_count < 1 || !view->trail[0].batted) return;
    const Vector3D ball = (view->trail_count >= 2) ? v_lerp(view->trail[1].location, view->trail[0].location, alpha)
                                                   : view->trail[0].location;
    const float height = ball.y - SHADOW_HEIGHT;
    const float presence = smoothstepf(SOFT_SHADOW_FROM, SOFT_SHADOW_FULL, height);
    if (presence <= 0.0f) return;
    const float sun_y = fmaxf(light->sun_dir.y, 0.05f);
    const Vector3D centre = {
        ball.x - light->sun_dir.x / sun_y * height,
        SHADOW_HEIGHT,
        ball.z - light->sun_dir.z / sun_y * height,
    };
    const float rgba[4] = {
        light->shadow_color.r, light->shadow_color.g, light->shadow_color.b, light->shadow_opacity * 0.45f * presence
    };
    emit_soft_disc(
        w, centre, (Vector3D){1.0f, 0.0f, 0.0f}, (Vector3D){0.0f, 0.0f, 1.0f}, 0.29f + 0.07f * height, rgba,
        SHADOW_DISC_SEGMENTS
    );
}

// A loose ball far out in the field wears a soft sunlit halo facing the eye so it stays legible without scaling the
// 3D sphere beyond its true 7 cm size.
static void build_distance_glow(MarkWriter* w, const BallView* view, float alpha, Vector3D eye)
{
    if (view->trail_count < 1 || !view->trail[0].visible) return;
    const Vector3D ball = (view->trail_count >= 2 && view->trail[1].visible)
                              ? v_lerp(view->trail[1].location, view->trail[0].location, alpha)
                              : view->trail[0].location;
    const Vector3D to_eye = v_sub(eye, ball);
    const float distance = v_len(to_eye);
    const float strength = ball_view_glow_strength(distance);
    if (strength <= 0.0f) return;

    const Vector3D forward = v_norm(to_eye, (Vector3D){0.0f, 0.0f, 1.0f});
    const Vector3D right = v_norm(v_cross((Vector3D){0.0f, 1.0f, 0.0f}, forward), (Vector3D){1.0f, 0.0f, 0.0f});
    const Vector3D up = v_norm(v_cross(forward, right), (Vector3D){0.0f, 1.0f, 0.0f});
    const float radius = fmaxf(BALL_RADIUS * 2.0f, distance * BALL_GLOW_SCREEN_RADIUS);
    const float rgba[4] = {GLOW_COLOR[0], GLOW_COLOR[1], GLOW_COLOR[2], BALL_GLOW_ALPHA * strength};
    emit_soft_disc(w, ball, right, up, radius, rgba, BALL_GLOW_SEGMENTS);
}

int ball_view_build_marks(
    const BallView* view, double alpha, Vector3D eye, const SceneLight* light, RenderEffectVertex* out, int max_vertices
)
{
    if (view == NULL || light == NULL || out == NULL || max_vertices <= 0) return 0;
    MarkWriter w = {.out = out, .count = 0, .max = max_vertices};
    const float a = clampf((float)alpha, 0.0f, 1.0f);
    build_soft_shadow(&w, view, a, light);
    build_puffs(&w, view, a, eye, light);
    build_trail(&w, view, a, eye);
    build_distance_glow(&w, view, a, eye);
    return w.count;
}
