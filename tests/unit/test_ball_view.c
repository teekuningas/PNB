#include "test_helpers.h"
#include <math.h>
#include <string.h>
#include "ball_view.h"
#include "field.h"
#include "display.h"
#include "scene_light.h"

// The ball's marks: a trail whose strength is its flight's, sand thrown up only on the field, a soft shadow only under
// a high batted ball, and a reset that cuts them all.

#define MARK_VERTS 2048

static BallInfo loose_ball(Vector3D at, Vector3D velocity)
{
    BallInfo b;
    memset(&b, 0, sizeof(b));
    b.location = at;
    b.previous_location = at;
    b.velocity = velocity;
    b.visible = 1;
    b.moving = 1;
    b.holder = -1;
    b.released_by = -1;
    b.thrown_to = BASE_NONE;
    return b;
}

static float max_alpha(const RenderEffectVertex* v, int n)
{
    float m = 0.0f;
    for (int i = 0; i < n; i++)
        m = fmaxf(m, v[i].color[3]);
    return m;
}

// Fly the ball `ticks` ticks along its velocity, the view watching.
static void fly(BallView* view, BallInfo* b, int ticks)
{
    const TickFacts quiet = {0};
    for (int t = 0; t < ticks; t++) {
        b->previous_location = b->location;
        b->location.x += b->velocity.x;
        b->location.y += b->velocity.y;
        b->location.z += b->velocity.z;
        ball_view_after_tick(view, b, &quiet);
    }
}

int test_ball_view_marks_a_flight_by_its_kind(void)
{
    BallInfo hit = loose_ball((Vector3D){0, 2, 0}, (Vector3D){0.0f, 0.2f, -0.9f});
    hit.batted_in_flight = 1;
    BallInfo soft_hit = hit;
    soft_hit.velocity = (Vector3D){0.0f, 0.05f, -0.25f};
    BallInfo pitch = loose_ball((Vector3D){0, 2, 0}, (Vector3D){0.0f, 0.12f, 0.0f});
    pitch.pitch_in_flight = 1;
    BallInfo throw_ball = loose_ball((Vector3D){0, 2, 0}, (Vector3D){0.6f, 0.0f, 0.0f});
    throw_ball.thrown_to = BASE_FIRST;
    BallInfo held = hit;
    held.holder = 3;
    BallInfo rolling = hit;
    rolling.on_ground = 1;

    ASSERT(ball_view_flight_weight(&hit) > 0.95f, "a hard hit marks the air crisply");
    ASSERT(ball_view_flight_weight(&soft_hit) >= 0.55f, "any hit marks it more than a pitch or a throw");
    ASSERT(ball_view_flight_weight(&soft_hit) < ball_view_flight_weight(&hit), "the harder the hit, the crisper");
    ASSERT(ball_view_flight_weight(&pitch) < 0.3f && ball_view_flight_weight(&pitch) > 0.0f, "a pitch is faint");
    ASSERT_TRUE(ball_view_flight_weight(&throw_ball) == ball_view_flight_weight(&pitch), "a throw is as faint");
    ASSERT_TRUE(ball_view_flight_weight(&held) == 0.0f, "a held ball marks nothing");
    ASSERT_TRUE(ball_view_flight_weight(&rolling) == 0.0f, "a rolling ball marks nothing");

    // Drawn, the hit's trail is far stronger than the pitch's.
    const SceneLight light = scene_light_summer_evening();
    const Vector3D eye = {0.0f, 6.0f, 14.0f};
    static RenderEffectVertex v[MARK_VERTS];
    BallView hit_view = {0};
    fly(&hit_view, &hit, 8);
    const int n_hit = ball_view_build_marks(&hit_view, 0.5, eye, &light, v, MARK_VERTS);
    ASSERT(n_hit > 0, "a hit draws a trail");
    const float hit_alpha = max_alpha(v, n_hit);
    BallView pitch_view = {0};
    fly(&pitch_view, &pitch, 8);
    const int n_pitch = ball_view_build_marks(&pitch_view, 0.5, eye, &light, v, MARK_VERTS);
    ASSERT(n_pitch > 0, "a pitch draws a trail");
    ASSERT(max_alpha(v, n_pitch) < 0.4f * hit_alpha, "the pitch's trail is a faint one beside the hit's");
    return TEST_PASSED;
}

int test_ball_view_trail_retracts_behind_a_caught_ball_and_a_reset_cuts(void)
{
    const SceneLight light = scene_light_summer_evening();
    const Vector3D eye = {0.0f, 6.0f, 14.0f};
    static RenderEffectVertex v[MARK_VERTS];
    BallView view = {0};
    BallInfo b = loose_ball((Vector3D){0, 1.5f, 0}, (Vector3D){0.0f, 0.0f, -0.5f});
    b.batted_in_flight = 1;
    fly(&view, &b, 10);
    ASSERT(ball_view_build_marks(&view, 0.0, eye, &light, v, MARK_VERTS) > 0, "the flight is marked");

    // Caught: the trail shortens tick by tick and is gone within its length.
    b.holder = 7;
    int previous = ball_view_build_marks(&view, 0.0, eye, &light, v, MARK_VERTS);
    for (int t = 0; t < BALL_TRAIL_TICKS; t++) {
        fly(&view, &b, 1);
        const int now = ball_view_build_marks(&view, 0.0, eye, &light, v, MARK_VERTS);
        ASSERT(now <= previous, "a caught ball's trail never grows");
        previous = now;
    }
    ASSERT_EQ(0, previous, "a caught ball's trail is gone within its length");

    // A reset cuts at once, whatever was flying: nothing streaks from where the ball was to where it is put.
    b.holder = -1;
    fly(&view, &b, 6);
    const TickFacts reset = {.world_reset = true, .ball_bounced_ground = false};
    BallInfo put = loose_ball((Vector3D){-8.4f, 1.75f, -0.95f}, (Vector3D){0.0f, 0.05f, 0.0f});
    ball_view_after_tick(&view, &put, &reset);
    ASSERT_EQ(1, view.trail_count, "a reset leaves only the ball where it was put");
    ASSERT_EQ(0, view.puff_count, "a reset clears the sand");
    ASSERT_EQ(0, ball_view_build_marks(&view, 0.5, eye, &light, v, MARK_VERTS), "nothing is drawn across the cut");
    return TEST_PASSED;
}

int test_ball_view_throws_sand_only_where_the_ball_lands_on_the_field(void)
{
    BallView view = {0};
    BallInfo b = loose_ball((Vector3D){4.0f, 0.1f, -20.0f}, (Vector3D){0.0f, 0.2f, -0.4f});
    b.batted_in_flight = 1;
    const TickFacts bounce = {.ball_bounced_ground = true};
    const TickFacts quiet = {0};
    ball_view_after_tick(&view, &b, &bounce);
    ASSERT_EQ(1, view.puff_count, "a bounce on the field throws up sand");
    ASSERT(
        fabsf(view.puffs[0].location.x - 4.0f) < 1e-4f && fabsf(view.puffs[0].location.z + 20.0f) < 1e-4f,
        "where the ball came down"
    );

    BallInfo outside = b;
    outside.left_arena = 1;
    ball_view_after_tick(&view, &outside, &bounce);
    ASSERT_EQ(1, view.puff_count, "the grass beyond the boards throws up no sand");

    for (int t = 0; t < BALL_PUFF_TICKS; t++)
        ball_view_after_tick(&view, &b, &quiet);
    ASSERT_EQ(0, view.puff_count, "the sand settles within its time");

    for (int t = 0; t < BALL_PUFFS + 3; t++)
        ball_view_after_tick(&view, &b, &bounce);
    ASSERT_EQ(BALL_PUFFS, view.puff_count, "a run of bounces keeps the newest puffs");
    return TEST_PASSED;
}

static int vertices_on_the_ground(const RenderEffectVertex* v, int n, float* x, float* z)
{
    int count = 0;
    *x = 0.0f;
    *z = 0.0f;
    for (int i = 0; i < n; i++) {
        if (fabsf(v[i].pos[1] - SHADOW_HEIGHT) < 1e-5f) {
            *x += v[i].pos[0];
            *z += v[i].pos[2];
            count++;
        }
    }
    if (count > 0) {
        *x /= (float)count;
        *z /= (float)count;
    }
    return count;
}

int test_ball_view_soft_shadow_lies_under_a_high_batted_ball_along_the_sun(void)
{
    const SceneLight light = scene_light_summer_evening();
    const Vector3D eye = {0.0f, 6.0f, 14.0f};
    static RenderEffectVertex v[MARK_VERTS];
    float x, z;

    BallView high = {0};
    BallInfo fly_ball = loose_ball((Vector3D){2.0f, 8.0f, -30.0f}, (Vector3D){0.0f, 0.0f, 0.0f});
    fly_ball.batted_in_flight = 1;
    ball_view_after_tick(&high, &fly_ball, &(TickFacts){0});
    ball_view_after_tick(&high, &fly_ball, &(TickFacts){0});
    const int n = ball_view_build_marks(&high, 1.0, eye, &light, v, MARK_VERTS);
    ASSERT(vertices_on_the_ground(v, n, &x, &z) > 0, "a high batted ball casts a soft shadow");
    const float h = 8.0f - SHADOW_HEIGHT;
    const float sx = 2.0f - light.sun_dir.x / light.sun_dir.y * h;
    const float sz = -30.0f - light.sun_dir.z / light.sun_dir.y * h;
    ASSERT(fabsf(x - sx) < 0.05f && fabsf(z - sz) < 0.05f, "where the sun puts it, as the planar shadow is");

    BallView low = {0};
    BallInfo grounder = fly_ball;
    grounder.location.y = 0.4f;
    ball_view_after_tick(&low, &grounder, &(TickFacts){0});
    ball_view_after_tick(&low, &grounder, &(TickFacts){0});
    const int n_low = ball_view_build_marks(&low, 1.0, eye, &light, v, MARK_VERTS);
    ASSERT_EQ(0, vertices_on_the_ground(v, n_low, &x, &z), "a low ball has only its planar shadow");

    BallView pitched = {0};
    BallInfo pitch = fly_ball;
    pitch.batted_in_flight = 0;
    pitch.pitch_in_flight = 1;
    ball_view_after_tick(&pitched, &pitch, &(TickFacts){0});
    ball_view_after_tick(&pitched, &pitch, &(TickFacts){0});
    const int n_pitch = ball_view_build_marks(&pitched, 1.0, eye, &light, v, MARK_VERTS);
    ASSERT_EQ(0, vertices_on_the_ground(v, n_pitch, &x, &z), "a pitch rising as high casts no soft shadow");
    return TEST_PASSED;
}

// Close by, the ball needs no glow (it reads cleanly at its true 7 cm size); far out in the field, a subtle sunlit
// halo rises smoothly so the eye can track it without inflating the sphere, and vanishes the moment it is held.
int test_ball_view_drawn_ball_stays_visible(void)
{
    ASSERT_FLOAT_EQ(0.0f, ball_view_glow_strength(10.0f), 1e-6f, "close by there is no glow");
    float last = 0.0f;
    for (float distance = 1.0f; distance < 150.0f; distance += 1.0f) {
        const float strength = ball_view_glow_strength(distance);
        ASSERT(strength >= last && strength <= 1.0f, "the glow rises smoothly with distance and never exceeds 1");
        last = strength;
    }
    ASSERT_FLOAT_EQ(
        1.0f, ball_view_glow_strength(80.0f), 1e-6f, "far out in the outfield the glow is at full strength"
    );

    const SceneLight light = scene_light_summer_evening();
    const Vector3D eye = {0.0f, 6.0f, 14.0f};
    static RenderEffectVertex v[MARK_VERTS];

    // A rolling ball far in the outfield has no trail, yet emits its subtle distance halo.
    BallView view = {0};
    BallInfo far_roller = loose_ball((Vector3D){0.0f, BALL_RADIUS, -65.0f}, (Vector3D){0.0f, 0.0f, -0.05f});
    far_roller.on_ground = 1;
    ball_view_after_tick(&view, &far_roller, &(TickFacts){0});
    ASSERT(ball_view_build_marks(&view, 1.0, eye, &light, v, MARK_VERTS) > 0, "a distant loose ball emits a glow");

    // Held by a fielder, the halo disappears immediately.
    far_roller.holder = 5;
    ball_view_after_tick(&view, &far_roller, &(TickFacts){0});
    ASSERT_EQ(0, ball_view_build_marks(&view, 1.0, eye, &light, v, MARK_VERTS), "a held ball emits no glow");
    return TEST_PASSED;
}
