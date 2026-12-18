#include "camera_reels.h"

#include <math.h>
#include <stddef.h>

// The ground's views, each a slow drift. Home plate is the origin, the field runs toward -z, the main stand and the
// dugouts stand behind home (+z), and the sun is low behind and to the right of home, so no view looks into it.

// The main stand and both dugouts, from the field in front of home: the teams stepping out, or walking in.
static const CameraShot STAND_AND_DUGOUTS = {
    .from = {.eye = {-3.0f, 3.2f, -20.0f}, .target = {0.0f, 3.0f, 18.0f}},
    .to = {.eye = {3.0f, 3.2f, -20.0f}, .target = {0.0f, 3.0f, 18.0f}},
};

// The ground from high in the outfield, the players over the sand, home and the horseshoe stand beyond.
static const CameraShot FROM_THE_FAR_END = {
    .from = {.eye = {-10.0f, 10.0f, -72.0f}, .target = {0.0f, 1.5f, -8.0f}},
    .to = {.eye = {-5.0f, 9.5f, -74.0f}, .target = {0.0f, 1.5f, -8.0f}},
};

// The postcard: high behind home on the third-base side, over the field to the scoreboard, the lake and the church.
// Every reel that ends in play ends on it, and glides down from it into the batting view.
static const CameraShot POSTCARD = {
    .from = {.eye = {-15.5f, 9.0f, 17.0f}, .target = {0.5f, 1.8f, -24.0f}},
    .to = {.eye = {-14.0f, 8.6f, 15.5f}, .target = {1.0f, 1.8f, -24.0f}},
};

// Along the first-base sideline, the sun behind, the teams crossing the sand.
static const CameraShot SIDELINE = {
    .from = {.eye = {24.0f, 7.8f, 15.5f}, .target = {2.5f, 1.8f, -18.0f}},
    .to = {.eye = {20.0f, 7.1f, 11.3f}, .target = {1.8f, 1.8f, -21.0f}},
};

// From the outfield to the far end: the scoreboard, the flag, the lake and the church across it.
static const CameraShot SCOREBOARD_AND_CHURCH = {
    .from = {.eye = {-10.0f, 3.0f, -62.0f}, .target = {2.0f, 6.0f, -120.5f}},
    .to = {.eye = {-7.0f, 3.2f, -66.0f}, .target = {2.0f, 6.0f, -120.5f}},
};

// The winners' ring round home plate: from the field, low and warm, back across the ring to the main stand; low behind
// home over the ring's shoulders to the field; and wide from the third-base side with both dugouts and the stand.
static const CameraShot RING_FROM_THE_FIELD = {
    .from = {.eye = {7.7f, 3.5f, -11.95f}, .target = {-0.5f, 2.0f, 3.5f}},
    .to = {.eye = {11.34f, 3.5f, -9.07f}, .target = {-0.5f, 2.0f, 3.5f}},
};
static const CameraShot RING_OVER_THE_SHOULDERS = {
    .from = {.eye = {-4.0f, 2.3f, 9.0f}, .target = {0.5f, 1.3f, -3.0f}},
    .to = {.eye = {-2.5f, 2.6f, 8.0f}, .target = {0.5f, 1.3f, -3.0f}},
};
static const CameraShot RING_WIDE = {
    .from = {.eye = {-21.0f, 9.0f, -17.0f}, .target = {0.0f, 1.6f, 5.0f}},
    .to = {.eye = {-19.0f, 8.6f, -18.5f}, .target = {0.0f, 1.6f, 5.0f}},
};

// The champions round the trophy, from three sides in turn, each a slow arc of the same circle: from the field, from
// the third-base side, and from the first-base side.
static const CameraShot TROPHY_FROM_THE_FIELD = {
    .from = {.eye = {0.0f, 5.4f, -10.5f}, .target = {0.0f, 1.0f, 0.0f}},
    .to = {.eye = {-5.03f, 5.4f, -9.21f}, .target = {0.0f, 1.0f, 0.0f}},
};
static const CameraShot TROPHY_FROM_THIRD = {
    .from = {.eye = {-9.55f, 5.4f, 4.37f}, .target = {0.0f, 1.0f, 0.0f}},
    .to = {.eye = {-6.28f, 5.4f, 8.41f}, .target = {0.0f, 1.0f, 0.0f}},
};
static const CameraShot TROPHY_FROM_FIRST = {
    .from = {.eye = {9.15f, 5.4f, 5.15f}, .target = {0.0f, 1.0f, 0.0f}},
    .to = {.eye = {10.5f, 5.4f, 0.13f}, .target = {0.0f, 1.0f, 0.0f}},
};

// The hutunkeitto, still, from just behind home: the two hands climbing the bat, the field beyond.
static const CameraShot BEHIND_THE_BAT = {
    .from = {.eye = {0.0f, 2.35f, 4.9f}, .target = {0.0f, 1.85f, -14.0f}},
    .to = {.eye = {0.0f, 2.35f, 4.9f}, .target = {0.0f, 1.85f, -14.0f}},
};

// A dead ball after play watches the play end for this long before its reel opens.
#define AFTER_THE_PLAY 0.7f

#define REEL(shots, loops, opens_after) {shots, (int)(sizeof(shots) / sizeof(shots[0])), loops, opens_after}

// The teams step out of their dugouts, spread over the ground, and arrive as the postcard holds (17.6 s, measured).
static const CameraReelShot WALK_OUT[] = {
    {&STAND_AND_DUGOUTS, 5.5f},
    {&FROM_THE_FAR_END, 5.5f},
    {&POSTCARD, 6.6f},
};
const CameraReel CAMERA_REEL_WALK_OUT = REEL(WALK_OUT, false, 0.0f);

static const CameraReelShot WALK_OUT_FROM_TOSS[] = {
    {&BEHIND_THE_BAT, 2.0f},
    {&STAND_AND_DUGOUTS, 3.5f},
    {&FROM_THE_FAR_END, 5.5f},
    {&POSTCARD, 6.6f},
};
const CameraReel CAMERA_REEL_WALK_OUT_FROM_TOSS = REEL(WALK_OUT_FROM_TOSS, false, 0.0f);

// The sides change (at least 21 s): the crossing, the far end, then the postcard until the next half-inning begins.
static const CameraReelShot SIDE_CHANGE[] = {
    {&SIDELINE, 7.0f},
    {&SCOREBOARD_AND_CHURCH, 7.0f},
    {&POSTCARD, 7.0f},
};
const CameraReel CAMERA_REEL_SIDE_CHANGE = REEL(SIDE_CHANGE, false, AFTER_THE_PLAY);

static const CameraReelShot INTO_THE_DUGOUTS[] = {
    {&STAND_AND_DUGOUTS, 4.0f},
};
const CameraReel CAMERA_REEL_INTO_THE_DUGOUTS = REEL(INTO_THE_DUGOUTS, false, AFTER_THE_PLAY);

static const CameraReelShot VOITTORINKI[] = {
    {&RING_FROM_THE_FIELD, 6.0f},
    {&RING_OVER_THE_SHOULDERS, 6.0f},
    {&RING_WIDE, 6.0f},
};
const CameraReel CAMERA_REEL_VOITTORINKI = REEL(VOITTORINKI, true, AFTER_THE_PLAY);

static const CameraReelShot HUTUNKEITTO[] = {
    {&BEHIND_THE_BAT, 1.0f},
};
const CameraReel CAMERA_REEL_HUTUNKEITTO = REEL(HUTUNKEITTO, false, 0.0f);

static const CameraReelShot CEREMONY[] = {
    {&TROPHY_FROM_THE_FIELD, 8.0f},
    {&TROPHY_FROM_THIRD, 8.0f},
    {&TROPHY_FROM_FIRST, 8.0f},
};
const CameraReel CAMERA_REEL_CEREMONY = REEL(CEREMONY, true, 0.0f);

static float reel_length(const CameraReel* reel)
{
    float length = 0.0f;
    for (int i = 0; i < reel->count; i++)
        length += reel->shots[i].seconds;
    return length;
}

// Which shot is on, and how far into it: a looping reel comes round; a held one stays at its last shot's end.
static int place_in_reel(const CameraReel* reel, float seconds, float* into_shot)
{
    float t = (seconds > 0.0f) ? seconds : 0.0f;
    if (reel->loops) t = fmodf(t, reel_length(reel));
    for (int i = 0; i < reel->count; i++) {
        if (t < reel->shots[i].seconds || i == reel->count - 1) {
            *into_shot = (t < reel->shots[i].seconds) ? t : reel->shots[i].seconds;
            return i;
        }
        t -= reel->shots[i].seconds;
    }
    *into_shot = 0.0f;
    return 0;
}

int camera_reel_shot_at(const CameraReel* reel, float seconds)
{
    float into_shot;
    return place_in_reel(reel, seconds, &into_shot);
}

static Vector3D along(Vector3D a, Vector3D b, float u)
{
    return (Vector3D){a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u, a.z + (b.z - a.z) * u};
}

CameraPose camera_reel_pose(const CameraReel* reel, float seconds)
{
    float into_shot;
    const CameraReelShot* on = &reel->shots[place_in_reel(reel, seconds, &into_shot)];
    // An even drift, so a view moves no faster at any moment than at another.
    const float u = (on->seconds > 0.0f) ? into_shot / on->seconds : 1.0f;
    return (CameraPose){
        .eye = along(on->shot->from.eye, on->shot->to.eye, u),
        .target = along(on->shot->from.target, on->shot->to.target, u),
    };
}
