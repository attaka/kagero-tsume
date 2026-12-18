#!/usr/bin/env python3
import argparse
import json
import os
import subprocess
import sys
import time

BIN = "/tmp/kagero-bench/kagero_tsume"
MANIFEST = "/tmp/kagero-bench/rt_bench_manifest.json"

def run_one(sfen: str, timeout_s: float, shortest: bool, max_nodes: int) -> dict:
    """Run one position with --json and read the structured result (no stdout regex)."""
    cmd = [BIN, "--sfen", sfen, "--nodes", str(max_nodes), "--json"]
    if shortest:
        cmd.append("--shortest")
    t0 = time.perf_counter()
    res = {
        "verdict": "ERROR", "verified": None, "plies": None, "pv_usi": None,
        "nodes": None, "tt_hits": None, "mate1_hits": None, "mudaai_skips": None,
        "tca_bumps": None, "loop_cuts": None, "solver_ms": None, "wall_ms": None,
        "nps": None, "peak_rss_kb": None, "rc": None,
    }
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout_s)
    except subprocess.TimeoutExpired:
        res["verdict"] = "TIMEOUT"
        res["wall_ms"] = round((time.perf_counter() - t0) * 1000.0, 2)
        res["rc"] = -9
        return res
    res["wall_ms"] = round((time.perf_counter() - t0) * 1000.0, 2)
    res["rc"] = p.returncode
    try:
        d = json.loads(p.stdout)
    except ValueError:
        return res
    if d.get("format") != "kagero.result.v1":
        return res
    res["verdict"] = d["verdict"]
    strict = d["strict"]
    # strict status UB_ONLY/CERTIFIED means the mate was verified (verified=YES); plies is the proven upper bound.
    res["verified"] = strict["status"] in ("UB_ONLY", "CERTIFIED") if d["verdict"] == "MATE" else None
    res["plies"] = strict["plies"] if d["verdict"] == "MATE" else None
    res["pv_usi"] = " ".join(strict["pv_usi"]) if strict["pv_usi"] else None
    st = d["stats"]
    for k_out, k_in in (("nodes", "nodes"), ("tt_hits", "tt_hits"), ("mate1_hits", "mate1_hits"),
                        ("mudaai_skips", "mudaai_skips"), ("tca_bumps", "tca_bumps"),
                        ("loop_cuts", "loop_cuts"), ("solver_ms", "search_ms"),
                        ("nps", "nps"), ("peak_rss_kb", "peak_rss_kb")):
        res[k_out] = st[k_in]
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--subset", choices=["priority", "formal50", "all"], default="priority")
    ap.add_argument("--timeout", type=float, default=15.0)
    ap.add_argument("--nodes", type=int, default=100000000)
    ap.add_argument("--shortest", action="store_true")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    with open(MANIFEST, encoding="utf-8") as f:
        items = json.load(f)

    if args.subset == "priority":
        items = [x for x in items if x["priority"]]
    elif args.subset == "formal50":
        items = [x for x in items if x["in_formal50"]]

    results = []
    for idx, item in enumerate(items, 1):
        pid = item["id"]
        l1 = run_one(item["sfen"], args.timeout, shortest=False, max_nodes=args.nodes)
        l2 = None
        if args.shortest and l1["verdict"] == "MATE":
            l2 = run_one(item["sfen"], args.timeout, shortest=True, max_nodes=args.nodes)
        rec = {
            "id": pid,
            "band": item["band"],
            "nominal": item["nominal"],
            "in_formal50": item["in_formal50"],
            "priority": item["priority"],
            "l1_forced": l1,
            "l2_shortest": l2,
        }
        results.append(rec)
        l2_str = ""
        if l2:
            l2_str = f" | L2={l2['verdict']}(ver={l2['verified']},p={l2['plies']},{l2['wall_ms']}ms)"
        print(
            f"[{idx:02d}/{len(items):02d}] {pid:14s} nom={str(item['nominal']):>2s} "
            f"L1={l1['verdict']:7s} ver={str(l1['verified']):5s} plies={str(l1['plies']):>4s} "
            f"nodes={str(l1['nodes']):>9s} wall={l1['wall_ms']:7.1f}ms rss={str(l1['peak_rss_kb']):>7s}KB"
            f"{l2_str}",
            flush=True,
        )

    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(results, f, ensure_ascii=False, indent=2)
    print(f"Saved {len(results)} records to {args.out}")


if __name__ == "__main__":
    main()
