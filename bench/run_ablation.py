#!/usr/bin/env python3
"""Phase 6 ablation harness (docs/PHASE6_SPEC.md §3-§4).

Runs every position with each optimization switched off (`--opt-off`) at 1T and 4T and writes
one JSON document: per run the verdict, nodes and times, and whether the verdict equals the
baseline's. Exit status 1 if any conclusive verdict differs or any `verified=NO` appears.
"""
from __future__ import annotations

import argparse
import json
import re
import statistics
import subprocess
import sys
from pathlib import Path
from typing import Dict, List, Optional

OPTS = ["tca", "mate1", "hysteresis", "portfolio", "hand-dom", "bhand-dom", "staged-inter"]
RE_VERDICT = re.compile(r"^Verdict : (\S+)(?: \(verified=(\w+), plies=(\d+)(?:, shortest=(\w+))?\))?", re.M)
RE_STATS = re.compile(r"nodes=(\d+) tt_hits=(\d+) .*?search_ms=([0-9.]+) verify_ms=([0-9.]+) time=([0-9.]+)ms")


def run_once(binary: str, sfen: str, off: List[str], threads: int, nodes: int, timeout: float) -> Dict:
    cmd = [binary, "--sfen", sfen, "--shortest", "--no-nominal", "--threads", str(threads),
           "--nodes", str(nodes)]
    if off:
        cmd += ["--opt-off", ",".join(off)]
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        return {"verdict": "TIMEOUT", "conclusive": False}
    v = RE_VERDICT.search(p.stdout)
    st = RE_STATS.search(p.stdout)
    if not v:
        return {"verdict": "NO_VERDICT_LINE", "conclusive": False, "rc": p.returncode}
    verdict = v.group(1)
    rec: Dict = {
        "verdict": verdict,
        "verified": v.group(2),
        "plies": int(v.group(3)) if v.group(3) else None,
        "shortest": v.group(4),
        # UNKNOWN means a budget ran out: not comparable.
        "conclusive": verdict in ("MATE", "NO_MATE") and (verdict == "NO_MATE" or v.group(4) == "YES"),
    }
    if st:
        rec.update(nodes=int(st.group(1)), tt_hits=int(st.group(2)), search_ms=float(st.group(3)),
                   time_ms=float(st.group(5)))
    return rec


def key(r: Dict):
    return (r["verdict"], r.get("plies"), r.get("shortest"))


def degraded_shortest(r: Dict, base: Dict) -> bool:
    """A shortest search cut short by its budget gives a longer verified mate with shortest=NO: an honest
    upper bound (plies >= the proven shortest), not a changed verdict (docs/PHASE6_SPEC.md §3)."""
    return (base.get("verdict") == "MATE" and base.get("shortest") == "YES" and r.get("verdict") == "MATE"
            and r.get("shortest") == "NO" and r.get("verified") == "YES"
            and int(r.get("plies") or 0) >= int(base.get("plies") or 0))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--bin", default="./kagero_tsume")
    ap.add_argument("--positions", default=str(Path(__file__).with_name("ablation_positions.txt")))
    ap.add_argument("--threads", default="1,4")
    ap.add_argument("--repeat", type=int, default=1, help="repeats per run; time is the median")
    ap.add_argument("--nodes", type=int, default=2_000_000)
    ap.add_argument("--timeout", type=float, default=120.0)
    ap.add_argument("--out", help="write JSON here instead of stdout")
    args = ap.parse_args()

    sfens = [l.strip() for l in Path(args.positions).read_text().splitlines()
             if l.strip() and not l.startswith("#")]
    threads = [int(t) for t in args.threads.split(",")]
    configs = [("baseline", [])] + [(o, [o]) for o in OPTS] + [("all", OPTS)]

    runs: List[Dict] = []
    mismatches: List[str] = []
    unverified = 0
    for sfen in sfens:
        for th in threads:
            base: Optional[Dict] = None
            for name, off in configs:
                samples = [run_once(args.bin, sfen, off, th, args.nodes, args.timeout) for _ in range(args.repeat)]
                r = dict(samples[0])
                if "time_ms" in r:
                    r["time_ms"] = statistics.median(s.get("time_ms", 0.0) for s in samples)
                r.update(sfen=sfen, threads=th, config=name)
                if name == "baseline":
                    base = r
                elif (base is not None and base["conclusive"] and r["conclusive"] and key(r) != key(base)
                      and not degraded_shortest(r, base)):
                    mismatches.append(f"{name} {th}T {sfen}: {key(r)} != {key(base)}")
                if r.get("verified") == "NO":
                    unverified += 1
                runs.append(r)

    summary: Dict[str, Dict] = {}
    for th in threads:
        for name, _ in configs:
            sel = [r for r in runs if r["threads"] == th and r["config"] == name and "nodes" in r and r["conclusive"]]
            base_nodes = {r["sfen"]: r["nodes"] for r in runs
                          if r["threads"] == th and r["config"] == "baseline" and "nodes" in r}
            ratios = [r["nodes"] / base_nodes[r["sfen"]] for r in sel if base_nodes.get(r["sfen"])]
            summary[f"{name}@{th}T"] = {
                "runs": len(sel),
                "nodes_total": sum(r["nodes"] for r in sel),
                "time_ms_total": round(sum(r["time_ms"] for r in sel), 2),
                "nodes_ratio_geomean": round(statistics.geometric_mean(ratios), 4) if ratios else None,
            }
    doc = {"format": "kagero.ablation.v1", "positions": len(sfens), "mismatches": mismatches,
           "verified_no": unverified, "summary": summary, "runs": runs}
    text = json.dumps(doc, indent=1)
    if args.out:
        Path(args.out).write_text(text + "\n")
    else:
        print(text)
    print(f"ablation: {len(runs)} runs, {len(mismatches)} verdict mismatches, verified=NO {unverified}",
          file=sys.stderr)
    return 1 if mismatches or unverified else 0


if __name__ == "__main__":
    raise SystemExit(main())
