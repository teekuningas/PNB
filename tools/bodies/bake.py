"""Bake the players' bodies in data/bodies from their one source, assets/bodies/bodies.blend.

Run through tools/bodies/bake.sh, which opens the source in the Blender the repo's flake pins:

    tools/bodies/bake.sh                    # writes data/bodies/ and the parity reference for the unit tier
    tools/bodies/bake.sh OUTDIR REFERENCE   # writes elsewhere

The source holds one rig (`rig`), the one `body` bound to it, the two pieces a player may be dressed in (`glove`,
`bat`), and one action per clip, which names its dress (the custom property `dress`: bare, glove or bat) and the
frames that make it (its manual frame range). A clip played once also names the clips it meets: `begins`, the clip on
whose last frame it begins, and `ends`, the clip on whose first frame it ends; a resting pose is a clip of one frame,
so a withdrawal `ends` on `ready`. tools/test_bodies.py holds every such meeting exact. The game draws them as
src/bodies/ reads them:

    rig.txt        each bone: its name, its parent, and its rest in the armature's space
    body.txt, glove.txt, bat.txt
                   each piece: its points at rest with the bones that move them and how much, the corners the screen
                   draws (a point and its place in the kit's texture), and the triangles over those corners
    clips/NAME.txt each clip: its dress, whether it loops, the clips it meets (below), and every frame's pose, each
                   bone moved from its rest

Blender is Z-up with -Y forward; the game is Y-up with +Z forward, and everything is written in the game's axes. The
reference holds a few frames as Blender deforms them, so the unit tier can hold the game's skinning to Blender's.
"""

import os
import sys

import bpy
from mathutils import Matrix

PIECES = ("body", "glove", "bat")
# Frames the parity test holds the game to: a loop, the left leg's scaled bones, the glove raised, the bat in both
# hands as the withdrawal draws it back, and a throw at full stretch.
REFERENCE_FRAMES = (("walk_bare", 5), ("run_glove", 13), ("pitch_up", 13), ("withdraw", 29), ("throw_load", 9))
GAME_AXES = Matrix(((1, 0, 0, 0), (0, 0, 1, 0), (0, -1, 0, 0), (0, 0, 0, 1)))
HEADER = "# PNB %s, baked from assets/bodies/bodies.blend by tools/bodies/bake.py\n"


def game_point(v):
    p = GAME_AXES @ v
    return (p.x, p.y, p.z)


def numbers(values):
    return " ".join("%.7g" % x for x in values)


def write_rig(path, rig):
    with open(path, "w") as f:
        f.write(HEADER % "rig")
        names = [b.name for b in rig.data.bones]
        for bone in rig.data.bones:
            parent = names.index(bone.parent.name) if bone.parent else -1
            rest = GAME_AXES @ bone.matrix_local
            f.write("bone %s %d %s\n" % (bone.name, parent, numbers(x for row in rest for x in row)))
    return names


def write_piece(path, piece, bones):
    mesh = piece.data
    groups = {g.index: g.name for g in piece.vertex_groups}
    uvs = mesh.uv_layers.active.data
    with open(path, "w") as f:
        f.write(HEADER % piece.name)
        for v in mesh.vertices:
            weights = [(bones.index(groups[g.group]), g.weight) for g in v.groups if g.weight > 0]
            f.write("p %s %d %s\n" % (numbers(game_point(v.co)), len(weights), numbers(x for w in weights for x in w)))
        corners = {}
        for loop in mesh.loops:
            key = (loop.vertex_index, round(uvs[loop.index].uv.x, 6), round(uvs[loop.index].uv.y, 6))
            if key not in corners:
                corners[key] = len(corners)
                f.write("c %d %s\n" % (key[0], numbers(key[1:])))
        for poly in mesh.polygons:
            ids = []
            for li in poly.loop_indices:
                loop = mesh.loops[li]
                ids.append(corners[(loop.vertex_index, round(uvs[li].uv.x, 6), round(uvs[li].uv.y, 6))])
            f.write("t %d %d %d\n" % tuple(ids))


def play(rig, action):
    rig.animation_data.action = action
    if action.slots:
        rig.animation_data.action_slot = action.slots[0]


def write_clip(path, rig, action):
    scene = bpy.context.scene
    play(rig, action)
    first, last = int(action.frame_start), int(action.frame_end)
    previous = {}
    with open(path, "w") as f:
        f.write(HEADER % ("clip " + action.name))
        f.write("clip %s frames %d loop %d dress %s begins %s ends %s\n" % (
            action.name, last - first + 1, int(action.use_cyclic), action["dress"],
            action.get("begins") or "-", action.get("ends") or "-"))
        for frame in range(first, last + 1):
            scene.frame_set(frame)
            f.write("f %d\n" % (frame - first))
            for bone in rig.data.bones:
                loc, rot, scale = rig.pose.bones[bone.name].matrix_basis.decompose()
                # each frame's rotation on the same side as the last one's, so a blend between them takes the short way
                if bone.name in previous and previous[bone.name].dot(rot) < 0:
                    rot.negate()
                previous[bone.name] = rot
                f.write("b %s\n" % numbers((*loc, rot.w, rot.x, rot.y, rot.z, *scale)))


def write_reference(path, rig):
    scene = bpy.context.scene
    with open(path, "w") as f:
        f.write(HEADER % "parity reference")
        for clip, frame in REFERENCE_FRAMES:
            action = bpy.data.actions[clip]
            play(rig, action)
            scene.frame_set(int(action.frame_start) + frame)
            depsgraph = bpy.context.evaluated_depsgraph_get()
            dress = action["dress"]
            for name in ("body",) + ((dress,) if dress != "bare" else ()):
                piece = bpy.data.objects[name]
                mesh = piece.evaluated_get(depsgraph).to_mesh()
                f.write("frame %s %d %s %d\n" % (clip, frame, name, len(mesh.vertices)))
                for v in mesh.vertices:
                    f.write("v %s %s\n" % (numbers(game_point(v.co)), numbers(game_point(v.normal))))
                piece.evaluated_get(depsgraph).to_mesh_clear()


def bake(outdir, reference):
    rig = bpy.data.objects["rig"]
    os.makedirs(os.path.join(outdir, "clips"), exist_ok=True)
    bones = write_rig(os.path.join(outdir, "rig.txt"), rig)
    for name in PIECES:
        write_piece(os.path.join(outdir, name + ".txt"), bpy.data.objects[name], bones)
    for action in sorted(bpy.data.actions, key=lambda a: a.name):
        write_clip(os.path.join(outdir, "clips", action.name + ".txt"), rig, action)
        print("baked clip %-14s %3d frames, dressed %s" % (action.name, int(action.frame_end - action.frame_start) + 1, action["dress"]))
    os.makedirs(os.path.dirname(reference), exist_ok=True)
    write_reference(reference, rig)
    rig.animation_data.action = None
    print("baked the rig, %d pieces and %d clips into %s" % (len(PIECES), len(bpy.data.actions), outdir))


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    bake(args[0] if args else "data/bodies", args[1] if len(args) > 1 else "tests/unit/data/body_reference.txt")
