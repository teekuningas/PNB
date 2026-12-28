#include "surface.h"
#include <math.h>

// A bounce gives back half the speed into the surface. Along it, friction takes speed in proportion to how hard the
// ball struck, so a skimming ball loses little, and never more than the grip that sets it rolling. The three numbers
// together match measured bounces on sand turf and artificial grass.
#define BOUNCE_RESTITUTION 0.5f
#define BOUNCE_FRICTION 0.5f
#define BOUNCE_GRIP 0.4f

// Rolling costs 0.65 m/s every second: a hockey turf's ball-roll test, about ten metres from its ramp.
#define ROLL_DECELERATION 0.00026f

void surface_bounce(Vector3D* velocity, Vector3D normal)
{
    const float into = -(velocity->x * normal.x + velocity->y * normal.y + velocity->z * normal.z);
    if (into <= 0.0f) return; // already leaving

    const Vector3D along = {
        velocity->x + into * normal.x, velocity->y + into * normal.y, velocity->z + into * normal.z
    };
    const float along_speed = sqrtf(along.x * along.x + along.y * along.y + along.z * along.z);
    const float friction = BOUNCE_FRICTION * (1.0f + BOUNCE_RESTITUTION) * into;
    const float grip = BOUNCE_GRIP * along_speed;
    const float lost = friction < grip ? friction : grip;
    const float kept = along_speed > 0.0f ? 1.0f - lost / along_speed : 0.0f;
    const float back = BOUNCE_RESTITUTION * into;

    velocity->x = kept * along.x + back * normal.x;
    velocity->y = kept * along.y + back * normal.y;
    velocity->z = kept * along.z + back * normal.z;
}

bool surface_roll(Vector3D* velocity)
{
    const float speed = sqrtf(velocity->x * velocity->x + velocity->z * velocity->z);
    velocity->y = 0.0f;
    if (speed <= ROLL_DECELERATION) {
        velocity->x = 0.0f;
        velocity->z = 0.0f;
        return true;
    }
    const float kept = 1.0f - ROLL_DECELERATION / speed;
    velocity->x *= kept;
    velocity->z *= kept;
    return false;
}
