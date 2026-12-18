#!/usr/bin/env python3
"""Phase 6 sweep harness (docs/PHASE6_SPEC.md §4): vary one axis, keep verdicts fixed.

Axes: `threads` (1,2,4,...), `tt-mb` (table size), or `bin` (compare several binaries, e.g. a
PGO build against a plain build). Writes `kagero.sweep.v1` JSON with the median wall time and the
node count per (position, value). Exit 1 if any verdict differs within a position.
"""
from __future__ import annotations

import argparse
import json
import re
import statistics
import subprocess
import sys
from pathlib import Path

RE_VERDICT = re.compile(r"^Verdict : (\S+)(?: \(verified=(\w+), plies=(\d+)(?:, shortest=(\w+))?\))?", re.M)
RE_STATS = re.compile(r"nodes=(\d+) tt_hits=(\d+) .*?time=([0-9.]+)ms")

DEFAULT_POSITIONS = [
    "9/9/9/9/4k4/9/9/9/2+R3+B2 b RB2G2S2N2L9P 1",
    "9/7k1/9/9/9/5+S3/9/9/9 b 2R2GP 1",
    "3s5/6n2/3g1k3/5b1G1/9/9/9/9/9 b RBP 1",
]


def run(binary, sfen, threads, tt_mb, nodes):
    cmd = [binary, "--sfen", sfen, "--shortest", "--no-nominal", "--threads", str(threads), "--nodes", str(nodes)]
    if tt_mb:
        cmd += ["--tt-mb", str(tt_mb)]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    v, s = RE_VERDICT.search(p.stdout), RE_STATS.search(p.stdout)
    if not v or not s:
        return None
    return {"key": [v.group(1), v.group(3), v.group(4)], "verified": v.group(2),
            "nodes": int(s.group(1)), "tt_hits": int(s.group(2)), "time_ms": float(s.group(3))}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--axis", choices=["threads", "tt-mb", "bin"], required=True)
    ap.add_argument("--values", required=True, help="comma-separated (binary paths for --axis bin)")
    ap.add_argument("--bin", default="./kagero_tsume")
    ap.add_argument("--threads", type=int, default=1)
    ap.add_argument("--tt-mb", type=int, default=0)
    ap.add_argument("--positions", help="file with one SFEN per line (default: three heavy synthetic positions)")
    ap.add_argument("--repeat", type=int, default=5)
    ap.add_argument("--nodes", type=int, default=20_000_000)
    ap.add_argument("--out")
    a = ap.parse_args()
    sfens = ([l.strip() for l in Path(a.positions).read_text().splitlines() if l.strip() and not l.startswith("#")]
             if a.positions else DEFAULT_POSITIONS)
    values = a.values.split(",")
    rows, bad = [], []
    for sfen in sfens:
        keys = {}
        for val in values:
            binary, th, mb = a.bin, a.threads, a.tt_mb
            if a.axis == "threads":
                th = int(val)
            elif a.axis == "tt-mb":
                mb = int(val)
            else:
                binary = val
            runs = [run(binary, sfen, th, mb, a.nodes) for _ in range(a.repeat)]
            if any(r is None for r in runs):
                bad.append(f"{val} {sfen}: no verdict/stats")
                continue
            keys[val] = tuple(runs[0]["key"])
            if any(tuple(r["key"]) != keys[val] or r["verified"] == "NO" for r in runs):
                bad.append(f"{val} {sfen}: unstable verdict or verified=NO")
            rows.append({"sfen": sfen, "value": val, "key": runs[0]["key"],
                         "time_ms_median": round(statistics.median(r["time_ms"] for r in runs), 2),
                         "nodes_median": int(statistics.median(r["nodes"] for r in runs)),
                         "tt_hits_median": int(statistics.median(r["tt_hits"] for r in runs))})
        if len(set(keys.values())) > 1:
            bad.append(f"verdict differs across {a.axis} for {sfen}: {keys}")
    doc = {"format": "kagero.sweep.v1", "axis": a.axis, "values": values, "repeat": a.repeat,
           "problems": bad, "rows": rows}
    text = json.dumps(doc, indent=1)
    if a.out:
        Path(a.out).write_text(text + "\n")
    else:
        print(text)
    print(f"sweep: {len(rows)} rows, {len(bad)} problems", file=sys.stderr)
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
