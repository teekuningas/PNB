#include "running.h"
#include <math.h>
#include "field.h"

float running_speed_next(float speed, float top_speed)
{
    return fminf(speed + RUN_ACCELERATION, top_speed);
}

// How many whole ticks he still gains a full step of speed, and how far they take him.
static float gaining_ticks(float speed, float top_speed)
{
    return fmaxf(0.0f, floorf((top_speed - speed) / RUN_ACCELERATION));
}

static float metres_while_gaining(float speed, float ticks)
{
    return ticks * speed + 0.5f * RUN_ACCELERATION * ticks * (ticks + 1.0f);
}

float running_metres(float speed, float top_speed, float ticks)
{
    const float gaining = fminf(ticks, gaining_ticks(speed, top_speed));
    return metres_while_gaining(speed, gaining) + (ticks - gaining) * top_speed;
}

float running_ticks(float speed, float top_speed, float metres)
{
    if (metres <= 0.0f) return 0.0f;
    const float gaining = gaining_ticks(speed, top_speed);
    const float gained = metres_while_gaining(speed, gaining);
    if (metres >= gained) return gaining + (metres - gained) / top_speed;
    const float b = speed + 0.5f * RUN_ACCELERATION;
    return (sqrtf(b * b + 2.0f * RUN_ACCELERATION * metres) - b) / RUN_ACCELERATION;
}

float running_speed_toward(float vx, float vz, float dx, float dz)
{
    const float way = hypotf(dx, dz);
    if (way <= 0.0f) return 0.0f;
    return fmaxf(0.0f, (vx * dx + vz * dz) / way);
}
