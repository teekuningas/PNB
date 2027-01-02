#ifndef PITCHING_PHYSICS_H
#define PITCHING_PHYSICS_H

#include "foundation.h"
#include "actions_pure/swing_geometry.h"

// §23: a pitch rises at least 1.10 m above the pitcher's head (the 2027 rule; 1 m before it). A body stands 1.80 m, so
// the lowest toss there is peaks at 2.90 m and an illegally low one cannot be made; the unit tier holds it there. A
// full tolppa peaks at ten metres, a choice: about as high as a pitcher can still place.
#define PITCH_BASE_SPEED 0.1152f // upward speed at power 0
#define PITCH_POWER_CONSTANT 0.1548f // extra upward speed at power 1
#define PITCH_ANGLE_CONSTANT 0.060f // sideways speed at full placement
// The windup's three segments, in frames: a fixed crouch DOWN, a power-scaled HOLD, a fixed rise UP.
// Engine-owned and deterministic; the animation follows the clock, never the reverse. A higher toss
// holds the crouch longer (≈1.5s low to 2s high at the 50Hz update), which is what makes the
// pitcher's power PHYSICALLY visible to the batter before the ball exists — the only channel the
// fourth law allows the dance to use. Pure FEEL knobs, NOT derived from animation frame counts;
// changing them re-times the AI, so re-baseline the sim determinism hash deliberately.
#define PITCH_WINDUP_DOWN_FRAMES 40
#define PITCH_WINDUP_UP_FRAMES 35
#define PITCH_WINDUP_HOLD_MAX 25

// The crouch for a declared toss power: DOWN plus the power-scaled HOLD — everything before the rise.
// The renderer splits the windup animation at it.
int pitch_windup_crouch_frames(float power);

// Total windup frames for a declared toss power: the crouch, then the rise. Pure arithmetic over the
// segments above, so the engine's clock and the animation share ONE definition.
int pitch_windup_total_frames(float power);

// Convert a pitch's two declared values into the ball's launch velocity.
// power [0,1] -> toss height (dy); direction [-1,1] -> placement (dx), 0 = straight up over the plate
// (oikea / strike); dz is always 0. The result is a pure function of the DECLARED aim — never a live
// meter — which is the whole point of the pitch slice. Inputs are clamped to their ranges.
Vector3D pitch_velocity_from_aim(float power, float direction);

// Shared pitch-aim bar geometry (used by both the human aim descent and the AI pitcher's hand error):
// one tick on the 52-frame aim bar shifts declared `direction` by PITCH_AIM_SCALE / sweep_frames.
// Because a tolppa stays airborne twice as long as a low pitch, the same tick error drifts twice as far
// off the plate on a tolppa as on a low pitch.
#define PITCH_AIM_FOCAL SWING_VERTICAL_FOCAL // on-the-plate strike mark (4/13), shared with the swing bar
#define PITCH_AIM_SCALE 0.42f
// Leftmost aim-bar release (f = 0.0, toward the batter, -x): used when a windup finishes unaimed.
#define PITCH_DEFAULT_UNAIMED_DIRECTION (-PITCH_AIM_FOCAL * PITCH_AIM_SCALE)

static inline float pitch_direction_per_tick(int sweep_frames)
{
    return (sweep_frames > 0) ? (PITCH_AIM_SCALE / (float)sweep_frames) : 0.0f;
}

// Half-width of the legal strike zone in declared `direction` units [-1, 1] for a toss of `power`:
// any aim with |direction| <= this lands within PLATE_WIDTH/2 of the plate centre under `ball_step`.
// Shrinks by roughly half from the lowest legal pitch to a full tolppa because a higher toss stays
// airborne twice as long to drift sideways.
float pitch_plate_direction_half_width(float power);

#endif
