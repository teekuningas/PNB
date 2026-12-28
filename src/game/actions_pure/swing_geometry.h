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
#define SWING_LOFT_GAIN 31.5f

// How far from level a swing's loft may be and still be a hit, in radians. It is the swing's real difficulty knob: the
// timing tolerance is LIMIT / (GAIN * ball_vy), so it scales every hit window alike and leaves the difference between
// low and high pitches untouched, which the sweep's length cannot do. It is wide on purpose: a mistimed swing makes bad
// contact, a pop-up or a ball driven into the ground, more often than it misses.
#define SWING_LOFT_LIMIT 0.8f

// The power ping-pong's half-length, in frames: the marker rises for this many frames and falls for
// the same, ONCE, and that is the whole power decision — exactly the pitch's gesture. Sized so a full
// there-and-back fits inside the SHORTEST windup any pitcher can throw, so the beat always completes
// before the ball is released whatever the toss. It alone decides how freely a power can be picked.
//
// A looping sweep was tried first and is wrong: it gives the batter unlimited time to pick a level,
// which is not a decision, and it leaves a meter oscillating on screen with nothing at stake.
#define SWING_POWER_SWEEP_FRAMES 36

// The vertical descent's length, in frames, when the flight is long enough to hold it. It sets how
// fast the marker travels — but NOT, mostly, how hard the swing is, and that surprise is worth
// recording. Because the sweep clamps to the flight, stretching it past about 100 stops widening the
// hit window (52 -> 120 buys only 154ms -> 304ms at the hard end) and flattens the difficulty
// gradient on the way, since a sweep proportional to the flight cancels the ball speed out of the
// tolerance. If the swing needs to be MORE FORGIVING, SWING_LOFT_LIMIT is the knob; this one is
// for how the meter reads.
#define SWING_VERTICAL_SWEEP_FRAMES 70

// How many frames before contact the descent must be finished. Two jobs: it guarantees the value is
// in the world BEFORE the frame that consumes it (the margin a late message will one day need), and
// it clamps the sweep on the shortest flights, which is what stops the lowest toss being far easier
// than every other pitch.
#define SWING_LEAD_FRAMES 10

// How far from level a declared vertical lofts a ball falling at `ball_vy`, in radians. Zero at the sweet spot; a
// vertical above it lofts the ball and one below drives it down.
float swing_loft_off_level(float vertical, float ball_vy);

// The declared vertical that lofts it so far: the same law, asked the other way.
float swing_vertical_for_loft(float off_level, float ball_vy);

// How long the vertical descent may run given the frames remaining until contact: the full sweep
// where the flight can hold it, clamped by the lead where it cannot. Never zero — a sweep of one
// frame is still a (very hard) decision, where a sweep of none would be an unrepresentable state.
int swing_vertical_sweep_frames(int frames_to_contact);

#endif /* SWING_GEOMETRY_H */
