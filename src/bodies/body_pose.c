#include "body_pose.h"

#include <math.h>
#include <string.h>

// ---- Small linear algebra over the column-major Mat4 (element (row, col) is m[col * 4 + row]) ----

static float element(const Mat4* m, int row, int col)
{
    return m->m[col * 4 + row];
}

static Vector3D column(const Mat4* m, int col)
{
    return (Vector3D){m->m[col * 4 + 0], m->m[col * 4 + 1], m->m[col * 4 + 2]};
}

static void set_column(Mat4* m, int col, Vector3D v)
{
    m->m[col * 4 + 0] = v.x;
    m->m[col * 4 + 1] = v.y;
    m->m[col * 4 + 2] = v.z;
}

static float dot3(Vector3D a, Vector3D b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static Vector3D cross3(Vector3D a, Vector3D b)
{
    return (Vector3D){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static Vector3D sub3(Vector3D a, Vector3D b)
{
    return (Vector3D){a.x - b.x, a.y - b.y, a.z - b.z};
}

static Vector3D scale3(Vector3D a, float s)
{
    return (Vector3D){a.x * s, a.y * s, a.z * s};
}

static Vector3D unit3(Vector3D a)
{
    const float len = sqrtf(dot3(a, a));
    return (len > 0.0f) ? scale3(a, 1.0f / len) : a;
}

static Vector3D transform_point(const Mat4* m, Vector3D p)
{
    return (Vector3D){
        element(m, 0, 0) * p.x + element(m, 0, 1) * p.y + element(m, 0, 2) * p.z + element(m, 0, 3),
        element(m, 1, 0) * p.x + element(m, 1, 1) * p.y + element(m, 1, 2) * p.z + element(m, 1, 3),
        element(m, 2, 0) * p.x + element(m, 2, 1) * p.y + element(m, 2, 2) * p.z + element(m, 2, 3),
    };
}

static float determinant(const Mat4* m)
{
    const float* a = m->m;
    const float s0 = a[0] * a[5] - a[4] * a[1], s1 = a[0] * a[6] - a[4] * a[2], s2 = a[0] * a[7] - a[4] * a[3];
    const float s3 = a[1] * a[6] - a[5] * a[2], s4 = a[1] * a[7] - a[5] * a[3], s5 = a[2] * a[7] - a[6] * a[3];
    const float c5 = a[10] * a[15] - a[14] * a[11], c4 = a[9] * a[15] - a[13] * a[11],
                c3 = a[9] * a[14] - a[13] * a[10];
    const float c2 = a[8] * a[15] - a[12] * a[11], c1 = a[8] * a[14] - a[12] * a[10], c0 = a[8] * a[13] - a[12] * a[9];
    return s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
}

static Mat4 inverse(const Mat4* m)
{
    const float* a = m->m;
    const float s0 = a[0] * a[5] - a[4] * a[1], s1 = a[0] * a[6] - a[4] * a[2], s2 = a[0] * a[7] - a[4] * a[3];
    const float s3 = a[1] * a[6] - a[5] * a[2], s4 = a[1] * a[7] - a[5] * a[3], s5 = a[2] * a[7] - a[6] * a[3];
    const float c5 = a[10] * a[15] - a[14] * a[11], c4 = a[9] * a[15] - a[13] * a[11],
                c3 = a[9] * a[14] - a[13] * a[10];
    const float c2 = a[8] * a[15] - a[12] * a[11], c1 = a[8] * a[14] - a[12] * a[10], c0 = a[8] * a[13] - a[12] * a[9];
    const float det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
    const float inv = (det != 0.0f) ? 1.0f / det : 0.0f;
    Mat4 r;
    r.m[0] = (a[5] * c5 - a[6] * c4 + a[7] * c3) * inv;
    r.m[1] = (-a[1] * c5 + a[2] * c4 - a[3] * c3) * inv;
    r.m[2] = (a[13] * s5 - a[14] * s4 + a[15] * s3) * inv;
    r.m[3] = (-a[9] * s5 + a[10] * s4 - a[11] * s3) * inv;
    r.m[4] = (-a[4] * c5 + a[6] * c2 - a[7] * c1) * inv;
    r.m[5] = (a[0] * c5 - a[2] * c2 + a[3] * c1) * inv;
    r.m[6] = (-a[12] * s5 + a[14] * s2 - a[15] * s1) * inv;
    r.m[7] = (a[8] * s5 - a[10] * s2 + a[11] * s1) * inv;
    r.m[8] = (a[4] * c4 - a[5] * c2 + a[7] * c0) * inv;
    r.m[9] = (-a[0] * c4 + a[1] * c2 - a[3] * c0) * inv;
    r.m[10] = (a[12] * s4 - a[13] * s2 + a[15] * s0) * inv;
    r.m[11] = (-a[8] * s4 + a[9] * s2 - a[11] * s0) * inv;
    r.m[12] = (-a[4] * c3 + a[5] * c1 - a[6] * c0) * inv;
    r.m[13] = (a[0] * c3 - a[1] * c1 + a[2] * c0) * inv;
    r.m[14] = (-a[12] * s3 + a[13] * s1 - a[14] * s0) * inv;
    r.m[15] = (a[8] * s3 - a[9] * s1 + a[10] * s0) * inv;
    return r;
}

// ---- Rotations as quaternions (w, x, y, z) ----

static Mat4 rotation_matrix(const float q[4])
{
    const float w = q[0], x = q[1], y = q[2], z = q[3];
    Mat4 r = mat4_identity();
    r.m[0] = 1.0f - 2.0f * (y * y + z * z);
    r.m[1] = 2.0f * (x * y + w * z);
    r.m[2] = 2.0f * (x * z - w * y);
    r.m[4] = 2.0f * (x * y - w * z);
    r.m[5] = 1.0f - 2.0f * (x * x + z * z);
    r.m[6] = 2.0f * (y * z + w * x);
    r.m[8] = 2.0f * (x * z + w * y);
    r.m[9] = 2.0f * (y * z - w * x);
    r.m[10] = 1.0f - 2.0f * (x * x + y * y);
    return r;
}

// The rotation an orthogonal (perhaps scaled) 3x3 makes, with w never negative, as Blender writes it.
static void rotation_of(const Mat4* m, float q[4])
{
    const Vector3D x = unit3(column(m, 0)), y = unit3(column(m, 1)), z = unit3(column(m, 2));
    const float m00 = x.x, m01 = y.x, m02 = z.x, m10 = x.y, m11 = y.y, m12 = z.y, m20 = x.z, m21 = y.z, m22 = z.z;
    const float trace = m00 + m11 + m22;
    if (trace > 0.0f) {
        const float s = 2.0f * sqrtf(trace + 1.0f);
        q[0] = 0.25f * s;
        q[1] = (m21 - m12) / s;
        q[2] = (m02 - m20) / s;
        q[3] = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = 2.0f * sqrtf(1.0f + m00 - m11 - m22);
        q[0] = (m21 - m12) / s;
        q[1] = 0.25f * s;
        q[2] = (m01 + m10) / s;
        q[3] = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = 2.0f * sqrtf(1.0f + m11 - m00 - m22);
        q[0] = (m02 - m20) / s;
        q[1] = (m01 + m10) / s;
        q[2] = 0.25f * s;
        q[3] = (m12 + m21) / s;
    } else {
        const float s = 2.0f * sqrtf(1.0f + m22 - m00 - m11);
        q[0] = (m10 - m01) / s;
        q[1] = (m02 + m20) / s;
        q[2] = (m12 + m21) / s;
        q[3] = 0.25f * s;
    }
    const float len = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    const float sign = (q[0] < 0.0f) ? -1.0f : 1.0f;
    for (int i = 0; i < 4; i++)
        q[i] *= sign / len;
}

// From `a` to `b` the short way: spherically, or in a straight line where the two are nearly one.
static void turn_between(const float a[4], const float b[4], float t, float out[4])
{
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    const float side = (d < 0.0f) ? -1.0f : 1.0f;
    d *= side;
    float wa = 1.0f - t, wb = t;
    if (d < 0.9995f) {
        const float theta = acosf(d);
        const float s = sinf(theta);
        wa = sinf((1.0f - t) * theta) / s;
        wb = sinf(t * theta) / s;
    }
    float len = 0.0f;
    for (int i = 0; i < 4; i++) {
        out[i] = wa * a[i] + wb * side * b[i];
        len += out[i] * out[i];
    }
    len = sqrtf(len);
    for (int i = 0; i < 4; i++)
        out[i] /= len;
}

static void move_between(const BoneMove* a, const BoneMove* b, float t, BoneMove* out)
{
    if (t <= 0.0f) {
        *out = *a;
        return;
    }
    if (t >= 1.0f) {
        *out = *b;
        return;
    }
    for (int i = 0; i < 3; i++) {
        out->location[i] = a->location[i] + (b->location[i] - a->location[i]) * t;
        out->scale[i] = a->scale[i] + (b->scale[i] - a->scale[i]) * t;
    }
    turn_between(a->rotation, b->rotation, t, out->rotation);
}

void body_clip_sample(const BodyClip* clip, int bone_count, float frame, BodyPose* out)
{
    const int n = clip->frame_count;
    int first;
    int second;
    float t;
    if (clip->loops) {
        float f = fmodf(frame, (float)n);
        if (f < 0.0f) f += (float)n;
        first = (int)f;
        if (first >= n) first = n - 1;
        second = (first + 1) % n;
        t = f - (float)first;
    } else {
        const float f = (frame < 0.0f) ? 0.0f : ((frame > (float)(n - 1)) ? (float)(n - 1) : frame);
        first = (int)f;
        second = (first + 1 < n) ? first + 1 : first;
        t = f - (float)first;
    }
    const BoneMove* a = &clip->frames[first * bone_count];
    const BoneMove* b = &clip->frames[second * bone_count];
    for (int i = 0; i < bone_count; i++)
        move_between(&a[i], &b[i], t, &out->bones[i]);
}

void body_pose_blend(const BodyPose* from, const BodyPose* to, int bone_count, float weight, BodyPose* out)
{
    for (int i = 0; i < bone_count; i++)
        move_between(&from->bones[i], &to->bones[i], weight, &out->bones[i]);
}

// A bone's move as a matrix: placed, then turned, then scaled, in its own space.
static Mat4 move_matrix(const BoneMove* move)
{
    Mat4 m = rotation_matrix(move->rotation);
    for (int c = 0; c < 3; c++)
        for (int r = 0; r < 3; r++)
            m.m[c * 4 + r] *= move->scale[c];
    m.m[12] = move->location[0];
    m.m[13] = move->location[1];
    m.m[14] = move->location[2];
    return m;
}

void body_pose_deform(const Rig* rig, const BodyPose* pose, Mat4 out[BODY_MAX_BONES])
{
    Mat4 posed[BODY_MAX_BONES];
    for (int i = 0; i < rig->bone_count; i++) {
        const RigBone* bone = &rig->bones[i];
        const Mat4 move = move_matrix(&pose->bones[i]);
        if (bone->parent < 0) {
            posed[i] = mat4_mul(bone->rest, move);
        } else {
            const Mat4 parent_rest = inverse(&rig->bones[bone->parent].rest);
            const Mat4 from_parent = mat4_mul(parent_rest, bone->rest);
            posed[i] = mat4_mul(mat4_mul(posed[bone->parent], from_parent), move);
        }
        const Mat4 rest_inverse = inverse(&bone->rest);
        out[i] = mat4_mul(posed[i], rest_inverse);
    }
}

// ---- Blender's dual-quaternion skinning (armature modifier, "preserve volume") ----

typedef struct {
    float quat[4];
    float trans[4];
    Mat4 scale; // a scaled bone's scale, in the armature's space
    bool scaled;
} DualQuat;

static void set_translation(DualQuat* dq, Vector3D t)
{
    const float* q = dq->quat;
    dq->trans[0] = -0.5f * (t.x * q[1] + t.y * q[2] + t.z * q[3]);
    dq->trans[1] = 0.5f * (t.x * q[0] + t.y * q[3] - t.z * q[2]);
    dq->trans[2] = 0.5f * (-t.x * q[3] + t.y * q[0] + t.z * q[1]);
    dq->trans[3] = 0.5f * (t.x * q[2] - t.y * q[1] + t.z * q[0]);
}

static bool is_orthonormal(const Mat4* m)
{
    const Vector3D c[3] = {column(m, 0), column(m, 1), column(m, 2)};
    for (int i = 0; i < 3; i++) {
        if (fabsf(dot3(c[i], c[i]) - 1.0f) > 1.5e-5f) return false;
        for (int j = i + 1; j < 3; j++)
            if (fabsf(dot3(c[i], c[j])) > 1.5e-5f) return false;
    }
    return true;
}

// A bone's deformation split into a turn and a shift, and a scale kept apart where the bone is scaled.
static DualQuat bone_dual_quat(const Mat4* rest, const Mat4* deform)
{
    DualQuat dq = {.scaled = false};
    const Mat4 posed = mat4_mul(*deform, *rest);
    const Vector3D size = {
        sqrtf(dot3(column(&posed, 0), column(&posed, 0))), sqrtf(dot3(column(&posed, 1), column(&posed, 1))),
        sqrtf(dot3(column(&posed, 2), column(&posed, 2)))
    };
    const Vector3D stretch = {size.x - 1.0f, size.y - 1.0f, size.z - 1.0f};
    Mat4 turn = *deform;
    if (!is_orthonormal(deform) || determinant(deform) < 0.0f || dot3(stretch, stretch) > 1e-8f) {
        // The posed bone, orthogonal about its own length (its Y axis), as the turn; what is left over is the scale.
        Mat4 axes = posed;
        const Vector3D y = unit3(column(&posed, 1));
        const Vector3D z = unit3(cross3(column(&posed, 0), y));
        set_column(&axes, 0, cross3(y, z));
        set_column(&axes, 1, y);
        set_column(&axes, 2, z);
        float q[4];
        rotation_of(&axes, q);
        Mat4 posed_turn = rotation_matrix(q);
        posed_turn.m[12] = posed.m[12];
        posed_turn.m[13] = posed.m[13];
        posed_turn.m[14] = posed.m[14];
        const Mat4 rest_inverse = inverse(rest);
        turn = mat4_mul(posed_turn, rest_inverse);
        const Mat4 posed_turn_inverse = inverse(&posed_turn);
        const Mat4 scale = mat4_mul(posed_turn_inverse, posed);
        dq.scale = mat4_mul(mat4_mul(*rest, scale), rest_inverse);
        dq.scaled = true;
    }
    rotation_of(&turn, dq.quat);
    set_translation(&dq, (Vector3D){turn.m[12], turn.m[13], turn.m[14]});
    return dq;
}

// A scaled bone moves each point it holds by its scale first: folded into this point's shift, as Blender does.
static DualQuat for_point(const DualQuat* dq, Vector3D point)
{
    DualQuat out = *dq;
    if (!dq->scaled) return out;
    const Vector3D d = sub3(transform_point(&dq->scale, point), point);
    const float* q = dq->quat;
    out.trans[0] -= 0.5f * (q[1] * d.x + q[2] * d.y + q[3] * d.z);
    out.trans[1] += 0.5f * (q[0] * d.x + q[2] * d.z - q[3] * d.y);
    out.trans[2] += 0.5f * (q[0] * d.y + q[3] * d.x - q[1] * d.z);
    out.trans[3] += 0.5f * (q[0] * d.z + q[1] * d.y - q[2] * d.x);
    out.scaled = false;
    return out;
}

static Vector3D apply_dual_quat(const float quat[4], const float trans[4], Vector3D p)
{
    const float w = quat[0], x = quat[1], y = quat[2], z = quat[3];
    const float t0 = trans[0], t1 = trans[1], t2 = trans[2], t3 = trans[3];
    const Vector3D r = {
        (w * w + x * x - y * y - z * z) * p.x + 2.0f * (x * y - w * z) * p.y + 2.0f * (x * z + w * y) * p.z,
        2.0f * (x * y + w * z) * p.x + (w * w + y * y - x * x - z * z) * p.y + 2.0f * (y * z - w * x) * p.z,
        2.0f * (x * z - w * y) * p.x + 2.0f * (y * z + w * x) * p.y + (w * w + z * z - x * x - y * y) * p.z,
    };
    const Vector3D t = {
        2.0f * (-t0 * x + w * t1 - t2 * z + y * t3), 2.0f * (-t0 * y + t1 * z - x * t3 + w * t2),
        2.0f * (-t0 * z + x * t2 + w * t3 - t1 * y)
    };
    float len2 = w * w + x * x + y * y + z * z;
    len2 = (len2 > 0.0f) ? 1.0f / len2 : 0.0f;
    return (Vector3D){(r.x + t.x) * len2, (r.y + t.y) * len2, (r.z + t.z) * len2};
}

static Vector3D skin_point(const DualQuat bones[BODY_MAX_BONES], const BodyInfluences* influences, Vector3D point)
{
    float quat[4] = {0};
    float trans[4] = {0};
    float total = 0.0f;
    for (int i = 0; i < influences->count; i++) {
        float weight = influences->weight[i];
        if (weight <= 0.0f) continue;
        const DualQuat dq = for_point(&bones[influences->bone[i]], point);
        // each added the short way round from the sum so far
        if (quat[0] * dq.quat[0] + quat[1] * dq.quat[1] + quat[2] * dq.quat[2] + quat[3] * dq.quat[3] < 0.0f) {
            weight = -weight;
        }
        for (int k = 0; k < 4; k++) {
            quat[k] += weight * dq.quat[k];
            trans[k] += weight * dq.trans[k];
        }
        total += influences->weight[i];
    }
    if (total <= 0.0001f) return point;
    for (int k = 0; k < 4; k++) {
        quat[k] /= total;
        trans[k] /= total;
    }
    return apply_dual_quat(quat, trans, point);
}

void body_skin(
    const Rig* rig, const Mat4 deform[BODY_MAX_BONES], const BodyPiece* piece, Vector3D* out_points,
    Vector3D* out_normals
)
{
    DualQuat bones[BODY_MAX_BONES];
    for (int i = 0; i < rig->bone_count; i++)
        bones[i] = bone_dual_quat(&rig->bones[i].rest, &deform[i]);
    for (int p = 0; p < piece->point_count; p++)
        out_points[p] = skin_point(bones, &piece->influences[p], piece->rest_points[p]);

    // Smooth normals: each triangle's facing, weighted by its angle at the corner.
    memset(out_normals, 0, (size_t)piece->point_count * sizeof(Vector3D));
    for (int t = 0; t < piece->triangle_count; t++) {
        int ids[3];
        for (int c = 0; c < 3; c++)
            ids[c] = piece->corners[piece->triangles[t * 3 + c]].point;
        const Vector3D a = out_points[ids[0]], b = out_points[ids[1]], c = out_points[ids[2]];
        const Vector3D facing = unit3(cross3(sub3(b, a), sub3(c, a)));
        const Vector3D at[3] = {a, b, c};
        for (int k = 0; k < 3; k++) {
            const Vector3D to_next = unit3(sub3(at[(k + 1) % 3], at[k]));
            const Vector3D to_prev = unit3(sub3(at[(k + 2) % 3], at[k]));
            float cosine = dot3(to_next, to_prev);
            cosine = (cosine > 1.0f) ? 1.0f : ((cosine < -1.0f) ? -1.0f : cosine);
            const float angle = acosf(cosine);
            Vector3D* n = &out_normals[ids[k]];
            n->x += facing.x * angle;
            n->y += facing.y * angle;
            n->z += facing.z * angle;
        }
    }
    for (int p = 0; p < piece->point_count; p++)
        out_normals[p] = unit3(out_normals[p]);
}
