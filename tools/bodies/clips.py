"""Edit the players' clips in assets/bodies/bodies.blend by script, on the real rig, inside Blender.

Write a script that imports this module, and run it through tools/bodies/edit.sh, which opens the source in the Blender
the repo's flake pins, runs the script and saves the source. Then bake the data and check it:

    tools/bodies/edit.sh my_edit.py
    tools/bodies/bake.sh
    nix develop --command make check      # tools/test_bodies.py holds every clip's meetings exact

A pose is a dict from bone name to (place, turn, scale), each bone's move from its rest in its own space, turns as
quaternions. Every operation reads a clip's pose at every whole frame, computes new poses, and keys every frame it
changes, so the bake reads exactly what was computed. Frames are counted from 0, the clip's first.

Reading:   pose_of(clip) a one-frame clip's pose; first_of(clip), last_of(clip); frames(action) every frame's pose.
Making:    mix(a, b, w) part way from one pose to another; posed(pose, aims, lift) bones laid along directions of the
           armature's space; turned(pose, turns) bones turned about its axes; mirrored(aims) an aim for both sides;
           eased(keys, count) a clip's frames eased between (frame, pose) keys.
Changing:  correct(clip, side, pose, over) shifts a clip's own motion so it begins or ends on a pose;
           settle(clip, start, end, pose) crossfades a clip's motion into a pose; check(clip, start, end, pose) stops a
           clip at a frame and eases from there into a pose; write(action, poses, lo, hi) keys poses directly.
Creating:  create(name, poses, dress, begins, ends) a new clip; a resting pose is a clip of one frame.

A clip played once names the clips it meets in `begins` and `ends` (custom properties of its action, which the bake
writes into its header); a loop names neither. A new clip the game plays also needs its name in body_load.c and a way
for BodyView to choose it. The rig is Z-up and faces -Y, its left side towards +X; the 2013 weights hold an upper arm
up to about shoulder height, and no higher.

For example, the winners' cheer was made from the standing body, the pitcher's crouch for its legs, and arms aimed:

    import clips
    stand, crouch = clips.pose_of("stand_bare"), clips.last_of("pitch_down")
    def legs(w):
        bent = clips.mix(stand, crouch, w)
        return {n: (bent[n] if n in clips.LEGS else stand[n]) for n in clips.BONES}
    up = clips.mirrored([("upper_arm", (0.75, -0.55, 0.3)), ("forearm", (0.12, -0.15, 1.0)), ("hand", (0.05, -0.1, 1.0))])
    pumped = clips.mirrored([("upper_arm", (0.6, -0.75, 0.1)), ("forearm", (0.1, -0.6, 0.8)), ("hand", (0.05, -0.5, 0.8))])
    keys = [(0, clips.posed(stand, up)), (5, clips.posed(legs(0.55), pumped)), (9, clips.posed(stand, up, lift=0.6)),
            (13, clips.posed(legs(0.3), up)), (20, clips.posed(stand, up))]
    clips.create("cheer", clips.eased(keys, 20), "bare", "", "").use_cyclic = True
"""

import math

import bpy
from mathutils import Matrix, Quaternion, Vector

rig = bpy.data.objects["rig"]
scene = bpy.context.scene
BONES = [b.name for b in rig.pose.bones]
LEGS = ("hips", "thigh.L", "shin.L", "foot.L", "toe.L", "heel.L", "thigh.R", "shin.R", "foot.R", "toe.R", "heel.R")
# The axes of the armature's space a leg turns about: about FORWARD it swings out to the side, about SIDEWAYS it lifts.
FORWARD, SIDEWAYS = (0.0, 1.0, 0.0), (1.0, 0.0, 0.0)


def play(action):
    rig.animation_data.action = action
    if action.slots:
        rig.animation_data.action_slot = action.slots[0]


def span(action):
    return int(action.frame_start), int(action.frame_end)


def current_pose():
    """The rig's pose as it stands now."""
    pose = {}
    for b in rig.pose.bones:
        q = b.rotation_quaternion.copy() if b.rotation_mode == "QUATERNION" else b.rotation_euler.to_quaternion()
        q.normalize()
        pose[b.name] = (b.location.copy(), q, b.scale.copy())
    return pose


def read(action, frame):
    """A clip's pose at one of Blender's frames."""
    play(action)
    scene.frame_set(frame)
    return current_pose()


def frames(action):
    first, last = span(action)
    return [read(action, f) for f in range(first, last + 1)]


def pose_of(name):
    """A resting pose: the only frame of a one-frame clip."""
    action = bpy.data.actions[name]
    return read(action, span(action)[0])


def first_of(name):
    return frames(bpy.data.actions[name])[0]


def last_of(name):
    return frames(bpy.data.actions[name])[-1]


def write(action, poses, lo, hi):
    """Key poses[i] at the clip's frame i for every i in lo..hi, replacing the keys there. The frames either side keep
    their own poses, keyed too, so the curve outside the range is not bent by the keys removed inside it."""
    first, last = span(action)
    lo, hi = max(0, lo - 1), min(last - first, hi + 1)
    play(action)
    a, b = first + lo, first + hi
    # beyond the clip's last frame nothing is drawn: keys there only bend Blender's curve into the last frame
    top = b + 10 if hi == last - first else b
    for layer in action.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for fc in bag.fcurves:
                    for k in [k for k in fc.keyframe_points if a <= round(k.co.x) <= top][::-1]:
                        fc.keyframe_points.remove(k)
    previous = {}
    for i in range(lo, hi + 1):
        scene.frame_set(first + i)
        for bone in rig.pose.bones:
            loc, q, scale = poses[i][bone.name]
            q = q.copy()
            if bone.name in previous and previous[bone.name].dot(q) < 0:
                q.negate()  # the same turn as the last frame's side, so Blender's curve takes the short way
            previous[bone.name] = q
            bone.location, bone.scale = loc, scale
            if bone.rotation_mode == "QUATERNION":
                bone.rotation_quaternion = q
                bone.keyframe_insert("rotation_quaternion", frame=first + i)
            else:
                bone.rotation_euler = q.to_euler(bone.rotation_mode, bone.rotation_euler)
                bone.keyframe_insert("rotation_euler", frame=first + i)
            bone.keyframe_insert("location", frame=first + i)
            bone.keyframe_insert("scale", frame=first + i)


def smooth(t):
    """0 to 1 with no speed at either end."""
    t = min(1.0, max(0.0, t))
    return t * t * t * (t * (t * 6 - 15) + 10)


def mix(a, b, w):
    """Pose a, a fraction w of the way to pose b."""
    out = {}
    for n in BONES:
        la, qa, sa = a[n]
        lb, qb, sb = b[n]
        out[n] = (la.lerp(lb, w), qa.slerp(qb, w), sa.lerp(sb, w))
    return out


def shifted(pose, base, target, w):
    """A pose moved by a fraction w of the move that takes base to target."""
    out = {}
    for n in BONES:
        l, q, s = pose[n]
        lb, qb, sb = base[n]
        lt, qt, st = target[n]
        d = qt @ qb.inverted()
        if d.w < 0:
            d.negate()
        out[n] = (l + (lt - lb) * w, Quaternion().slerp(d, w) @ q, s + (st - sb) * w)
    return out


def eased(keys, count):
    """`count` frames eased between keys, each (frame, pose), the first at frame 0; a loop's last key is its first."""
    poses = []
    for f in range(count):
        (f0, a), (f1, b) = next((k, k1) for k, k1 in zip(keys, keys[1:]) if k[0] <= f < k1[0])
        poses.append(mix(a, b, smooth((f - f0) / (f1 - f0))))
    return poses


def _set(pose):
    rig.animation_data.action = None
    for b in rig.pose.bones:
        loc, q, scale = pose[b.name]
        b.location, b.scale = loc, scale
        if b.rotation_mode == "QUATERNION":
            b.rotation_quaternion = q
        else:
            b.rotation_euler = q.to_euler(b.rotation_mode)
    bpy.context.view_layer.update()


def _turn_about_head(pb, turn):
    m = pb.matrix.copy()
    head = m.translation.copy()
    pb.matrix = Matrix.Translation(head) @ turn @ Matrix.Translation(-head) @ m
    bpy.context.view_layer.update()  # before its children are moved in turn


def posed(base, aims=(), lift=0.0):
    """`base` with the whole body lifted, and bones aimed: each (bone, direction) lays the bone's length along a
    direction of the armature's space, its children following. Aim a parent before its children."""
    _set(base)
    if lift:
        hips = rig.pose.bones["hips"]
        hips.matrix = Matrix.Translation((0.0, 0.0, lift)) @ hips.matrix
        bpy.context.view_layer.update()
    for name, direction in aims:
        pb = rig.pose.bones[name]
        along = pb.matrix.to_3x3().col[1].normalized()
        _turn_about_head(pb, along.rotation_difference(Vector(direction).normalized()).to_matrix().to_4x4())
    return current_pose()


def turned(base, turns):
    """`base` with bones turned about axes of the armature's space through their heads, each (bone, axis, degrees),
    their children following."""
    _set(base)
    for name, axis, degrees in turns:
        _turn_about_head(rig.pose.bones[name], Matrix.Rotation(math.radians(degrees), 4, Vector(axis)))
    return current_pose()


def mirrored(aims):
    """Aims, each (bone without its side, direction for the left), for the left side and mirrored for the right."""
    return [a for name, (x, y, z) in aims for a in ((name + ".L", (x, y, z)), (name + ".R", (-x, y, z)))]


def correct(name, side, target, over):
    """Shift the clip's own motion so its first (side "begins") or last ("ends") frame is target, fully there and
    fading out over `over` frames: for small gaps, keeping the clip's motion."""
    action = bpy.data.actions[name]
    poses = frames(action)
    n = len(poses)
    if side == "begins":
        base = poses[0]
        new = [shifted(p, base, target, 1 - smooth(i / over)) if i < over else p for i, p in enumerate(poses)]
        write(action, new, 0, over - 1)
    else:
        base = poses[-1]
        new = [shifted(p, base, target, smooth((i - (n - 1 - over)) / over)) if i > n - 1 - over else p
               for i, p in enumerate(poses)]
        write(action, new, n - over, n - 1)


def settle(name, start, end, target):
    """Crossfade the clip's own motion into target from frame start to end, and hold target to the clip's end."""
    action = bpy.data.actions[name]
    poses = frames(action)
    new = [p if i <= start else mix(p, target, smooth((i - start) / (end - start))) for i, p in enumerate(poses)]
    write(action, new, start + 1, len(poses) - 1)


def check(name, start, end, target):
    """Stop the clip at frame start, then ease from there into target by frame end, and hold it to the clip's end."""
    action = bpy.data.actions[name]
    poses = frames(action)
    stopped = poses[start]
    new = poses[:start + 1] + [mix(stopped, target, smooth((i - start) / (end - start)))
                               for i in range(start + 1, len(poses))]
    write(action, new, start + 1, len(poses) - 1)


def create(name, poses, dress, begins, ends):
    """A new clip of these poses, one a frame, carrying `dress` in the source (bare, glove or bat) and naming the clips
    it meets ("" for none)."""
    action = bpy.data.actions.new(name)
    action.use_fake_user = True
    rig.animation_data.action = action
    scene.frame_set(1)
    for b in rig.pose.bones:  # one key on every curve first, so write() finds them all
        b.keyframe_insert("location", frame=1)
        b.keyframe_insert("rotation_euler" if b.rotation_mode != "QUATERNION" else "rotation_quaternion", frame=1)
        b.keyframe_insert("scale", frame=1)
    action.use_frame_range = True
    action.frame_start, action.frame_end = 1, len(poses)
    write(action, poses, 0, len(poses) - 1)
    action["dress"], action["begins"], action["ends"] = dress, begins, ends
    return action


def save():
    """Save the source in place, as edit.sh does after a script, without leaving Blender's backup copy beside it."""
    rig.animation_data.action = None
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_mainfile()
