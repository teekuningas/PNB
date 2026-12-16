#ifndef CAMERA_DIRECTOR_H
#define CAMERA_DIRECTOR_H

/*
 * Client-only dead-ball Camera Director wrapping CameraView's live play rig.
 *
 * Hard invariant: live play NEVER cuts. While any pitch, hit, throw, or run is active, the
 * active rig is always CAMERA_RIG_PLAY and the pose comes directly from CameraView. Story
 * rigs run only on a dead ball, and which one is the dead ball's own kind of return:
 *   - CAMERA_RIG_ESTABLISHING: an elevated postcard of the ground held while the teams walk out
 *     (RETURN_ENTRANCE); when they arrive it glides down into PLAY over 3 seconds (ending at once if
 *     a pitch begins early). A skipped walk-out cuts straight to PLAY.
 *   - CAMERA_RIG_SIDE_CHANGE: one calm, continuous sideline-crossing dolly during half-inning
 *     side changes and inter-period breaks.
 *   - CAMERA_RIG_CELEBRATION: a few calm shots of the winners' voittorinki at match end
 *     (RETURN_MATCH_END), joined by hard cuts.
 */

#include <stdbool.h>
#include "camera_view.h"
#include "tick_outputs.h"
#include "world.h"

typedef enum {
    CAMERA_RIG_PLAY = 0, // live ball-following spring camera (CameraView)
    CAMERA_RIG_ESTABLISHING = 1, // elevated postcard over the walk-out, gliding down into PLAY when it ends
    CAMERA_RIG_SIDE_CHANGE = 2, // calm continuous sideline dolly watching teams cross the field
    CAMERA_RIG_CELEBRATION = 3, // calm shots of the voittorinki round home plate, cut between
} CameraRig;

typedef struct _CameraDirector {
    CameraRig active_rig;
    int rig_ticks; // ticks spent in the current non-play rig
    int return_ticks; // ticks elapsed in the current dead-ball return
    bool opening_intro_active; // gliding down from the postcard into PLAY after the walk-out
    bool cut_this_tick; // true on the exact tick a rig cut occurred (no interpolation across a cut)
    CameraPose pose; // current story-rig pose
    CameraPose last_pose; // previous tick's story-rig pose
} CameraDirector;

// Pure rig geometry for any non-play story rig at elapsed time `time_seconds`.
// Calling with CAMERA_RIG_PLAY returns the standard behind-home pose.
CameraPose camera_director_rig_pose(CameraRig rig, float time_seconds);

// Reset to a quiet default state on CAMERA_RIG_PLAY (used on cold init and tests).
void camera_director_init(CameraDirector* director);

// Enter the field: the postcard over the teams' walk-out, or PLAY when no walk-out is underway.
void camera_director_enter_match(CameraDirector* director, const MatchSession* match);

// Advance the director by one simulated 50 Hz tick, after engine_tick and camera_view_after_tick.
void camera_director_after_tick(CameraDirector* director, const MatchSession* match, const TickFacts* facts);

// Advance the director by one tick after the match has ended and the engine no longer ticks: the celebration goes
// on telling itself behind the match's last card, cutting to it if it had not begun (a skipped walk to the ring).
void camera_director_after_match(CameraDirector* director);

// Effective interpolated camera pose for rendering at sub-tick fraction `alpha` in [0, 1].
CameraPose camera_director_pose_at(const CameraDirector* director, const CameraView* play_view, double alpha);

#endif /* CAMERA_DIRECTOR_H */
