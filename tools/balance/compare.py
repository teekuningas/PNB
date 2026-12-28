#!/usr/bin/env python3
"""Compare two PNB balance reports written by `obj/balance_report --out FILE`."""

import math
import os
import sys


def load_report(path):
    meta = {}
    metrics = []
    metric_map = {}
    with open(path, "r", encoding="utf-8") as f:
        for raw in f:
            line = raw.rstrip("\n")
            if not line or line.startswith("#"):
                continue
            parts = line.split("\t")
            kind = parts[0]
            if kind == "meta" and len(parts) >= 3:
                meta[parts[1]] = parts[2]
            elif kind == "metric" and len(parts) >= 4:
                key = parts[1]
                val = float(parts[2])
                sem = float(parts[3])
                ref = parts[4] if len(parts) >= 5 else ""
                metrics.append(key)
                metric_map[key] = (val, sem, ref)
    return meta, metrics, metric_map


def fmt_delta(a, b, sem_a, sem_b):
    diff = b - a
    sign = "+" if diff >= 0 else ""
    rel = f" ({sign}{100.0 * diff / a:.1f}%)" if abs(a) > 1e-9 else ""
    sig = ""
    comb_sem = math.hypot(sem_a, sem_b)
    if comb_sem > 1e-9:
        z = abs(diff) / comb_sem
        if z >= 3.0:
            sig = " ***"
        elif z >= 2.0:
            sig = " *"
        else:
            sig = " (within noise)"
    return f"{sign}{diff:.2f}{rel}{sig}"


def main():
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} BASELINE.tsv CANDIDATE.tsv", file=sys.stderr)
        return 2

    path_a, path_b = sys.argv[1], sys.argv[2]
    meta_a, order_a, map_a = load_report(path_a)
    meta_b, order_b, map_b = load_report(path_b)

    name_a = os.path.basename(path_a)
    name_b = os.path.basename(path_b)

    print(f"\nBalance comparison: {name_a} -> {name_b}")
    print(
        f"  A: {meta_a.get('matches', '?')} matches, seed {meta_a.get('seed', '?')}, "
        f"innings {meta_a.get('innings', '?')}, teams {meta_a.get('teams', '?')}, "
        f"spd {meta_a.get('speed', '?')}, pow {meta_a.get('power', '?')}"
    )
    print(
        f"  B: {meta_b.get('matches', '?')} matches, seed {meta_b.get('seed', '?')}, "
        f"innings {meta_b.get('innings', '?')}, teams {meta_b.get('teams', '?')}, "
        f"spd {meta_b.get('speed', '?')}, pow {meta_b.get('power', '?')}\n"
    )

    print(f"  {'metric':<28} {'A':>10} {'B':>10}   {'delta':<26} reference")
    print("  " + "-" * 92)

    keys = list(order_a)
    for k in order_b:
        if k not in map_a:
            keys.append(k)

    for k in keys:
        va, sa, ref_a = map_a.get(k, (float("nan"), 0.0, ""))
        vb, sb, ref_b = map_b.get(k, (float("nan"), 0.0, ""))
        ref = ref_b or ref_a
        if math.isnan(va) or math.isnan(vb):
            sa_str = f"{va:10.2f}" if not math.isnan(va) else f"{'—':>10}"
            sb_str = f"{vb:10.2f}" if not math.isnan(vb) else f"{'—':>10}"
            print(f"  {k:<28} {sa_str} {sb_str}   {'(only in one)':<26} {ref}")
            continue
        delta = fmt_delta(va, vb, sa, sb)
        print(f"  {k:<28} {va:10.2f} {vb:10.2f}   {delta:<26} {ref}")
    print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
