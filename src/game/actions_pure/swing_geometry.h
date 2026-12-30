#ifndef SWING_GEOMETRY_H
#define SWING_GEOMETRY_H

/*
 * The swing minigame's geometry — where the batter's two timed decisions live, as one small set of
 * knobs and the pure law they feed.
 *
 * THE LAW. The batter declares a vertical `d` in [0,1] and the engine turns it into the ball's loft, in radians:
 *
 *     loft = LEVEL_LOFT + SWING_LOFT_GAIN * ball_vy * (SWING_VERTICAL_FOCAL - d)
 *
 * `ball_vy` is the ball's vertical speed as the bat meets it (falling, so negative), which is what makes a faster ball
 * demand a more exact `d`: the same error in `d` becomes a bigger error in loft. A swing further than
 * SWING_LOFT_LIMIT from level misses. Power sets the ball's speed and `d` its loft, and neither touches the other; the
 * marker crosses the whole bar whatever power was declared, so the sweet spot is always the same fraction of the way
 * down, in the same direction as the pitcher's own aim.
 *
 * WHY THE KNOBS ARE HERE AND NOT SPREAD OUT. Each one alone controls a different property, and their
 * joint effect on how hard the game is has a closed form. That form is asserted by the unit tier
 * against acceptance bands, so these are not free numbers: the test says which COMBINATIONS are
 * playable, and a retune that breaks the difficulty curve fails the build rather than the playtest.
 * Turn them, then run the unit tier.
 */

// The sweet spot: the declared vertical that produces a level hit, whatever the power. Historically
// the meter's "4/13" mark, and — not by coincidence — the same value the pitch's aim meter settled on
// as PITCH_AIM_FOCAL. Since the marker crosses the whole bar it is also a POSITION and not only a
// value: the marker falls from 1 and the level hit is at this mark, every pitch, every power.
#define SWING_VERTICAL_FOCAL 0.30769231f

// The loft of a level hit, about 14 degrees: a line drive.
#define SWING_LEVEL_LOFT 0.25f

// How steeply the loft grows as the declared vertical leaves the sweet spot, in radians per m/tick of the ball's fall.
#define SWING_LOFT_GAIN 26.0f

// How far from level a swing's loft may be and still be a hit, in radians. It is the swing's real difficulty knob: the
// timing tolerance is LIMIT / (GAIN * ball_vy), so it scales every hit window alike and leaves the difference between
// low and high pitches untouched, which the sweep's length cannot do. It is wide on purpose: a mistimed swing makes bad
// contact, a pop-up or a ball driven into the ground, more often than it misses.
#define SWING_LOFT_LIMIT 0.8f

// The power ping-pong's half-length, in frames: the marker rises for this many frames and falls for
// the same, ONCE, and that is the whole power decision — shared by pitch power and swing power alike.
// Sized so a full there-and-back fits inside the SHORTEST windup any pitcher can throw, so the beat
// always completes before the ball is released whatever the toss.
#define SWING_POWER_SWEEP_FRAMES 36

// The vertical descent's steady length, in frames: sized to fit inside the SHORTEST legal pitch flight
// minus SWING_LEAD_FRAMES (62 - 10 = 52), so the marker moves at ONE constant speed on every pitch,
// low or tolppa. Both the swing timing descent and the pitch aim descent share this speed, so the
// target zone's visual width directly equals its timing window (about twice as large for the lowest
// legal pitch as for a full tolppa).
#define SWING_VERTICAL_SWEEP_FRAMES 52

// How many frames before contact the descent must be finished. Guarantees the value is in the world
// BEFORE the frame that consumes it (the margin a late message will one day need).
#define SWING_LEAD_FRAMES 10

// How far from level a declared vertical lofts a ball falling at `ball_vy`, in radians. Zero at the sweet spot; a
// vertical above it lofts the ball and one below drives it down.
float swing_loft_off_level(float vertical, float ball_vy);

// The declared vertical that lofts it so far: the same law, asked the other way.
float swing_vertical_for_loft(float off_level, float ball_vy);

// Half-width of the contact zone on the [0, 1] vertical bar around SWING_VERTICAL_FOCAL for a ball
// falling at `ball_vy` (negative): |vertical - SWING_VERTICAL_FOCAL| <= this meets the ball.
float swing_contact_half_width(float ball_vy);

// How long the vertical descent runs given the frames remaining until contact: the steady full sweep
// for every legal pitch, clamped by the lead only if an abnormal flight is shorter. Never zero.
int swing_vertical_sweep_frames(int frames_to_contact);

#endif /* SWING_GEOMETRY_H */
