#!/usr/bin/env python3
"""Analyze a per-hit play log written by `obj/balance_report --play-log FILE.tsv`.

Prints hit-zone outcomes (including front-center bunts), race margins, throw peaks,
and optionally writes a top-down SVG spray diagram (`--svg FILE.svg`) on the official
42 m x 96 m men's pesäpallo field.
"""

import argparse
import csv
import math
import sys
from collections import defaultdict


POST_NAMES = {
    0: "lukkari",
    1: "1-vahti",
    2: "2-vahti",
    3: "3-vahti",
    4: "sieppari",
    5: "3-polttaja",
    6: "2-polttaja",
    7: "3-koppari",
    8: "2-koppari",
}


def classify_zone(row):
    if row["laiton"]:
        return "laiton (foul)"
    if row["koppi"]:
        return "koppi (fly catch)"
    x, z = row["bounce_x"], row["bounce_z"]
    if z > -22.0 and abs(x) < 7.5:
        return "front-center (bunt pocket)"
    if z > -26.0 and x <= -7.5:
        return "front-left (1st line)"
    if z > -26.0 and x >= 7.5:
        return "front-right (sieppari)"
    if z > -55.0:
        return "mid-infield (polttajat)"
    return "deep outfield (kopparit)"


def load_rows(path):
    rows = []
    with open(path, "r", encoding="utf-8") as f:
        reader = csv.DictReader(f, delimiter="\t")
        for r in reader:
            rows.append(
                {
                    "match": int(r["match"]),
                    "period": int(r["period"]),
                    "inning": int(r["inning"]),
                    "outs": int(r["outs"]),
                    "runners": int(r["runners"]),
                    "speed_mps": float(r["speed_mps"]),
                    "heading_deg": float(r["heading_deg"]),
                    "loft_deg": float(r["loft_deg"]),
                    "bounce_x": float(r["bounce_x"]),
                    "bounce_z": float(r["bounce_z"]),
                    "best_post": int(r["best_post"]),
                    "best_meet_s": float(r["best_meet_s"]),
                    "margin_2nd_s": float(r["margin_2nd_s"]),
                    "throw_target": int(r["throw_target"]),
                    "throw_peak_m": float(r["throw_peak_m"]),
                    "koppi": int(r["koppi"]),
                    "laiton": int(r["laiton"]),
                    "outs_gained": int(r["outs_gained"]),
                    "wounds_gained": int(r["wounds_gained"]),
                    "runs_scored": int(r["runs_scored"]),
                }
            )
    return rows


def write_svg(rows, out_path, max_dots=600):
    # Map field x in [-35, 35], z in [-115, 18] to SVG 700 x 1330
    scale = 10.0

    def sx(x):
        return (x + 35.0) * scale

    def sy(z):
        return (z + 115.0) * scale

    lines = [
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 700 1330" width="700" height="1330">',
        '  <rect width="700" height="1330" fill="#b46b4b"/>',
        # Official men's field polygon: kotiraja z=-1.3, 1st/3rd corners at x=±21, z=-33.3, back line z=-97.3
        f'  <polygon points="{sx(-5.0)},{sy(-1.3)} {sx(-21.0)},{sy(-33.3)} {sx(-21.0)},{sy(-97.3)} '
        f'{sx(21.0)},{sy(-97.3)} {sx(21.0)},{sy(-33.3)} {sx(5.0)},{sy(-1.3)}" '
        'fill="#c47855" stroke="#fff" stroke-width="2"/>',
        f'  <circle cx="{sx(0.0)}" cy="{sy(0.0)}" r="4" fill="#fff"/>',
        f'  <circle cx="{sx(-11.7)}" cy="{sy(-18.3)}" r="{3.0 * scale}" fill="none" stroke="#fff" stroke-width="1.5"/>',
        f'  <circle cx="{sx(21.0)}" cy="{sy(-39.8)}" r="{3.0 * scale}" fill="none" stroke="#fff" stroke-width="1.5"/>',
        f'  <circle cx="{sx(-21.0)}" cy="{sy(-39.8)}" r="{3.0 * scale}" fill="none" stroke="#fff" stroke-width="1.5"/>',
    ]

    # Default fielder posts
    posts = [
        (1.15, 0.0),
        (-10.35, -19.75),
        (20.0, -37.45),
        (-20.0, -37.45),
        (6.5, -15.8),
        (-8.0, -35.3),
        (8.5, -42.3),
        (-10.5, -74.3),
        (10.5, -74.3),
    ]
    for px, pz in posts:
        lines.append(f'  <circle cx="{sx(px):.1f}" cy="{sy(pz):.1f}" r="5" fill="#1b3a5c" stroke="#fff" stroke-width="1.5"/>')

    step = max(1, len(rows) // max_dots)
    for r in rows[::step]:
        if r["laiton"]:
            col = "#888"
        elif r["koppi"]:
            col = "#3a86ff"
        elif r["runs_scored"] > 0:
            col = "#2ec4b6"
        elif r["outs_gained"] > 0:
            col = "#e63946"
        else:
            col = "#ffbe0b"
        lines.append(
            f'  <circle cx="{sx(r["bounce_x"]):.1f}" cy="{sy(r["bounce_z"]):.1f}" r="3.2" fill="{col}" fill-opacity="0.75"/>'
        )

    lines.append("</svg>\n")
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))


def main():
    ap = argparse.ArgumentParser(description="Summarize a PNB per-hit play log TSV.")
    ap.add_argument("play_log", help="TSV written by balance_report --play-log")
    ap.add_argument("--svg", help="Optional output path for top-down SVG spray map")
    args = ap.parse_args()

    rows = load_rows(args.play_log)
    if not rows:
        print("No hits found in play log.", file=sys.stderr)
        return 1

    print(f"\nPNB play log summary — {len(rows)} batted balls\n")

    zones = defaultdict(list)
    for r in rows:
        zones[classify_zone(r)].append(r)

    print(f"  {'Zone':<28} {'hits':>6} {'share':>6} {'meet_s':>7} {'2nd_m':>6} {'outs':>6} {'runs':>6} {'run/hit':>8}")
    print("  " + "-" * 81)
    for zname in [
        "front-center (bunt pocket)",
        "front-left (1st line)",
        "front-right (sieppari)",
        "mid-infield (polttajat)",
        "deep outfield (kopparit)",
        "koppi (fly catch)",
        "laiton (foul)",
    ]:
        zs = zones.get(zname, [])
        if not zs:
            continue
        n = len(zs)
        mean_meet = sum(r["best_meet_s"] for r in zs) / n
        mean_margin = sum(r["margin_2nd_s"] for r in zs) / n
        outs = sum(r["outs_gained"] for r in zs)
        runs = sum(r["runs_scored"] for r in zs)
        print(
            f"  {zname:<28} {n:6d} {100.0 * n / len(rows):5.1f}% {mean_meet:7.2f} {mean_margin:6.2f} "
            f"{outs:6d} {runs:6d} {runs / n:8.3f}"
        )

    by_post = defaultdict(int)
    fair = [r for r in rows if not r["laiton"] and not r["koppi"]]
    for r in fair:
        by_post[r["best_post"]] += 1
    if fair:
        print("\n  First responder on fair ground hits:")
        for post in sorted(by_post):
            name = POST_NAMES.get(post, f"post-{post}")
            print(f"    {name:<12} {by_post[post]:5d} ({100.0 * by_post[post] / len(fair):4.1f}%)")

        tight = sum(1 for r in fair if r["margin_2nd_s"] < 0.4)
        gaps = sum(1 for r in fair if r["best_meet_s"] >= 2.0)
        throws = [r["throw_peak_m"] for r in fair if r["throw_peak_m"] > 0.0]
        print(
            f"\n  Fair hits: {len(fair)} | tight 2-fielder races (<0.4s): {100.0 * tight / len(fair):.1f}% | "
            f"clean gaps (>=2.0s meet): {100.0 * gaps / len(fair):.1f}%"
        )
        if throws:
            print(
                f"  Throws on fair hits: {len(throws)} | mean peak {sum(throws) / len(throws):.2f} m | "
                f"max {max(throws):.2f} m | >6m: {100.0 * sum(1 for t in throws if t > 6.0) / len(throws):.1f}%"
            )

    if args.svg:
        write_svg(rows, args.svg)
        print(f"\n  Wrote top-down spray diagram: {args.svg}")
    print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
