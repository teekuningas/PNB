#ifndef CAMERA_VIEW_H
#define CAMERA_VIEW_H

#include "foundation.h"
#include "tick_outputs.h"
#include "world.h"

// Where the screen looks from and what it looks at.
typedef struct _CameraPose {
    Vector3D eye;
    Vector3D target;
} CameraPose;

// One thing the camera frames: where it is, and how fast it is going there, per tick.
typedef struct _CameraSubject {
    Vector3D location;
    Vector3D velocity;
} CameraSubject;

// What the camera frames: the ball, and every batter running the bases, since the play is the race
// between them.
#define CAMERA_MAX_RUNNERS PLAYERS_IN_TEAM
typedef struct _CameraSubjects {
    CameraSubject ball; // its velocity is zero while it rests
    int runner_count;
    CameraSubject runners[CAMERA_MAX_RUNNERS];
} CameraSubjects;

// The screen's camera, client-local render memory like the HUD's: nothing in the engine reads it and it is
// in no snapshot. It frames the play. Its shot runs from the batting view — low behind home, looking at a
// focus that follows the ball — to the widest one, high behind home and looking at the middle of the play,
// and it opens only as wide as it must to hold every running batter too. The focus, the width and the
// middle of the play each follow their goal on a critically damped spring that aims ahead of the play, so
// the camera never jumps — a ball that teleports into a glove, a runner who sets off are eased into — and
// it keeps up. A reset is the one honest cut.
typedef struct _CameraView {
    Vector3D focus;
    Vector3D focus_velocity; // per tick
    float width; // 0 at the batting view, 1 at the widest shot
    float width_velocity; // per tick
    Vector3D centre; // the middle of the play, where the widest shot looks
    Vector3D centre_velocity; // per tick
    CameraPose pose; // after the latest tick
    CameraPose last_pose; // after the tick before, so a frame between the two can be drawn
} CameraView;

// What the camera frames in this World.
CameraSubjects camera_subjects(const MatchSession* match);
// Cut to the subjects: no motion carries across, and nothing is interpolated from where the camera was.
void camera_view_snap(CameraView* view, CameraSubjects subjects);
// The camera's side of one tick that ran, given what the World it left shows and what happened inside it.
void camera_view_after_tick(CameraView* view, CameraSubjects subjects, const TickFacts* facts);
// The pose a fraction alpha of the way from the previous tick to the latest.
CameraPose camera_view_pose_at(const CameraView* view, double alpha);

#endif /* CAMERA_VIEW_H */
