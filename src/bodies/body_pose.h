#ifndef BODY_POSE_H
#define BODY_POSE_H

// Pure: a clip sampled at any moment, two poses blended, and a piece skinned by a pose exactly as Blender deforms it.

#include "body.h"

// The pose a clip holds at `frame`, counted from 0, between its frames as well as on them. A looping clip wraps, its
// last frame leading back into its first; any other holds its first frame before it and its last after it.
void body_clip_sample(const BodyClip* clip, int bone_count, float frame, BodyPose* out);

// `from` carried `weight` of the way to `to`, bone by bone: places and scales in a straight line, turns the short way.
void body_pose_blend(const BodyPose* from, const BodyPose* to, int bone_count, float weight, BodyPose* out);

// Each bone's deformation in the armature's space: the posed bone times the inverse of the bone at rest.
void body_pose_deform(const Rig* rig, const BodyPose* pose, Mat4 out[BODY_MAX_BONES]);

// A piece's points and smooth normals under the bones' deformations, by Blender's dual-quaternion skinning (its
// armature modifier with "preserve volume"), a scaled bone included, and its normals averaged by corner angle.
void body_skin(
    const Rig* rig, const Mat4 deform[BODY_MAX_BONES], const BodyPiece* piece, Vector3D* out_points,
    Vector3D* out_normals
);

#endif
