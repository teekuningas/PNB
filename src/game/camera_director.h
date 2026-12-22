#ifndef CAMERA_DIRECTOR_H
#define CAMERA_DIRECTOR_H

// Client-only: the screen's camera outside live play. Live play has one camera, the one that follows the ball
// (CameraView), and it never cuts. A dead ball the director frames plays that dead ball's reel (camera_reels.h): the
// teams walking out, the sides changing, the teams walking into their dugouts at a break, and the winners' ring. A
// reel runs on the World's own clock of its return, so its shots keep time with the bodies they show. A walked return
// glides from the reel down into the camera that follows the ball; a skipped one, or play beginning, cuts to it.
// Fouls and contest pairs stay on the ball: its flight, and the walk back, are the show.

#include <stdbool.h>
#include "camera_reels.h"
#include "camera_view.h"
#include "tick_outputs.h"
#include "world.h"

typedef struct _CameraDirector {
    const CameraReel* reel; // NULL: the camera that follows the ball
    int ticks; // the reel's clock: the World's while its return lasts, its own once the phase has ended
    int glide_ticks; // ticks into the glide from the reel down into the ball's camera; -1 while not gliding
} CameraDirector;

// The camera that follows the ball.
void camera_director_init(CameraDirector* director);

// Entering the field: the walk-out's reel when the teams are walking out, else the ball.
void camera_director_enter_match(CameraDirector* director, const MatchSession* match);

// After a tick of the match (and of CameraView): the reel of the dead ball under way, the glide down from it when
// the teams arrive, or the ball.
void camera_director_after_tick(CameraDirector* director, const MatchSession* match, const TickFacts* facts);

// A tick from a phase's last one on, behind its card, the engine no longer ticking: the reel of the walk that closed
// it, the dugouts at a break or the winners' ring, goes on by its own clock, cut to at once if the walk was skipped
// before the reel opened.
void camera_director_after_phase(CameraDirector* director, const MatchSession* match);

// Where the screen looks from, a fraction `alpha` of a tick past the last one.
CameraPose camera_director_pose_at(const CameraDirector* director, const CameraView* play_view, double alpha);

#endif
