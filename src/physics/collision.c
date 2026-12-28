#include "collision.h"
#include "field_layout.h"
#include "foundation.h"
#include <math.h>
#include <stddef.h>

#define OBSTACLE_SURFACE_EPS 1e-4f
#define OBSTACLE_STOP_SPEED_SQ (0.01155f * 0.01155f)

int physics_check_ground_collision(float y_pos, float ground_level)
{
    return y_pos < ground_level;
}

ArenaBallBoundaryResult physics_resolve_arena_ball(
    const ArenaGeometry* arena, Vector3D prev_pos, Vector3D* position, Vector3D* velocity, float ball_radius,
    float damping_factor, int can_clear_fence
)
{
    if (arena == NULL || arena->wall_count <= 0 || position == NULL || velocity == NULL) {
        return ARENA_BALL_INSIDE;
    }

    int best_idx = -1;
    float best_t = 2.0f;
    float best_seg_err = 1e9f;

    for (int i = 0; i < arena->wall_count; i++) {
        const ArenaWall* w = &arena->walls[i];
        const float limit = w->d - ball_radius;
        const float s_curr = w->nx * position->x + w->nz * position->z - limit;
        if (s_curr <= 0.0f) continue;

        const float s_prev = w->nx * prev_pos.x + w->nz * prev_pos.z - limit;
        const float denom = s_curr - s_prev;
        float t = 0.0f;
        if (s_prev <= 0.0f && denom > 1e-7f) {
            t = -s_prev / denom;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
        }

        const float cx = prev_pos.x + t * (position->x - prev_pos.x);
        const float cz = prev_pos.z + t * (position->z - prev_pos.z);
        const float sx = w->x1 - w->x0;
        const float sz = w->z1 - w->z0;
        const float seg_len_sq = sx * sx + sz * sz;
        const float u = (seg_len_sq > 1e-7f) ? (((cx - w->x0) * sx + (cz - w->z0) * sz) / seg_len_sq) : 0.5f;
        const float seg_err = (u < 0.0f) ? -u : ((u > 1.0f) ? (u - 1.0f) : 0.0f);

        if (best_idx < 0 || t < best_t - 1e-4f || (fabsf(t - best_t) <= 1e-4f && seg_err < best_seg_err)) {
            best_idx = i;
            best_t = t;
            best_seg_err = seg_err;
        }
    }

    if (best_idx < 0) {
        return ARENA_BALL_INSIDE;
    }

    const float cross_y = prev_pos.y + best_t * (position->y - prev_pos.y);
    if (can_clear_fence && cross_y > arena->walls[best_idx].height) {
        return ARENA_BALL_LEFT_ARENA;
    }

    // Bounce off every violated wall plane (vn > 0 guard keeps collinear segments idempotent).
    for (int i = 0; i < arena->wall_count; i++) {
        const ArenaWall* w = &arena->walls[i];
        const float limit = w->d - ball_radius;
        if (w->nx * position->x + w->nz * position->z > limit) {
            const float vn = velocity->x * w->nx + velocity->z * w->nz;
            if (vn > 0.0f) {
                velocity->x -= (1.0f + damping_factor) * vn * w->nx;
                velocity->z -= (1.0f + damping_factor) * vn * w->nz;
            }
        }
    }

    *position = arena_clamp_point(arena, *position, ball_radius);
    return ARENA_BALL_BOUNCED_WALL;
}

typedef struct {
    int hit;
    float t;
    int axis;
    float sign;
    float o[3];
    float d[3];
    float mn[3];
    float mx[3];
} BoxSweepHit;

static BoxSweepHit test_ball_against_box(Vector3D prev_pos, Vector3D curr_pos, ArenaBox box, float r)
{
    BoxSweepHit res = {0};

    const float dax = prev_pos.x - box.cx;
    const float daz = prev_pos.z - box.cz;
    const float dbx = curr_pos.x - box.cx;
    const float dbz = curr_pos.z - box.cz;

    res.o[0] = dax * box.cos_yaw - daz * box.sin_yaw;
    res.o[1] = prev_pos.y;
    res.o[2] = dax * box.sin_yaw + daz * box.cos_yaw;

    const float e[3] = {
        dbx * box.cos_yaw - dbz * box.sin_yaw,
        curr_pos.y,
        dbx * box.sin_yaw + dbz * box.cos_yaw,
    };
    res.d[0] = e[0] - res.o[0];
    res.d[1] = e[1] - res.o[1];
    res.d[2] = e[2] - res.o[2];

    res.mn[0] = -(box.hx + r);
    res.mn[1] = box.min_y - r;
    res.mn[2] = -(box.hz + r);
    res.mx[0] = box.hx + r;
    res.mx[1] = box.max_y + r;
    res.mx[2] = box.hz + r;

    float tmin = 0.0f;
    float tmax = 1.0f;
    int hit_axis = -1;
    float hit_sign = 0.0f;

    for (int axis = 0; axis < 3; axis++) {
        if (fabsf(res.d[axis]) < 1e-7f) {
            if (res.o[axis] < res.mn[axis] || res.o[axis] > res.mx[axis]) {
                return res;
            }
        } else {
            const float inv = 1.0f / res.d[axis];
            float t1 = (res.mn[axis] - res.o[axis]) * inv;
            float t2 = (res.mx[axis] - res.o[axis]) * inv;
            float s1 = -1.0f;
            if (t1 > t2) {
                float tmp = t1;
                t1 = t2;
                t2 = tmp;
                s1 = 1.0f;
            }
            if (t1 > tmin) {
                tmin = t1;
                hit_axis = axis;
                hit_sign = s1;
            }
            if (t2 < tmax) {
                tmax = t2;
            }
            if (tmin > tmax) return res;
        }
    }

    if (tmax < 0.0f || tmin > 1.0f) return res;

    // Starting inside or resting on a face: resolve along shallowest penetration if moving into or inside the box.
    if (hit_axis < 0) {
        const int end_inside =
            (e[0] >= res.mn[0] && e[0] <= res.mx[0] && e[1] >= res.mn[1] && e[1] <= res.mx[1] && e[2] >= res.mn[2] &&
             e[2] <= res.mx[2]);
        if (!end_inside) return res;

        float best_pen = 1e9f;
        for (int axis = 0; axis < 3; axis++) {
            const float pen_lo = e[axis] - res.mn[axis];
            const float pen_hi = res.mx[axis] - e[axis];
            if (pen_lo < best_pen) {
                best_pen = pen_lo;
                hit_axis = axis;
                hit_sign = -1.0f;
            }
            if (pen_hi < best_pen) {
                best_pen = pen_hi;
                hit_axis = axis;
                hit_sign = 1.0f;
            }
        }
        tmin = 0.0f;
    }

    res.hit = 1;
    res.t = tmin;
    res.axis = hit_axis;
    res.sign = hit_sign;
    return res;
}

ArenaObstacleResult physics_resolve_arena_obstacles(
    const ArenaGeometry* arena, Vector3D prev_pos, Vector3D* position, Vector3D* velocity, float ball_radius,
    float wall_damping, float ground_damping_xz, float ground_damping_y, float bounce_threshold, float roll_slow_factor
)
{
    if (arena == NULL || arena->obstacle_count <= 0 || position == NULL || velocity == NULL) {
        return ARENA_OBSTACLE_NONE;
    }

    ArenaObstacleResult overall = ARENA_OBSTACLE_NONE;
    Vector3D seg_start = prev_pos;

    for (int iter = 0; iter < 2; iter++) {
        int best_idx = -1;
        BoxSweepHit best = {0};

        for (int i = 0; i < arena->obstacle_count; i++) {
            BoxSweepHit h = test_ball_against_box(seg_start, *position, arena->obstacles[i], ball_radius);
            if (h.hit && (best_idx < 0 || h.t < best.t)) {
                best_idx = i;
                best = h;
            }
        }

        if (best_idx < 0) break;

        const ArenaBox box = arena->obstacles[best_idx];
        float lpos[3];
        if (best.t > 0.0f) {
            lpos[0] = best.o[0] + best.t * best.d[0];
            lpos[1] = best.o[1] + best.t * best.d[1];
            lpos[2] = best.o[2] + best.t * best.d[2];
        } else {
            lpos[0] = best.o[0] + best.d[0];
            lpos[1] = best.o[1] + best.d[1];
            lpos[2] = best.o[2] + best.d[2];
        }

        if (best.sign > 0.0f) {
            lpos[best.axis] = best.mx[best.axis] + OBSTACLE_SURFACE_EPS;
        } else {
            lpos[best.axis] = best.mn[best.axis] - OBSTACLE_SURFACE_EPS;
        }

        float lvel[3] = {
            velocity->x * box.cos_yaw - velocity->z * box.sin_yaw,
            velocity->y,
            velocity->x * box.sin_yaw + velocity->z * box.cos_yaw,
        };

        ArenaObstacleResult step_res = ARENA_OBSTACLE_BOUNCED;
        if (best.axis == 1) {
            if (best.sign > 0.0f) {
                if (lvel[1] < -bounce_threshold) {
                    lvel[1] = -lvel[1] * ground_damping_y;
                    lvel[0] *= ground_damping_xz;
                    lvel[2] *= ground_damping_xz;
                } else if (lvel[1] <= 0.0f) {
                    lvel[1] = 0.0f;
                    lvel[0] *= roll_slow_factor;
                    lvel[2] *= roll_slow_factor;
                    if (lvel[0] * lvel[0] + lvel[2] * lvel[2] < OBSTACLE_STOP_SPEED_SQ) {
                        lvel[0] = 0.0f;
                        lvel[2] = 0.0f;
                        step_res = ARENA_OBSTACLE_STOPPED;
                    } else {
                        step_res = ARENA_OBSTACLE_RESTING;
                    }
                }
            } else if (lvel[1] > 0.0f) {
                lvel[1] = -lvel[1] * ground_damping_y;
            }
        } else {
            if (lvel[best.axis] * best.sign < 0.0f) {
                lvel[best.axis] = -lvel[best.axis] * wall_damping;
            }
        }

        // Rotate resolved local position and velocity back to world space.
        position->x = box.cx + lpos[0] * box.cos_yaw + lpos[2] * box.sin_yaw;
        position->y = lpos[1];
        position->z = box.cz - lpos[0] * box.sin_yaw + lpos[2] * box.cos_yaw;

        velocity->x = lvel[0] * box.cos_yaw + lvel[2] * box.sin_yaw;
        velocity->y = lvel[1];
        velocity->z = -lvel[0] * box.sin_yaw + lvel[2] * box.cos_yaw;

        overall = step_res;
        if (step_res == ARENA_OBSTACLE_STOPPED) break;
        seg_start = *position;
    }

    return overall;
}

int physics_constrain_fielder_to_arena(const ArenaGeometry* arena, Vector3D* position, Vector3D* velocity, float inset)
{
    if (arena == NULL || arena->wall_count <= 0 || position == NULL || velocity == NULL) {
        return 0;
    }

    int constrained = 0;
    for (int i = 0; i < arena->wall_count; i++) {
        const ArenaWall* w = &arena->walls[i];
        if (w->nx * position->x + w->nz * position->z > w->d - inset) {
            const float vn = velocity->x * w->nx + velocity->z * w->nz;
            if (vn > 0.0f) {
                velocity->x -= vn * w->nx;
                velocity->z -= vn * w->nz;
            }
            constrained = 1;
        }
    }

    if (constrained) {
        *position = arena_clamp_point(arena, *position, inset);
    }
    return constrained;
}
