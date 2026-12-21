#!/usr/bin/env python3
"""Tabulate a screen matrix's text audit: every shot at every screen, its smallest text in reference pixels.

    python3 tools/visual/matrix_audit.py OUTDIR [--floor 15.5]

OUTDIR is what tools/visual/matrix.sh wrote: one folder per screen, each with an audit.tsv of
(shot, texts drawn, smallest size in virtual units, smallest size in reference pixels). A size is the font's full
height, about 1.1 em for Liberation Serif, so a 14 px body text in platform terms is 15.5 here. Sizes under the
floor are marked with '!'. The last line counts the pictures with any text under it.
"""

import argparse
import csv
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("outdir", type=Path)
    parser.add_argument("--floor", type=float, default=15.5)
    args = parser.parse_args()

    table = {}
    screens = []
    for audit in sorted(args.outdir.glob("*/audit.tsv")):
        screen = audit.parent.name
        screens.append(screen)
        with audit.open() as f:
            for shot, drawn, _units, reference in csv.reader(f, delimiter="\t"):
                table.setdefault(shot, {})[screen] = (int(drawn), float(reference))

    width = max(len(s) for s in screens) if screens else 8
    print("shot".ljust(32) + "".join(s.rjust(width + 2) for s in screens))
    under = 0
    total = 0
    for shot, row in table.items():
        cells = []
        for screen in screens:
            drawn, reference = row.get(screen, (0, 0.0))
            if drawn == 0:
                cells.append("-".rjust(width + 2))
                continue
            total += 1
            mark = "!" if reference < args.floor else " "
            under += reference < args.floor
            cells.append(f"{reference:.1f}{mark}".rjust(width + 2))
        print(shot.ljust(32) + "".join(cells))
    print(f"\n{under} of {total} pictures draw text under {args.floor} reference px")


if __name__ == "__main__":
    main()
