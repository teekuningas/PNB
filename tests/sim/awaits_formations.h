#ifndef AWAITS_FORMATIONS_H
#define AWAITS_FORMATIONS_H

// A known fault, kept in sight. Formations dropped regulation scoring from ~21 to ~16 runs a match, leaving ~5 runs
// above real pesäpallo whose main remaining cause is the batting AI's 100% contact rate (zero timing whiffs). Never a
// longer reach, a slower runner or a wider band — the hand and pitch tactics come next.
//
// While this is 1, the tests that know the real scoring expect it to be missed, and fail as soon as it is met: then set
// it to 0, and when it has stayed there, delete this file.
#define SCORING_AWAITS_FORMATIONS 1

#endif /* AWAITS_FORMATIONS_H */
