#ifndef BODY_VIEW_H
#define BODY_VIEW_H

// Client-only: the moment of its clip each body was in at the last two ticks, and the pose it is fading from, so the
// screen draws every body between two ticks as it draws every place between two ticks. Derived from PlayerView's clips
// and clocks, the const World (a windup's frame is the engine's windup clock) and the bodies' clips alone; a reset
// cuts.

#include <stdbool.h>
#include "body.h"
#include "player_view.h"
#include "world.h"

// A change of clip fades from where the body was over this many ticks.
#define BODY_FADE_TICKS 6

// Which clip a body plays and where in it, counted in frames from 0; a looping clip's frames come round every `cycle`
// frames (0 for a clip played once); and what it carries, a fact about the player, never about the clip.
typedef struct {
    BodyClipId clip;
    float frame;
    float cycle;
    BodyDress dress;
} BodyMoment;

typedef struct {
    BodyMoment previous; // at the tick before the last
    BodyMoment now; // at the last tick
    BodyPose fading_from; // the body as drawn when its clip last changed or jumped; read only while a fade is under way
    int fade_ticks; // ticks since that change; BODY_FADE_TICKS or more when no fade is under way
} BodyMotion;

typedef struct {
    BodyMotion players[TOTAL_PLAYERS];
    BodyMotion pallopoika;
} BodyView;

// The moment an animation is in: its clip, and its frame from PlayerView's clock or, for a windup, the World's; bare.
BodyMoment body_moment_of(const PlayerAnimation* animation, const MatchSession* match);

void body_view_init(BodyView* view, const PlayerView* players, const MatchSession* match);

// After a tick: every body's new moment, a fade begun wherever the clip changed or jumped, from the body exactly as it
// was drawn (mid-fade too, where no moment of any clip is that body), and a cut on a reset.
void body_view_after_tick(
    BodyView* view, const BodyData* bodies, const PlayerView* players, const MatchSession* match, bool world_reset
);

// A tick in which nothing moves (the match has ended and the engine no longer ticks): every body stays where it was,
// and a fade under way still comes to its end.
void body_view_hold(BodyView* view);

// The pose to draw a fraction `alpha` of a tick past the last one: between the last two moments, and faded from the
// pose it changed from while the fade lasts.
void body_motion_pose_at(const BodyMotion* motion, const BodyData* data, double alpha, BodyPose* out);

#endif
