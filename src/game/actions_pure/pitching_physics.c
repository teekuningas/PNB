#include "pitching_physics.h"
#include <math.h>
#include <stddef.h>
#include "ball_physics.h"
#include "field.h"
#include "foundation.h"

Vector3D pitch_velocity_from_aim(float power, float direction)
{
    Vector3D v;
    if (power < 0.0f) power = 0.0f;
    if (power > 1.0f) power = 1.0f;
    if (direction < -1.0f) direction = -1.0f;
    if (direction > 1.0f) direction = 1.0f;
    v.x = direction * PITCH_ANGLE_CONSTANT; // placement; 0 -> on the plate (oikea)
    v.y = PITCH_BASE_SPEED + power * PITCH_POWER_CONSTANT; // toss height
    v.z = 0.0f;
    return v;
}

int pitch_windup_crouch_frames(float power)
{
    if (power < 0.0f) power = 0.0f;
    if (power > 1.0f) power = 1.0f;
    return PITCH_WINDUP_DOWN_FRAMES + (int)(power * PITCH_WINDUP_HOLD_MAX);
}

int pitch_windup_total_frames(float power)
{
    return pitch_windup_crouch_frames(power) + PITCH_WINDUP_UP_FRAMES;
}

float pitch_plate_direction_half_width(float power)
{
    // For small horizontal launch speeds (|vx| << |vy|), lateral drift is linear in direction to a few
    // parts per million, so one `ball_landing_point` flight solves the exact on-plate half-width.
    const float probe = 0.05f;
    const BallInfo ball = {
        .location = {0.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f},
        .velocity = pitch_velocity_from_aim(power, probe),
        .moving = 1,
    };
    const float landed_x = fabsf(ball_landing_point(ball, NULL).x);
    if (landed_x <= EPSILON) return 1.0f;
    const float half = probe * (PLATE_WIDTH * 0.5f) / landed_x;
    return (half > 1.0f) ? 1.0f : half;
}
