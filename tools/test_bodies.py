"""The players' bodies in data/bodies are baked from one source and keep its shape (tools/bodies/bake.py).

The game reads them in src/bodies/body_load.c and holds the skinning to Blender's in tests/unit/test_body_pose.c; what
this holds is the data itself: every file baked, every clip the game names there and whole, every piece one closed
surface, and every triangle taking its colour from exactly one of the boxes a club's kit is painted into
(src/core/kit_atlas.c), so a kit never bleeds from one part of a player into another.
"""

from pathlib import Path
import re
import unittest

REPO = Path(__file__).resolve().parent.parent
BODIES = REPO / "data" / "bodies"
BAKED = "# PNB "
PIECES = ("body", "glove", "bat")
DRESSES = {"bare", "glove", "bat"}
HEADER_WORDS = ("name", "frames", "loop", "dress", "begins", "ends")


def lines(path, tag):
    return [line.split()[1:] for line in path.read_text().splitlines() if line.startswith(tag + " ")]


def bone_count():
    return len(lines(BODIES / "rig.txt", "bone"))


def clip_names_the_game_reads():
    source = (REPO / "src" / "bodies" / "body_load.c").read_text()
    table = source[source.index("CLIP_NAMES[BODY_CLIP_COUNT]"):source.index("};", source.index("CLIP_NAMES[BODY_CLIP_COUNT]"))]
    return re.findall(r'= "([a-z_]+)"', table)


def clip_header(name):
    """A clip's header as words by name: `clip NAME frames N loop L dress D begins B ends E`."""
    words = lines(BODIES / "clips" / (name + ".txt"), "clip")[0]
    return dict(zip(words[1::2], words[2::2]), name=words[0])


def clip_frames(name):
    """Every frame of a clip, each a list of its bones' moves (place, turn, scale)."""
    path = BODIES / "clips" / (name + ".txt")
    moves = [[float(x) for x in m] for m in lines(path, "b")]
    bones = bone_count()
    return [moves[i:i + bones] for i in range(0, len(moves), bones)]


def same_move(a, b):
    """Two moves of a bone are the same pose: one place and scale to 1e-5, and one turn (q and -q are one turn) to
    about a sixth of a degree, just above the seven digits the bake writes."""
    turn = abs(sum(x * y for x, y in zip(a[3:7], b[3:7])))
    return all(abs(x - y) <= 1e-5 for x, y in zip(a[:3] + a[7:], b[:3] + b[7:])) and turn >= 1.0 - 1e-6


def kit_cuts():
    """The atlas's cuts, as fractions of its size, read from the code that paints it."""
    source = (REPO / "src" / "core" / "kit_atlas.c").read_text()
    cuts = {}
    for name in ("x_p1", "x_mid", "x_r", "y_top", "y_mid", "y_hlm"):
        match = re.search(rf"const int {name} = \(size \* (\d+)\) / 1000;", source)
        if match is None:
            raise ValueError(f"kit_atlas.c defines no {name}")
        cuts[name] = int(match.group(1)) / 1000
    return cuts


def kit_box(u, v, c):
    """Which of the atlas's ten boxes a texture coordinate falls in, as kit_synthesize_rgba paints them (top-down,
    so y = 1 - v)."""
    x, y = u, 1.0 - v
    if y < c["y_mid"]:
        if x < c["x_mid"]:
            return "jersey"
        if y < c["y_top"]:
            return "skin" if x < c["x_r"] else "hair"
        return "wristbands" if x < c["x_r"] else "cleats, glove and bat"
    if x < c["x_p1"]:
        return "pants"
    if x < c["x_mid"]:
        return "pants panel"
    if x < c["x_r"]:
        return "socks and ball"
    return "helmet" if y < c["y_hlm"] else "collar"


class BodiesTest(unittest.TestCase):
    def test_every_file_is_baked_from_the_source(self):
        files = sorted(BODIES.rglob("*.txt"))
        self.assertGreater(len(files), len(PIECES) + 1)
        for path in files:
            self.assertTrue(path.read_text().startswith(BAKED), f"{path.relative_to(REPO)} was not baked")

    def test_every_clip_the_game_reads_is_there_and_whole(self):
        names = clip_names_the_game_reads()
        self.assertGreater(len(names), 0)
        bones = bone_count()
        self.assertEqual(sorted(p.stem for p in (BODIES / "clips").glob("*.txt")), sorted(names))
        for name in names:
            path = BODIES / "clips" / (name + ".txt")
            self.assertEqual(len(lines(path, "clip")), 1, f"{name}: one header")
            header = clip_header(name)
            self.assertEqual(sorted(header), sorted(HEADER_WORDS), f"{name}: a header of {HEADER_WORDS}")
            self.assertEqual(header["name"], name)
            self.assertIn(header["dress"], DRESSES, f"{name}: a dress the game knows")
            self.assertIn(header["loop"], ("0", "1"))
            frames = header["frames"]
            self.assertEqual(len(lines(path, "f")), int(frames), f"{name}: as many frames as it says")
            moves = lines(path, "b")
            self.assertEqual(len(moves), int(frames) * bones, f"{name}: every bone moved in every frame")
            self.assertTrue(all(len(m) == 10 for m in moves), f"{name}: place, turn and scale in every move")

    def test_every_clip_played_once_meets_its_neighbours(self):
        """A clip played once begins on the last frame of the clip it names as `begins` and ends on the first frame of
        the one it names as `ends` (a resting pose is a clip of one frame), so bodies meet there without a fade. A
        loop names neither: it comes round on itself. A swing names no end, since play decides what follows it."""
        names = clip_names_the_game_reads()
        joins = 0
        for name in names:
            header = clip_header(name)
            if header["loop"] == "1":
                self.assertEqual((header["begins"], header["ends"]), ("-", "-"), f"{name}: a loop names no neighbour")
                continue
            if header["frames"] == "1":
                continue
            self.assertNotEqual(header["begins"], "-", f"{name}: a clip played once begins somewhere")
            for side, neighbour in (("begins", header["begins"]), ("ends", header["ends"])):
                if neighbour == "-":
                    continue
                self.assertIn(neighbour, names, f"{name} {side} on {neighbour}, a clip the game draws")
                ours = clip_frames(name)[0 if side == "begins" else -1]
                theirs = clip_frames(neighbour)[-1 if side == "begins" else 0]
                for bone, (a, b) in enumerate(zip(ours, theirs)):
                    self.assertTrue(same_move(a, b), f"{name} {side} on {neighbour}, but bone {bone} differs")
                joins += 1
        self.assertGreater(joins, 0)

    def test_every_piece_is_one_closed_surface(self):
        for name in PIECES:
            path = BODIES / (name + ".txt")
            points = len(lines(path, "p"))
            corners = [int(c[0]) for c in lines(path, "c")]
            triangles = [[int(i) for i in t] for t in lines(path, "t")]
            self.assertTrue(all(0 <= c < points for c in corners), f"{name}: every corner on a point")
            self.assertTrue(all(0 <= i < len(corners) for t in triangles for i in t), f"{name}: every triangle on corners")
            edges = {}
            for t in triangles:
                ps = [corners[i] for i in t]
                for a, b in ((ps[0], ps[1]), (ps[1], ps[2]), (ps[2], ps[0])):
                    edges[(a, b)] = edges.get((a, b), 0) + 1
            # closed and consistently wound: every edge walked once each way
            for (a, b), n in edges.items():
                self.assertEqual(n, 1, f"{name}: the edge {a}-{b} is walked {n} times the same way")
                self.assertEqual(edges.get((b, a), 0), 1, f"{name}: the edge {a}-{b} has no face on its other side")
            self.assertEqual(len({p for t in triangles for p in (corners[i] for i in t)}), points, f"{name}: no loose points")

    def test_every_triangle_takes_its_colour_from_one_kit_box(self):
        cuts = kit_cuts()
        for name in PIECES:
            path = BODIES / (name + ".txt")
            uvs = [(float(c[1]), float(c[2])) for c in lines(path, "c")]
            for t in lines(path, "t"):
                boxes = {kit_box(*uvs[int(i)], cuts) for i in t}
                self.assertEqual(len(boxes), 1, f"{name}: a triangle spans the kit boxes {boxes}")


if __name__ == "__main__":
    unittest.main()
