#!/usr/bin/env python3
import argparse
import json
import os
import re
import subprocess
import sys
import time

BIN = "/tmp/kagero-bench/kagero_tsume"
MANIFEST = "/tmp/kagero-bench/rt_bench_manifest.json"

RE_VERDICT_MATE = re.compile(r"Verdict\s*:\s*MATE\s*\(verified=(YES|NO),\s*plies=(\d+)(?:,\s*shortest=(?:YES|NO))?\)")
RE_VERDICT_OTHER = re.compile(r"Verdict\s*:\s*(NO_MATE|UNKNOWN)")
RE_PV_USI = re.compile(r"PV \(USI\):\s*(.*)")
RE_STATS = re.compile(
    r"nodes=(\d+)\s+tt_hits=(\d+)\s+mate1_hits=(\d+)\s+mudaai_skips=(\d+)\s+tca_bumps=(\d+)\s+loop_cuts=(\d+)\s+time=([0-9.]+)ms"
)
RE_MAC_RSS = re.compile(r"^\s*(\d+)\s+maximum resident set size", re.MULTILINE)


def run_one(sfen: str, timeout_s: float, shortest: bool, max_nodes: int) -> dict:
    cmd = ["/usr/bin/time", "-l", BIN, "--sfen", sfen, "--nodes", str(max_nodes)]
    if shortest:
        cmd.append("--shortest")
    t0 = time.perf_counter()
    try:
        p = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            timeout=timeout_s,
        )
        wall_ms = (time.perf_counter() - t0) * 1000.0
        out = p.stdout
        err = p.stderr
        rc = p.returncode
        timed_out = False
    except subprocess.TimeoutExpired as e:
        wall_ms = (time.perf_counter() - t0) * 1000.0
        out = (e.stdout or b"").decode("utf-8", errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        err = (e.stderr or b"").decode("utf-8", errors="replace") if isinstance(e.stderr, bytes) else (e.stderr or "")
        rc = -9
        timed_out = True

    res = {
        "verdict": "TIMEOUT" if timed_out else "ERROR",
        "verified": None,
        "plies": None,
        "pv_usi": None,
        "nodes": None,
        "tt_hits": None,
        "mate1_hits": None,
        "mudaai_skips": None,
        "tca_bumps": None,
        "loop_cuts": None,
        "solver_ms": None,
        "wall_ms": round(wall_ms, 2),
        "nps": None,
        "peak_rss_kb": None,
        "rc": rc,
    }

    m_rss = RE_MAC_RSS.search(err)
    if m_rss:
        # macOS getrusage ru_maxrss is in bytes
        res["peak_rss_kb"] = int(m_rss.group(1)) // 1024

    if timed_out:
        return res

    m_mate = RE_VERDICT_MATE.search(out)
    if m_mate:
        res["verdict"] = "MATE"
        res["verified"] = (m_mate.group(1) == "YES")
        res["plies"] = int(m_mate.group(2))
    else:
        m_oth = RE_VERDICT_OTHER.search(out)
        if m_oth:
            res["verdict"] = m_oth.group(1)

    m_pv = RE_PV_USI.search(out)
    if m_pv:
        res["pv_usi"] = m_pv.group(1).strip()

    m_st = RE_STATS.search(out)
    if m_st:
        res["nodes"] = int(m_st.group(1))
        res["tt_hits"] = int(m_st.group(2))
        res["mate1_hits"] = int(m_st.group(3))
        res["mudaai_skips"] = int(m_st.group(4))
        res["tca_bumps"] = int(m_st.group(5))
        res["loop_cuts"] = int(m_st.group(6))
        res["solver_ms"] = float(m_st.group(7))
        if res["solver_ms"] > 0:
            res["nps"] = int(res["nodes"] / (res["solver_ms"] / 1000.0))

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
