#include "test_helpers.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "body_load.h"
#include "body_pose.h"

// The players' bodies: the game skins a pose exactly as Blender does, a clip sampled on a frame is that frame, between
// two frames it is between them, a loop leads from its last frame into its first, any other clip holds its ends, and a
// blend runs from one pose to the other the short way round.

#define REFERENCE "tests/unit/data/body_reference.txt"
#define MAX_POINTS 2048

static BodyData* loaded(void)
{
    static BodyData data;
    static int state = 0; // 0 not tried, 1 loaded, -1 failed
    if (state == 0) state = (body_data_load(&data, "data/bodies") == 0) ? 1 : -1;
    return (state == 1) ? &data : NULL;
}

static float move_difference(const BoneMove* a, const BoneMove* b)
{
    float d = 0.0f;
    for (int i = 0; i < 3; i++) {
        d = fmaxf(d, fabsf(a->location[i] - b->location[i]));
        d = fmaxf(d, fabsf(a->scale[i] - b->scale[i]));
    }
    // a rotation and its negation are one rotation
    const float dot = a->rotation[0] * b->rotation[0] + a->rotation[1] * b->rotation[1] +
                      a->rotation[2] * b->rotation[2] + a->rotation[3] * b->rotation[3];
    return fmaxf(d, 1.0f - fabsf(dot));
}

static int same_pose(const BodyPose* a, const BodyPose* b, int bones)
{
    return memcmp(a->bones, b->bones, (size_t)bones * sizeof(BoneMove)) == 0;
}

static float pose_difference(const BodyPose* a, const BodyPose* b, int bones)
{
    float d = 0.0f;
    for (int i = 0; i < bones; i++) {
        const float m = move_difference(&a->bones[i], &b->bones[i]);
        d = (m == m) ? fmaxf(d, m) : INFINITY; // a NaN is as far as anything can be
    }
    return d;
}

int test_body_skin_matches_blender_at_every_reference_frame(void)
{
    BodyData* data = loaded();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    FILE* file = fopen(REFERENCE, "r");
    ASSERT_NOT_NULL(file, "the parity reference is beside the unit tests");
    static Vector3D points[MAX_POINTS], normals[MAX_POINTS];
    char line[512], clip_name[64], piece_name[32];
    int frame, count, frames_held = 0;
    float worst_point = 0.0f, worst_normal = 0.0f;
    while (fgets(line, sizeof(line), file) != NULL) {
        if (sscanf(line, "frame %63s %d %31s %d", clip_name, &frame, piece_name, &count) != 4) continue;
        int clip = -1;
        for (int i = 0; i < BODY_CLIP_COUNT; i++)
            if (strcmp(body_clip_name((BodyClipId)i), clip_name) == 0) clip = i;
        const int piece = (strcmp(piece_name, "body") == 0)    ? BODY_PIECE_BODY
                          : (strcmp(piece_name, "glove") == 0) ? BODY_PIECE_GLOVE
                                                               : BODY_PIECE_BAT;
        ASSERT(clip >= 0 && count == data->pieces[piece].point_count, "the reference names a clip and a whole piece");
        BodyPose pose;
        Mat4 deform[BODY_MAX_BONES];
        body_clip_sample(&data->clips[clip], data->rig.bone_count, (float)frame, &pose);
        body_pose_deform(&data->rig, &pose, deform);
        body_skin(&data->rig, deform, &data->pieces[piece], points, normals);
        for (int i = 0; i < count; i++) {
            float p[3], n[3];
            ASSERT(fgets(line, sizeof(line), file) != NULL, "the reference holds every point");
            ASSERT(sscanf(line, "v %f %f %f %f %f %f", &p[0], &p[1], &p[2], &n[0], &n[1], &n[2]) == 6, "a point");
            worst_point = fmaxf(worst_point, fabsf(points[i].x - p[0]));
            worst_point = fmaxf(worst_point, fabsf(points[i].y - p[1]));
            worst_point = fmaxf(worst_point, fabsf(points[i].z - p[2]));
            worst_normal = fmaxf(worst_normal, fabsf(normals[i].x - n[0]));
            worst_normal = fmaxf(worst_normal, fabsf(normals[i].y - n[1]));
            worst_normal = fmaxf(worst_normal, fabsf(normals[i].z - n[2]));
        }
        frames_held++;
    }
    fclose(file);
    ASSERT(frames_held >= 5, "the reference holds a loop, a scaled leg, the glove, the bat and a throw");
    printf("[%d frames, points within %.6f, normals within %.6f] ", frames_held, worst_point, worst_normal);
    ASSERT(worst_point < 1e-4f, "every point lies where Blender puts it");
    ASSERT(worst_normal < 1e-3f, "every normal faces where Blender's does");
    return TEST_PASSED;
}

int test_body_clip_sample_on_a_frame_is_that_frame_and_between_two_is_between(void)
{
    BodyData* data = loaded();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    const int bones = data->rig.bone_count;
    const BodyClip* swing = &data->clips[BODY_CLIP_SWING];
    BodyPose sampled, first, second, halfway;
    for (int f = 0; f < swing->frame_count; f++) {
        body_clip_sample(swing, bones, (float)f, &sampled);
        ASSERT(
            memcmp(sampled.bones, &swing->frames[f * bones], (size_t)bones * sizeof(BoneMove)) == 0,
            "a clip sampled on a frame is that frame, bit for bit"
        );
    }
    body_clip_sample(swing, bones, 17.0f, &first);
    body_clip_sample(swing, bones, 18.0f, &second);
    body_clip_sample(swing, bones, 17.5f, &sampled);
    body_pose_blend(&first, &second, bones, 0.5f, &halfway);
    ASSERT(pose_difference(&sampled, &halfway, bones) < 1e-6f, "half-way between two frames is half of each");
    ASSERT(pose_difference(&sampled, &first, bones) > 1e-3f, "and is neither of them");
    return TEST_PASSED;
}

int test_body_clip_a_loop_leads_from_its_last_frame_into_its_first(void)
{
    BodyData* data = loaded();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    const int bones = data->rig.bone_count;
    const BodyClip* walk = &data->clips[BODY_CLIP_WALK_GLOVE];
    ASSERT(walk->loops, "a walk loops");
    const float n = (float)walk->frame_count;
    BodyPose last, first, sampled, expected;
    body_clip_sample(walk, bones, n - 1.0f, &last);
    body_clip_sample(walk, bones, 0.0f, &first);
    body_clip_sample(walk, bones, n - 0.5f, &sampled);
    body_pose_blend(&last, &first, bones, 0.5f, &expected);
    ASSERT(
        pose_difference(&sampled, &expected, bones) < 1e-6f, "past its last frame a loop is on its way to its first"
    );
    body_clip_sample(walk, bones, n + 3.0f, &sampled);
    body_clip_sample(walk, bones, 3.0f, &expected);
    ASSERT(same_pose(&sampled, &expected, bones), "a whole cycle later it is where it was");
    return TEST_PASSED;
}

int test_body_clip_a_single_motion_holds_its_ends(void)
{
    BodyData* data = loaded();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    const int bones = data->rig.bone_count;
    const BodyClip* throw_release = &data->clips[BODY_CLIP_THROW_RELEASE];
    ASSERT(!throw_release->loops, "a throw happens once");
    const float last = (float)(throw_release->frame_count - 1);
    BodyPose sampled, end, start;
    body_clip_sample(throw_release, bones, last, &end);
    body_clip_sample(throw_release, bones, 0.0f, &start);
    body_clip_sample(throw_release, bones, last + 0.5f, &sampled);
    ASSERT(same_pose(&sampled, &end, bones), "after its last frame it holds its last frame");
    body_clip_sample(throw_release, bones, -2.0f, &sampled);
    ASSERT(same_pose(&sampled, &start, bones), "before its first frame it holds its first");
    return TEST_PASSED;
}

int test_body_pose_blend_runs_from_one_pose_to_the_other_the_short_way(void)
{
    BodyData* data = loaded();
    ASSERT_NOT_NULL(data, "data/bodies loads");
    const int bones = data->rig.bone_count;
    BodyPose run, stand, blended;
    body_clip_sample(&data->clips[BODY_CLIP_RUN_GLOVE], bones, 4.0f, &run);
    body_clip_sample(&data->clips[BODY_CLIP_STAND_GLOVE], bones, 0.0f, &stand);
    body_pose_blend(&run, &stand, bones, 0.0f, &blended);
    ASSERT(same_pose(&blended, &run, bones), "a blend not begun is where it comes from");
    body_pose_blend(&run, &stand, bones, 1.0f, &blended);
    ASSERT(same_pose(&blended, &stand, bones), "a blend done is where it goes");

    // A rotation written the other way round (its negation) is the same rotation: a blend toward it must arrive by the
    // same short way, not spin round through the long one.
    BodyPose run_backwards = run, short_way, written_backwards;
    for (int i = 0; i < bones; i++)
        for (int k = 0; k < 4; k++)
            run_backwards.bones[i].rotation[k] = -run_backwards.bones[i].rotation[k];
    body_pose_blend(&stand, &run, bones, 0.5f, &short_way);
    body_pose_blend(&stand, &run_backwards, bones, 0.5f, &written_backwards);
    const float gap = pose_difference(&short_way, &written_backwards, bones);
    ASSERT(gap == gap && gap < 1e-5f, "half-way to a turn written backwards is half-way to the turn");
    return TEST_PASSED;
}

int test_body_data_load_refuses_what_it_cannot_read(void)
{
    BodyData data;
    ASSERT_EQ(-1, body_data_load(&data, "data/no_such_bodies"), "a missing directory is refused");
    ASSERT_EQ(0, data.rig.bone_count, "and nothing is kept");
    return TEST_PASSED;
}
