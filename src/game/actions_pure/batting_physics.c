#include "batting_physics.h"
#include <math.h>
#include "rating.h"

float hit_speed(float power, int power_rating)
{
    return power * (HIT_SPEED + HIT_SPEED_RATING_STEP * rating_from_middle(power_rating));
}

Vector3D batted_ball_velocity(float heading, float loft, float speed)
{
    const float forward = speed * cosf(loft);
    return (Vector3D){forward * sinf(heading), speed * sinf(loft), -forward * cosf(heading)};
}
