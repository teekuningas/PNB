#ifndef CAMERA_REELS_H
#define CAMERA_REELS_H

// Client-only: every camera outside live play, as a reel of shots. A shot is a slow drift of the eye and the target
// from one pose to another; a reel plays its shots in order for their seconds, cut hard from one to the next, and
// then begins again or holds its last shot. A reel's pose is a pure function of its time, so a screen draws it at
// any moment, between two ticks included, and a cut needs no memory of the pose before it.

#include <stdbool.h>
#include "camera_view.h"

// A slow drift of the camera from one pose to another.
typedef struct {
    CameraPose from;
    CameraPose to;
} CameraShot;

// A shot as one reel plays it: for how many seconds.
typedef struct {
    const CameraShot* shot;
    float seconds;
} CameraReelShot;

typedef struct {
    const CameraReelShot* shots;
    int count;
    bool loops; // after the last shot, the first again; otherwise the last shot holds where its drift ended
    float opens_after; // seconds of a dead ball the play itself is watched before the reel opens
} CameraReel;

// The match's dead balls: the teams walking out, the sides changing, the teams walking into their dugouts at a break,
// and the winners' ring.
extern const CameraReel CAMERA_REEL_WALK_OUT;
extern const CameraReel CAMERA_REEL_WALK_OUT_FROM_TOSS;
extern const CameraReel CAMERA_REEL_SIDE_CHANGE;
extern const CameraReel CAMERA_REEL_INTO_THE_DUGOUTS;
extern const CameraReel CAMERA_REEL_VOITTORINKI;
// The screens that stand in the ground: the period card, the hutunkeitto and the champions' ceremony.
extern const CameraReel CAMERA_REEL_HUTUNKEITTO;
extern const CameraReel CAMERA_REEL_CEREMONY;

// Which of a reel's shots is on screen `seconds` into it.
int camera_reel_shot_at(const CameraReel* reel, float seconds);

// Where the camera is `seconds` into a reel.
CameraPose camera_reel_pose(const CameraReel* reel, float seconds);

#endif
