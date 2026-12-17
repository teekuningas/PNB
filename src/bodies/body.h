#ifndef BODY_H
#define BODY_H

// The players' bodies as tools/bodies/bake.py writes them from assets/bodies/bodies.blend: one rig, one body and the
// pieces a player may be dressed in, and the clips that move them. Client-only: nothing here reaches the engine.

#include <stdbool.h>
#include "foundation.h"
#include "mat4.h"

#define BODY_MAX_BONES 32
#define BODY_MAX_INFLUENCES 8
#define BODY_NAME_LENGTH 32

// A bone moved from its rest: where it went, how it turned (w, x, y, z) and how it was scaled, in its own space.
typedef struct {
    float location[3];
    float rotation[4];
    float scale[3];
} BoneMove;

// One moment of a body: every bone's move from its rest.
typedef struct {
    BoneMove bones[BODY_MAX_BONES];
} BodyPose;

typedef struct {
    char name[BODY_NAME_LENGTH];
    int parent; // -1 for the root
    Mat4 rest; // the bone at rest, in the armature's space
} RigBone;

typedef struct {
    int bone_count;
    RigBone bones[BODY_MAX_BONES];
} Rig;

// The bones that move a point, and how much; the weights are as painted, and the skinning divides by their sum.
typedef struct {
    int count;
    int bone[BODY_MAX_INFLUENCES];
    float weight[BODY_MAX_INFLUENCES];
} BodyInfluences;

// A corner the screen draws: one of the piece's points, and its place in the kit's texture.
typedef struct {
    int point;
    float uv[2];
} BodyCorner;

typedef struct {
    int point_count;
    Vector3D* rest_points;
    BodyInfluences* influences;
    int corner_count;
    BodyCorner* corners;
    int triangle_count;
    unsigned short* triangles; // three corners a triangle
} BodyPiece;

typedef enum { BODY_PIECE_BODY = 0, BODY_PIECE_GLOVE = 1, BODY_PIECE_BAT = 2, BODY_PIECE_COUNT = 3 } BodyPieceId;

// What a player wears besides the body: nothing, the glove, or the bat.
typedef enum { BODY_DRESS_BARE = 0, BODY_DRESS_GLOVE = 1, BODY_DRESS_BAT = 2 } BodyDress;

typedef enum {
    BODY_CLIP_STAND_BARE = 0,
    BODY_CLIP_WALK_BARE,
    BODY_CLIP_RUN_BARE,
    BODY_CLIP_STAND_GLOVE,
    BODY_CLIP_STAND_BALL,
    BODY_CLIP_WALK_GLOVE,
    BODY_CLIP_WALK_BALL,
    BODY_CLIP_RUN_GLOVE,
    BODY_CLIP_RUN_BALL,
    BODY_CLIP_PITCH_DOWN,
    BODY_CLIP_PITCH_UP,
    BODY_CLIP_PITCH_FINISH,
    BODY_CLIP_THROW_LOAD,
    BODY_CLIP_THROW_RELEASE,
    BODY_CLIP_READY,
    BODY_CLIP_SIDESTEP,
    BODY_CLIP_SWING,
    BODY_CLIP_BUNT,
    BODY_CLIP_WITHDRAW,
    BODY_CLIP_CHEER,
    BODY_CLIP_COUNT
} BodyClipId;

// How a body moves; what it carries is no part of a clip (the dress the source shows it in is for the source alone).
typedef struct {
    int frame_count;
    bool loops; // the frame after the last is the first
    BoneMove* frames; // frame_count poses of the rig's bone_count bones, frame by frame
} BodyClip;

typedef struct {
    Rig rig;
    BodyPiece pieces[BODY_PIECE_COUNT];
    BodyClip clips[BODY_CLIP_COUNT];
} BodyData;

// The name each clip has in the source and in data/bodies/clips/.
const char* body_clip_name(BodyClipId clip);

#endif
