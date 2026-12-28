#ifndef SURFACE_H
#define SURFACE_H

#include <stdbool.h>
#include "foundation.h"

/*
    What a surface does to a ball that meets it: the sand turf, the boards, a stand and a roof alike.

    Simplified on purpose: every surface is the same surface, and the ball does not remember its spin. Spin, when the
    game wants it, enters here (what the grip does) and in the air of ball_physics.c, and nowhere else.
*/

// A ball that bounces no faster than this rises less than two centimetres, and rolls: v^2 = 2 * g * 0.02 m.
#define BALL_SETTLE_SPEED 0.0125f

// The ball strikes a surface facing `normal` (unit length, out of the surface) and leaves it.
void surface_bounce(Vector3D* velocity, Vector3D normal);

// The ball rolls on level ground for one tick. True once it has stopped.
bool surface_roll(Vector3D* velocity);

#endif /* SURFACE_H */
