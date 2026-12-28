#include "throwing_physics.h"
#include "rating.h"

float throw_speed(float power, int power_rating)
{
    return power * (THROW_SPEED + THROW_SPEED_RATING_STEP * rating_from_middle(power_rating));
}

// Windup sizing: how long the physical windup for a declared power lasts. Once the power is known the engine
// releases when its clock reaches this — for BOTH producers. A human's clock starts earlier (with the
// target, running while it picks power on the client charge widget), so by the time its power arrives the
// windup has usually elapsed → immediate release. No producer's input reads this function or the clock; the
// screen draws the gather by them, fully wound as the ball leaves.
int throw_windup_total_frames(float power)
{
    if (power < THROW_POWER_MIN) power = THROW_POWER_MIN;
    if (power > 1.0f) power = 1.0f;
    float t = (power - THROW_POWER_MIN) / (1.0f - THROW_POWER_MIN);
    return THROW_WINDUP_MIN_FRAMES + (int)(t * (THROW_WINDUP_MAX_FRAMES - THROW_WINDUP_MIN_FRAMES));
}
