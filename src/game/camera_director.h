#ifndef CAMERA_DIRECTOR_H
#define CAMERA_DIRECTOR_H

/*
 * Client-only dead-ball Camera Director wrapping CameraView's live play rig.
 *
 * Hard invariant: live play NEVER cuts. While any pitch, hit, throw, or run is active, the
 * active rig is always CAMERA_RIG_PLAY and the pose comes directly from CameraView. Story
 * rigs run only during structural non-play moments:
 *   - CAMERA_RIG_ESTABLISHING: calm 3-second elevated glide-in settling seamlessly into PLAY
 *     on match entry (ending immediately if live pitch/play begins early).
 *   - CAMERA_RIG_SIDE_CHANGE: one calm, continuous sideline-crossing dolly during half-inning
 *     side changes and inter-period breaks.
 *   - CAMERA_RIG_CELEBRATION: warm low hero sweep near home plate on match end.
 */

#include <stdbool.h>
#include "camera_view.h"
#include "tick_outputs.h"
#include "world.h"

typedef enum {
    CAMERA_RIG_PLAY = 0, // live ball-following spring camera (CameraView)
    CAMERA_RIG_ESTABLISHING = 1, // calm 3s elevated welcome glide settling smoothly into PLAY
    CAMERA_RIG_SIDE_CHANGE = 2, // calm continuous sideline dolly watching teams cross the field
    CAMERA_RIG_CELEBRATION = 3, // warm low hero sweep near home looking toward cheering grandstand
} CameraRig;

typedef struct _CameraDirector {
    CameraRig active_rig;
    int rig_ticks; // ticks spent in the current non-play rig
    int return_ticks; // ticks elapsed in the current dead-ball return
    bool opening_intro_active; // calm opening glide-in before the first pitch
    bool cut_this_tick; // true on the exact tick a rig cut occurred (no interpolation across a cut)
    CameraPose pose; // current story-rig pose
    CameraPose last_pose; // previous tick's story-rig pose
} CameraDirector;

// Pure rig geometry for any non-play story rig at elapsed time `time_seconds`.
// Calling with CAMERA_RIG_PLAY returns the standard behind-home pose.
CameraPose camera_director_rig_pose(CameraRig rig, float time_seconds);

// Reset to a quiet default state on CAMERA_RIG_PLAY (used on cold init and tests).
void camera_director_init(CameraDirector* director);

// Enter a match or resumed period: arms the calm opening glide-in when the match starts fresh.
void camera_director_enter_match(CameraDirector* director, const MatchSession* match);

// Advance the director by one simulated 50 Hz tick, after engine_tick and camera_view_after_tick.
// `break_is_match_end` distinguishes match conclusion from an inter-period break during RETURN_BREAK_EXIT.
void camera_director_after_tick(
    CameraDirector* director, const MatchSession* match, const TickFacts* facts, bool break_is_match_end
);

// Effective interpolated camera pose for rendering at sub-tick fraction `alpha` in [0, 1].
CameraPose camera_director_pose_at(const CameraDirector* director, const CameraView* play_view, double alpha);

#endif /* CAMERA_DIRECTOR_H */
