#ifndef BATTING_PHYSICS_H
#define BATTING_PHYSICS_H

#include "foundation.h"

// How fast a full swing sends the ball, by the batter's power rating (1 to 5): 43.4 m/s at the middle of the scale, the
// mean of five men's players' best hits, and 49.4 at the top, the best of an all-star contest.
#define HIT_SPEED 0.868f
#define HIT_SPEED_RATING_STEP 0.06f

// Where on the falling ball the bat meets it, about the waist of a 1.80 m batter.
#define BAT_CONTACT_HEIGHT 0.90f

// The speed a swing of declared `power` [0,1] gives the ball.
float hit_speed(float power, int power_rating);

// The ball's velocity off the bat. `heading` is where it goes seen from above (0 = straight up the field, positive to
// the right) and `loft` how steeply it rises; neither changes the other.
Vector3D batted_ball_velocity(float heading, float loft, float speed);

#endif /* BATTING_PHYSICS_H */
