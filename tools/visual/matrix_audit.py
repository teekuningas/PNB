#!/usr/bin/env python3
"""Tabulate a screen matrix's audit: every shot at every screen, its smallest text and its smallest target.

    python3 tools/visual/matrix_audit.py OUTDIR

OUTDIR is what tools/visual/matrix.sh wrote: one folder per screen, each with an audit.tsv of (shot, texts drawn,
smallest text in virtual units and in reference pixels, targets drawn, smallest target side in virtual units and in
reference pixels, touch or mouse, how many texts were cut short, and the first of them). Nothing on a screen may be smaller than the caption floor, 11 sp: a text size
is the font's full height, 1.107 em for Liberation Serif, so 12.2 here. A finger's target is 44 reference px, a mouse's
24. Values under their floor are marked '!', and each table ends with how many pictures fall under it.

Each folder's geometry.tsv says where every text and control of a shot was drawn, so the audit also lists what sizes
cannot show: a text that runs off the picture or under what the device covers, a text over another text, a text that
spills out of the control it stands on, and a control over another control or off the picture.
"""

import argparse
import csv
from pathlib import Path


CAPTION_FLOOR = 11.0 * 1.107
TARGET_FLOOR = {"touch": 44.0, "mouse": 24.0}


def table(rows, screens, column, floor_of, title):
    width = max([len(s) for s in screens] + [8])
    print(f"{title} (reference px; '!' under its floor)")
    print("shot".ljust(32) + "".join(s.rjust(width + 2) for s in screens))
    under = 0
    total = 0
    for shot, row in rows.items():
        cells = []
        for screen in screens:
            cell = row.get(screen, {})
            drawn, value = cell.get(column, (0, 0.0))
            if drawn == 0:
                cells.append("-".rjust(width + 2))
                continue
            floor = floor_of(cell)
            total += 1
            under += value < floor
            cells.append(f"{value:.1f}{'!' if value < floor else ' '}".rjust(width + 2))
        print(shot.ljust(32) + "".join(cells))
    print(f"{under} of {total} pictures under their floor\n")
    return under


SLACK = 1.0  # units a box may stray before it counts, for antialiasing and rounding
CROSS = 2.0  # how far two boxes must overlap each way before they are over each other


def box(x, y, w, h):
    return (x, y, x + w, y + h)


def meet(a, b):
    return (max(a[0], b[0]), max(a[1], b[1]), min(a[2], b[2]), min(a[3], b[3]))


def crosses(a, b, by=CROSS):
    m = meet(a, b)
    return m[2] - m[0] > by and m[3] - m[1] > by


def inside(a, b, slack=SLACK):
    return a[0] >= b[0] - slack and a[1] >= b[1] - slack and a[2] <= b[2] + slack and a[3] <= b[3] + slack


def read_geometry(path):
    """{shot: {"frame": box, "safe": box, "texts": [(visible box, words)], "controls": [(box, label)]}}"""
    shots = {}
    with path.open(encoding="utf-8", errors="replace") as f:
        for line in f:
            fields = line.rstrip("\n").split("\t")
            if len(fields) < 11:
                continue
            shot, kind = fields[0], fields[1]
            x, y, w, h = (float(v) for v in fields[2:6])
            pic = shots.setdefault(shot, {"frame": None, "safe": None, "texts": [], "controls": []})
            if kind in ("frame", "safe"):
                pic[kind] = box(x, y, w, h)
            elif kind == "text":
                b = box(x, y, w, h)
                if fields[6] != "":
                    clip = box(*(float(v) for v in fields[6:10]))
                    b = meet(b, clip)
                    if b[2] - b[0] <= 0.5 or b[3] - b[1] <= 0.5:
                        continue  # scrolled wholly out of its pane
                pic["texts"].append((b, fields[10]))
            elif kind == "control":
                pic["controls"].append((box(x, y, w, h), fields[10]))
    return shots


def geometry_faults(pic):
    """Every fault in one picture, as (kind, what) pairs."""
    faults = []
    frame, safe = pic["frame"], pic["safe"]
    texts, controls = pic["texts"], pic["controls"]
    for b, words in texts:
        if frame and not inside(b, frame):
            faults.append(("text off the picture", words))
        elif safe and not inside(b, safe):
            faults.append(("text under the device", words))
    for i, (a, wa) in enumerate(texts):
        for b, wb in texts[i + 1:]:
            if not crosses(a, b):
                continue
            # The same words drawn again a hair away are a shadow or an emboss, not a collision.
            if wa == wb and all(abs(p - q) < 4.0 for p, q in zip(a, b)):
                continue
            faults.append(("text over text", f"{wa!r} / {wb!r}"))
    for b, words in texts:
        for c, label in controls:
            if crosses(b, c) and not inside(b, c) and not inside(c, b):
                faults.append(("text out of its control", f"{words!r} on {label or 'a control'!r}"))
    for i, (a, la) in enumerate(controls):
        if frame and not inside(a, frame):
            faults.append(("control off the picture", la))
        elif safe and not inside(a, safe):
            faults.append(("control under the device", la))
        for b, lb in controls[i + 1:]:
            if crosses(a, b, 0.5) and not inside(a, b) and not inside(b, a):
                faults.append(("control over control", f"{la!r} / {lb!r}"))
    return faults


def geometry(outdir, screens, most):
    seen = {}
    pictures = 0
    for screen in screens:
        path = outdir / screen / "geometry.tsv"
        if not path.exists():
            continue
        for shot, pic in read_geometry(path).items():
            pictures += 1
            for kind, what in geometry_faults(pic):
                seen.setdefault(kind, {}).setdefault(what, []).append(f"{shot}@{screen}")
    print(f"Geometry of {pictures} pictures (texts off the picture or over each other, controls over each other)")
    if not seen:
        print("nothing runs off the picture or over anything\n")
        return 0
    faulty = 0
    for kind, whats in sorted(seen.items()):
        print(f"  {kind}: {len(whats)} distinct")
        for what, where in sorted(whats.items(), key=lambda kv: -len(kv[1]))[:most]:
            print(f"    {what}  in {len(where)}: {', '.join(where[:4])}{' ...' if len(where) > 4 else ''}")
        faulty += len(whats)
    print()
    return faulty


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("outdir", type=Path)
    parser.add_argument("--most", type=int, default=12, help="examples listed per kind of geometry fault")
    parser.add_argument("--fail-on-issues", action="store_true", help="exit 1 if any floor or geometry fault is found")
    args = parser.parse_args()

    rows = {}
    screens = []
    for audit in sorted(args.outdir.glob("*/audit.tsv")):
        screen = audit.parent.name
        screens.append(screen)
        with audit.open() as f:
            for fields in csv.reader(f, delimiter="\t"):
                shot = fields[0]
                cell = rows.setdefault(shot, {}).setdefault(screen, {})
                cell["text"] = (int(fields[1]), float(fields[3]))
                cell["target"] = (int(fields[4]), float(fields[6]))
                cell["pointer"] = fields[7]
                cell["cut"] = (int(fields[8]), fields[9]) if len(fields) > 9 else (0, "")

    text_under = table(rows, screens, "text", lambda cell: CAPTION_FLOOR, "Smallest text")
    target_under = table(rows, screens, "target", lambda cell: TARGET_FLOOR[cell["pointer"]], "Smallest target")
    print("Texts cut short, though shrunk to their floor")
    for shot, row in rows.items():
        for screen in screens:
            count, first = row.get(screen, {}).get("cut", (0, ""))
            if count:
                print(f"{shot.ljust(32)}{screen.ljust(16)}{count}, the first {first!r}")
    print()
    geo_faults = geometry(args.outdir, screens, args.most)
    if args.fail_on_issues and (text_under > 0 or target_under > 0 or geo_faults > 0):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
