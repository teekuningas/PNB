#include "camera_reels.h"

#include <math.h>
#include <stddef.h>

// The ground's views, each a slow drift. Home plate is the origin, the field runs toward -z, the main stand and the
// dugouts stand behind home (+z), and the sun is low behind and to the right of home, so no view looks into it.

// The main stand and both dugouts, from the field in front of home: the teams stepping out, or walking in.
static const CameraShot STAND_AND_DUGOUTS = {
    .from = {.eye = {-3.465f, 3.696f, -23.1f}, .target = {0.0f, 3.465f, 20.79f}},
    .to = {.eye = {3.465f, 3.696f, -23.1f}, .target = {0.0f, 3.465f, 20.79f}},
};

// The ground from high in the outfield, the players over the sand, home and the horseshoe stand beyond.
static const CameraShot FROM_THE_FAR_END = {
    .from = {.eye = {-11.55f, 11.55f, -83.16f}, .target = {0.0f, 1.7325f, -9.24f}},
    .to = {.eye = {-5.775f, 10.9725f, -85.47f}, .target = {0.0f, 1.7325f, -9.24f}},
};

// The postcard: high behind home on the third-base side, over the field to the scoreboard, the lake and the church.
// Every reel that ends in play ends on it, and glides down from it into the batting view.
static const CameraShot POSTCARD = {
    .from = {.eye = {-17.9025f, 10.395f, 19.635f}, .target = {0.5775f, 2.079f, -27.72f}},
    .to = {.eye = {-16.17f, 9.933f, 17.9025f}, .target = {1.155f, 2.079f, -27.72f}},
};

// Along the first-base sideline, the sun behind, the teams crossing the sand.
static const CameraShot SIDELINE = {
    .from = {.eye = {27.72f, 9.009f, 17.9025f}, .target = {2.8875f, 2.079f, -20.79f}},
    .to = {.eye = {23.1f, 8.2005f, 13.0515f}, .target = {2.079f, 2.079f, -24.255f}},
};

// From the outfield to the far end: the scoreboard, the flag, the lake and the church across it.
static const CameraShot SCOREBOARD_AND_CHURCH = {
    .from = {.eye = {-11.55f, 3.465f, -71.61f}, .target = {2.31f, 6.93f, -139.1775f}},
    .to = {.eye = {-8.085f, 3.696f, -76.23f}, .target = {2.31f, 6.93f, -139.1775f}},
};

// The winners' ring round home plate: from the field, low and warm, back across the ring to the main stand; low behind
// home over the ring's shoulders to the field; and wide from the third-base side with both dugouts and the stand.
static const CameraShot RING_FROM_THE_FIELD = {
    .from = {.eye = {8.8935f, 4.0425f, -13.80225f}, .target = {-0.5775f, 2.31f, 4.0425f}},
    .to = {.eye = {13.0977f, 4.0425f, -10.47585f}, .target = {-0.5775f, 2.31f, 4.0425f}},
};
static const CameraShot RING_OVER_THE_SHOULDERS = {
    .from = {.eye = {-4.62f, 2.6565f, 10.395f}, .target = {0.5775f, 1.5015f, -3.465f}},
    .to = {.eye = {-2.8875f, 3.003f, 9.24f}, .target = {0.5775f, 1.5015f, -3.465f}},
};
static const CameraShot RING_WIDE = {
    .from = {.eye = {-24.255f, 10.395f, -19.635f}, .target = {0.0f, 1.848f, 5.775f}},
    .to = {.eye = {-21.945f, 9.933f, -21.3675f}, .target = {0.0f, 1.848f, 5.775f}},
};

// The champions round the trophy, from three sides in turn, each a slow arc of the same circle: from the field, from
// the third-base side, and from the first-base side.
static const CameraShot TROPHY_FROM_THE_FIELD = {
    .from = {.eye = {0.0f, 6.237f, -12.1275f}, .target = {0.0f, 1.155f, 0.0f}},
    .to = {.eye = {-5.80965f, 6.237f, -10.63755f}, .target = {0.0f, 1.155f, 0.0f}},
};
static const CameraShot TROPHY_FROM_THIRD = {
    .from = {.eye = {-11.03025f, 6.237f, 5.04735f}, .target = {0.0f, 1.155f, 0.0f}},
    .to = {.eye = {-7.2534f, 6.237f, 9.71355f}, .target = {0.0f, 1.155f, 0.0f}},
};
static const CameraShot TROPHY_FROM_FIRST = {
    .from = {.eye = {10.56825f, 6.237f, 5.94825f}, .target = {0.0f, 1.155f, 0.0f}},
    .to = {.eye = {12.1275f, 6.237f, 0.15015f}, .target = {0.0f, 1.155f, 0.0f}},
};

// The hutunkeitto, still, from just behind home: the two hands climbing the bat, the field beyond.
static const CameraShot BEHIND_THE_BAT = {
    .from = {.eye = {0.0f, 2.71425f, 5.6595f}, .target = {0.0f, 2.13675f, -16.17f}},
    .to = {.eye = {0.0f, 2.71425f, 5.6595f}, .target = {0.0f, 2.13675f, -16.17f}},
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
