#ifndef THROWING_PHYSICS_H
#define THROWING_PHYSICS_H

// The throw's windup, timed: how long the engine's gather lasts for a declared power. Pure, so the engine releases by
// it and the screen draws the gather by it alike.
//
// The windup length spans [MIN, MAX] frames as declared power spans [THROW_POWER_MIN, 1]:
//   - floor power (THROW_POWER_MIN) → MIN frames; even a tap can't beat the min windup (the ball never leaves
//     the hand instantly — that is the point of the physical windup).
//   - power 1 → MAX frames.
// Feel note: keep the client charge duration ≥ this windup (THROW_CHARGE_FRAMES in action_invocations.c) so a
// human's ball releases right on key-up; if charge is faster, the engine briefly holds the ball to finish the
// windup (correct, just less snappy). Pure FEEL knobs — tune freely. Changing MIN/MAX re-times the AI, so
// re-baseline the sim determinism hash.
#define THROW_WINDUP_MIN_FRAMES 8 // floor-power windup (~0.16s at 50Hz)
#define THROW_WINDUP_MAX_FRAMES 35 // max-power windup, 0.7 s: a baseball catcher at full effort needs 0.73
#define THROW_POWER_MIN 0.2f // floor power (a tap still throws)

// Steepest rise-per-metre for an athletic field throw (~14.0 deg): carries crisply across the infield and mid-outfield,
// while weak or very deep throws cap here and arrive naturally on a bounce (pomppuheitto) instead of lobbing sky-high.
#define THROW_ATHLETIC_LOFT 0.25f

// How fast a throw of full power leaves the hand, by the thrower's power rating (1 to 5): 44.5 m/s at the top, the best
// of an all-star contest, and an arm keeps the same share of a bat's speed at every rating.
#define THROW_SPEED 0.782f
#define THROW_SPEED_RATING_STEP 0.054f

// The speed a declared power [0,1] gives the ball.
float throw_speed(float power, int power_rating);

// How long the windup for a declared power lasts. The release waits for it, whoever declared.
int throw_windup_total_frames(float power);

#endif
