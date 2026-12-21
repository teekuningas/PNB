#!/usr/bin/env python3
"""Tabulate a screen matrix's audit: every shot at every screen, its smallest text and its smallest target.

    python3 tools/visual/matrix_audit.py OUTDIR

OUTDIR is what tools/visual/matrix.sh wrote: one folder per screen, each with an audit.tsv of (shot, texts drawn,
smallest text in virtual units and in reference pixels, targets drawn, smallest target side in virtual units and in
reference pixels, touch or mouse, how many texts were cut short, and the first of them). Nothing on a screen may be smaller than the caption floor, 11 sp: a text size
is the font's full height, 1.107 em for Liberation Serif, so 12.2 here. A finger's target is 44 reference px, a mouse's
24. Values under their floor are marked '!', and each table ends with how many pictures fall under it.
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


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("outdir", type=Path)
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

    table(rows, screens, "text", lambda cell: CAPTION_FLOOR, "Smallest text")
    table(rows, screens, "target", lambda cell: TARGET_FLOOR[cell["pointer"]], "Smallest target")
    print("Texts cut short, though shrunk to their floor")
    for shot, row in rows.items():
        for screen in screens:
            count, first = row.get(screen, {}).get("cut", (0, ""))
            if count:
                print(f"{shot.ljust(32)}{screen.ljust(16)}{count}, the first {first!r}")


if __name__ == "__main__":
    main()
