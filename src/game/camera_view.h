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

// What the camera follows: the ball, where it is and how fast it is going, per tick. One subject only, so every
// move the camera makes is the ball's.
typedef struct _CameraSubject {
    Vector3D location;
    Vector3D velocity; // zero while it rests
} CameraSubject;

// The screen's camera, client-local render memory like the HUD's: nothing in the engine reads it and it is
// in no snapshot. It is the batting view of a focus that follows the ball: low behind home, walking out into the
// field after a deep ball so the fielders there are seen close. The focus follows the ball on a critically damped
// spring aimed ahead of it, so it keeps up with a moving ball, eases into a ball that teleports or stops, and never
// jumps. A reset is the one honest cut.
typedef struct _CameraView {
    Vector3D focus;
    Vector3D focus_velocity; // per tick
    CameraPose pose; // after the latest tick
    CameraPose last_pose; // after the tick before, so a frame between the two can be drawn
} CameraView;

// What the camera follows in this World.
CameraSubject camera_subject(const MatchSession* match);
// Cut to the subject: nothing is interpolated from where the camera was.
void camera_view_snap(CameraView* view, CameraSubject subject);
// The camera's side of one tick that ran, given what the World it left shows and what happened inside it.
void camera_view_after_tick(CameraView* view, CameraSubject subject, const TickFacts* facts);
// The pose a fraction alpha of the way from the previous tick to the latest.
CameraPose camera_view_pose_at(const CameraView* view, double alpha);

#endif /* CAMERA_VIEW_H */
