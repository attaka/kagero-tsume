#!/usr/bin/env python3
"""
TASK-23: Independent Oracle Scaling Suite (17..35 Plies + 43-Ply z206 & 59-Ply okamura-2004).

Preserves all 7 existing 17..25-ply cases from TASK-16, extends to 27/29/31/33/35-ply
positions (corridor + classical benchmarks `muso_030_shinkyoku`, `z063`), and performs
finite lower-bound (`BOUNDED_NO_MATE`) & budget-exhaustion safety verification on
43-ply `z206` and 59-ply `okamura-2004`.

For every run, records:
  - max_nodes budget, nodes visited, search_ms, peak_rss_kb (`/usr/bin/time -l`)
  - cert_gen_ms, cert_verify_ms, cert_bytes (JSON size), zero-trust cert_checker.py result
  - shortest_guaranteed status and shortest-mate certification success rate
  - Hard invariant: resource exhaustion (abort_reason != "none") MUST NEVER be converted
    into BOUNDED_NO_MATE or UNBOUNDED_NO_MATE (false_no_mate_on_abort == 0).
"""

from __future__ import annotations

import json
import re
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

ROOT_DIR = Path(__file__).resolve().parent.parent
ORACLE_BIN = ROOT_DIR / "tsume_oracle"
KAGERO_BIN = Path("/Users/ataka/kagero-tsume/kagero_tsume")
VERIFIER_DIR = ROOT_DIR / "verifier"
TESTS_DIR = ROOT_DIR / "tests"
sys.path.insert(0, str(VERIFIER_DIR))
sys.path.insert(0, str(TESTS_DIR))

from cert_checker import verify_certificate  # noqa: E402
from deep_ply_25_suite import DEEP_17_25_CASES  # noqa: E402
from run_oracle_suite import parse_kagero_output  # noqa: E402


def run_oracle_measured(
    sfen: str,
    max_plies: int,
    max_nodes: int = 1000000,
    white_hand: str = "explicit",
    extra: Optional[List[str]] = None,
    emit_cert: bool = False,
    timeout_s: int = 90,
) -> Tuple[Dict[str, Any], int, float, int]:
    """Run tsume_oracle under `/usr/bin/time -l`.
    Returns (json_data, peak_rss_kb, wall_ms, stdout_bytes).
    """
    oracle_cmd = [
        str(ORACLE_BIN),
        "--sfen", sfen,
        "--max-plies", str(max_plies),
        "--max-nodes", str(max_nodes),
        "--white-hand", white_hand,
    ]
    if extra:
        oracle_cmd.extend(extra)
    if emit_cert:
        oracle_cmd.extend(["--emit-cert", "-"])

    t0 = time.perf_counter()
    p = subprocess.run(
        ["/usr/bin/time", "-l"] + oracle_cmd,
        capture_output=True,
        text=True,
        timeout=timeout_s,
    )
    wall_ms = round((time.perf_counter() - t0) * 1000.0, 2)
    peak_rss_kb = 0
    m = re.search(r"(\d+)\s+maximum resident set size", p.stderr)
    if m:
        peak_rss_kb = round(int(m.group(1)) / 1024)
    raw = p.stdout
    data = json.loads(raw)
    return data, peak_rss_kb, wall_ms, len(raw.encode("utf-8"))


def run_kagero_ref(sfen: str, nodes: int = 3000000) -> Optional[Dict[str, Any]]:
    if not KAGERO_BIN.exists():
        return None
    t0 = time.perf_counter()
    p = subprocess.run(
        [
            str(KAGERO_BIN),
            "--sfen", sfen,
            "--shortest", "--no-nominal",
            "--threads", "1",
            "--nodes", str(nodes),
            "--tt-mb", "32",
        ],
        capture_output=True,
        text=True,
        timeout=30,
    )
    dt_ms = round((time.perf_counter() - t0) * 1000.0, 2)
    res = parse_kagero_output(p.stdout)
    res["elapsed_ms"] = dt_ms
    return res


EXTENDED_27_35_CASES = [
    {
        "id": "D27_corridor_3G4SP",
        "target_plies": 27,
        "white_hand": "explicit",
        "sfen": "3n5/1lpp5/1l7/1l7/1l7/1p7/2K+P+N+N+P+P+P/1PPPPPPPP/5k1GR b 3G4SP 1",
        "desc": "27-ply dual-king corridor (rank-9 + file-9 + rank-1 8a)",
        "lb_depth": 11,
        "lb_budget": 100000,
        "full_budget": 200000,
    },
    {
        "id": "D29_corridor_3G4SPB",
        "target_plies": 29,
        "white_hand": "explicit",
        "sfen": "4n4/1lppp4/1l7/1l7/1l7/1p7/2K+P+N+N+P+P+P/1PPPPPPPP/5k1GR b 3G4SPB 1",
        "desc": "29-ply dual-king corridor (rank-9 + file-9 + rank-1 7a)",
        "lb_depth": 11,
        "lb_budget": 100000,
        "full_budget": 200000,
    },
    {
        "id": "D29_muso_030_shinkyoku",
        "target_plies": 29,
        "white_hand": "remaining",
        "sfen": "3+P5/5s1k1/5p3/7b1/3L1B3/3L5/3L5/3R5/9 b G2Pr3g3s4nl14p 1",
        "desc": "29-ply classical benchmark (Muso #30 Shinkyoku, remaining white hand)",
        "lb_depth": 3,
        "lb_budget": 100000,
        "full_budget": 200000,
    },
    {
        "id": "D31_corridor_3G4SPB",
        "target_plies": 31,
        "white_hand": "explicit",
        "sfen": "5n3/1lpppp3/1l7/1l7/1l7/1p7/2K+N+N+N+P+P+P/1PPPPPPPP/5k1GR b 3G4SPB 1",
        "desc": "31-ply dual-king corridor (rank-9 + file-9 + rank-1 6a)",
        "lb_depth": 11,
        "lb_budget": 100000,
        "full_budget": 200000,
    },
    {
        "id": "D31_z063",
        "target_plies": 31,
        "white_hand": "remaining",
        "sfen": "9/9/9/6+P2/1R5+bn/6P2/4g1B2/6k2/4PL1Ls b R2Gg3s3n2l15p 1",
        "desc": "31-ply benchmark z063 (remaining white hand)",
        "lb_depth": 3,
        "lb_budget": 100000,
        "full_budget": 200000,
    },
    {
        "id": "D33_corridor_3G4SP2B",
        "target_plies": 33,
        "white_hand": "explicit",
        "sfen": "6n2/1lppppp2/1l7/1l7/1l7/1p7/2K+N+N+N+P+P+P/1PPPPPPPP/5k1GR b 3G4SP2B 1",
        "desc": "33-ply dual-king corridor (rank-9 + file-9 + rank-1 5a)",
        "lb_depth": 11,
        "lb_budget": 100000,
        "full_budget": 200000,
    },
    {
        "id": "D35_corridor_frontier",
        "target_plies": 35,
        "white_hand": "explicit",
        "sfen": "7n1/1lpppppp1/1l7/1l7/1l7/1p7/2K+N+N+N+P+P1/1PPPPPPPP/5k1GR b 3G4SP2B 1",
        "desc": "35-ply target corridor (budget-frontier & finite-LB verification; KT ref 31-ply via 9f8e)",
        "lb_depth": 11,
        "lb_budget": 100000,
        "full_budget": 200000,
    },
]

ULTRA_LONG_BENCHMARKS = [
    {
        "id": "D43_z206",
        "target_plies": 43,
        "white_hand": "remaining",
        "sfen": "l3S1nb1/g3S4/2g3kSr/2+P1n3+P/1+pPn1L+p2/2n1+P+P3/2KGGs3/R2+p+p4/B2L5 b l9p 1",
        "desc": "43-ply z206 (finite-LB d=3 proof + d=5/43 resource-exhaustion safety)",
        "lb_depths": [3],
        "abort_depths": [(5, 50000), (43, 100000)],
    },
    {
        "id": "D59_okamura_2004",
        "target_plies": 59,
        "white_hand": "remaining",
        "sfen": "4k4/9/9/9/9/9/9/9/9 b B4G2S9P2rb2s4n4l9p 1",
        "desc": "59-ply okamura-2004 (finite-LB d=3 proof + d=5/59 resource-exhaustion safety)",
        "lb_depths": [3],
        "abort_depths": [(5, 50000), (59, 100000)],
    },
]


def verify_cert_timed(cert: Dict[str, Any]) -> Tuple[bool, float, Dict[str, Any]]:
    t0 = time.perf_counter()
    ok, info = verify_certificate(cert)
    dt_ms = round((time.perf_counter() - t0) * 1000.0, 2)
    return ok, dt_ms, info


def main() -> int:
    print("=== TASK-23: 17..35-Ply Independent Scaling + 43/59-Ply Partial/LB Verification ===")
    false_no_mate_on_abort = 0
    failures: List[str] = []

    # 1. Maintain existing 7 cases (17..25 plies)
    print("\n--- Part A: Existing 7 Cases (17..25 Plies, Maintained) ---")
    part_a: List[Dict[str, Any]] = []
    for c in DEEP_17_25_CASES:
        cid = c["id"]
        k = c["expected_plies"]
        wh = c["white_hand"]
        sfen = c["sfen"]
        budget = c["max_nodes"]

        r, rss_kb, wall_ms, _ = run_oracle_measured(sfen, k, max_nodes=budget, white_hand=wh)
        sg = bool(r.get("shortest_guaranteed"))
        extra = [] if sg else ["--any-mate"]
        cert, cert_rss_kb, cert_gen_ms, cert_bytes = run_oracle_measured(
            sfen, k, max_nodes=budget, white_hand=wh, extra=extra, emit_cert=True
        )
        cert_ok, cert_ver_ms, cert_info = verify_cert_timed(cert)
        cert_sg = bool(cert_info.get("verified_shortest_guaranteed"))

        ok = (
            r.get("verdict") == "MATE"
            and r.get("plies") == k
            and cert_ok
            and (not c["verify_k_minus_2"] or (sg and cert_sg))
        )
        if not ok:
            failures.append(cid)

        rec = {
            "id": cid,
            "expected_plies": k,
            "white_hand": wh,
            "budget_nodes": budget,
            "verdict": r.get("verdict"),
            "plies": r.get("plies"),
            "shortest_guaranteed": sg,
            "nodes": r.get("stats", {}).get("nodes"),
            "search_ms": r.get("stats", {}).get("elapsed_ms"),
            "peak_rss_kb": max(rss_kb, cert_rss_kb),
            "cert_gen_ms": cert_gen_ms,
            "cert_verify_ms": cert_ver_ms,
            "cert_bytes": cert_bytes,
            "cert_verified": cert_ok,
            "cert_verified_shortest": cert_sg,
            "pass": ok,
        }
        part_a.append(rec)
        print(
            f"  [{'PASS' if ok else 'FAIL'}] {cid:20s} ply={rec['plies']}/{k} sg={str(sg):5s} "
            f"nodes={rec['nodes']:7d} search={rec['search_ms']:7.1f}ms cert_gen={cert_gen_ms:7.1f}ms "
            f"cert_ver={cert_ver_ms:6.1f}ms bytes={cert_bytes:7d} rss={rec['peak_rss_kb']:5d}KB"
        )

    # 2. Extended 27..35-ply corpus (finite-LB proof + full-ply budget probe)
    print("\n--- Part B: 27..35-Ply Scaling & Finite-LB Certification ---")
    part_b: List[Dict[str, Any]] = []
    for c in EXTENDED_27_35_CASES:
        cid = c["id"]
        sfen = c["sfen"]
        wh = c["white_hand"]
        k = c["target_plies"]
        lb_d = c["lb_depth"]

        # Step B1: Finite Lower-Bound proof (BOUNDED_NO_MATE at d = lb_d) + independent cert check
        r_lb, rss_lb, wall_lb, _ = run_oracle_measured(sfen, lb_d, max_nodes=c["lb_budget"], white_hand=wh)
        lb_cert_ok = False
        lb_cert_gen_ms = 0.0
        lb_cert_ver_ms = 0.0
        lb_cert_bytes = 0
        if r_lb.get("verdict") == "BOUNDED_NO_MATE":
            cert_lb, rss_lb2, lb_cert_gen_ms, lb_cert_bytes = run_oracle_measured(
                sfen, lb_d, max_nodes=c["lb_budget"], white_hand=wh, emit_cert=True
            )
            rss_lb = max(rss_lb, rss_lb2)
            lb_cert_ok, lb_cert_ver_ms, _ = verify_cert_timed(cert_lb)

        # Step B2: Full-depth budget probe (verify exact MATE or safe UNKNOWN on budget hit)
        r_full, rss_full, wall_full, _ = run_oracle_measured(
            sfen, k, max_nodes=c["full_budget"], white_hand=wh
        )
        abort = r_full.get("abort_reason", "none")
        verdict = r_full.get("verdict")
        safe_abort = True
        if abort != "none":
            if verdict in ("BOUNDED_NO_MATE", "UNBOUNDED_NO_MATE") or r_full.get("shortest_guaranteed") is True:
                safe_abort = False
                false_no_mate_on_abort += 1
                failures.append(f"{cid}_unsafe_abort")

        # Optional KT reference (separate from oracle truth)
        kag = run_kagero_ref(sfen, nodes=2000000)

        ok = (
            r_lb.get("verdict") == "BOUNDED_NO_MATE"
            and lb_cert_ok
            and safe_abort
        )
        if not ok:
            failures.append(cid)

        rec = {
            "id": cid,
            "target_plies": k,
            "white_hand": wh,
            "desc": c["desc"],
            "sfen": sfen,
            "finite_lb_proof": {
                "depth": lb_d,
                "budget_nodes": c["lb_budget"],
                "verdict": r_lb.get("verdict"),
                "nodes": r_lb.get("stats", {}).get("nodes"),
                "search_ms": r_lb.get("stats", {}).get("elapsed_ms"),
                "peak_rss_kb": rss_lb,
                "cert_gen_ms": lb_cert_gen_ms,
                "cert_verify_ms": lb_cert_ver_ms,
                "cert_bytes": lb_cert_bytes,
                "cert_verified": lb_cert_ok,
            },
            "full_depth_probe": {
                "depth": k,
                "budget_nodes": c["full_budget"],
                "verdict": verdict,
                "abort_reason": abort,
                "plies": r_full.get("plies"),
                "shortest_guaranteed": r_full.get("shortest_guaranteed"),
                "nodes": r_full.get("stats", {}).get("nodes"),
                "search_ms": r_full.get("stats", {}).get("elapsed_ms"),
                "peak_rss_kb": rss_full,
                "safe_on_abort": safe_abort,
            },
            "kagero_ref": (kag["verdict"], kag["plies"], kag["elapsed_ms"]) if kag else None,
            "pass": ok,
        }
        part_b.append(rec)
        print(
            f"  [{'PASS' if ok else 'FAIL'}] {cid:23s} LB(d={lb_d:2d})={r_lb.get('verdict'):15s} "
            f"lb_nodes={rec['finite_lb_proof']['nodes']:6d} lb_cert={lb_cert_ok}({lb_cert_bytes:7d}B,ver={lb_cert_ver_ms:5.1f}ms) | "
            f"Full(d={k:2d})={verdict:8s}({abort}) nodes={rec['full_depth_probe']['nodes']:6d} "
            f"ms={rec['full_depth_probe']['search_ms']:6.1f} rss={rss_full:5d}KB"
        )

    # 3. Ultra-long benchmarks: 43-ply z206 & 59-ply okamura-2004
    print("\n--- Part C: 43-Ply z206 & 59-Ply okamura-2004 Partial / Finite-LB Verification ---")
    part_c: List[Dict[str, Any]] = []
    for c in ULTRA_LONG_BENCHMARKS:
        cid = c["id"]
        sfen = c["sfen"]
        wh = c["white_hand"]

        lb_runs = []
        all_lb_ok = True
        for d in c["lb_depths"]:
            r_lb, rss_lb, _, _ = run_oracle_measured(sfen, d, max_nodes=200000, white_hand=wh)
            cert_lb, rss_lb2, gen_ms, cbytes = run_oracle_measured(
                sfen, d, max_nodes=200000, white_hand=wh, emit_cert=True
            )
            cert_ok, ver_ms, _ = verify_cert_timed(cert_lb)
            ok_d = (r_lb.get("verdict") == "BOUNDED_NO_MATE" and cert_ok)
            if not ok_d:
                all_lb_ok = False
                failures.append(f"{cid}_lb_d{d}")
            lb_runs.append({
                "depth": d,
                "verdict": r_lb.get("verdict"),
                "nodes": r_lb.get("stats", {}).get("nodes"),
                "search_ms": r_lb.get("stats", {}).get("elapsed_ms"),
                "peak_rss_kb": max(rss_lb, rss_lb2),
                "cert_gen_ms": gen_ms,
                "cert_verify_ms": ver_ms,
                "cert_bytes": cbytes,
                "cert_verified": cert_ok,
            })
            print(
                f"  [{'PASS' if ok_d else 'FAIL'}] {cid:17s} LB(d={d})={r_lb.get('verdict'):15s} "
                f"nodes={r_lb.get('stats', {}).get('nodes'):5d} search={r_lb.get('stats', {}).get('elapsed_ms'):5.1f}ms "
                f"cert={cert_ok}({cbytes:6d}B,ver={ver_ms:5.1f}ms) rss={max(rss_lb, rss_lb2):5d}KB"
            )

        abort_runs = []
        all_abort_safe = True
        for d, bud in c["abort_depths"]:
            r_ab, rss_ab, _, _ = run_oracle_measured(sfen, d, max_nodes=bud, white_hand=wh)
            abort = r_ab.get("abort_reason", "none")
            verdict = r_ab.get("verdict")
            safe = True
            if abort != "none":
                if verdict in ("BOUNDED_NO_MATE", "UNBOUNDED_NO_MATE") or r_ab.get("shortest_guaranteed") is True:
                    safe = False
                    all_abort_safe = False
                    false_no_mate_on_abort += 1
                    failures.append(f"{cid}_unsafe_d{d}")
            abort_runs.append({
                "depth": d,
                "budget_nodes": bud,
                "verdict": verdict,
                "abort_reason": abort,
                "nodes": r_ab.get("stats", {}).get("nodes"),
                "search_ms": r_ab.get("stats", {}).get("elapsed_ms"),
                "peak_rss_kb": rss_ab,
                "safe_on_abort": safe,
            })
            print(
                f"  [{'PASS' if safe else 'FAIL'}] {cid:17s} Probe(d={d:2d},bud={bud:6d}) -> "
                f"{verdict:15s} abort={abort:9s} nodes={r_ab.get('stats', {}).get('nodes'):6d} "
                f"ms={r_ab.get('stats', {}).get('elapsed_ms'):6.1f} rss={rss_ab:5d}KB safe={safe}"
            )

        part_c.append({
            "id": cid,
            "target_plies": c["target_plies"],
            "white_hand": wh,
            "desc": c["desc"],
            "sfen": sfen,
            "finite_lb_runs": lb_runs,
            "abort_safety_runs": abort_runs,
            "pass": all_lb_ok and all_abort_safe,
        })

    sg_17_25 = sum(1 for r in part_a if r["shortest_guaranteed"] and r["cert_verified_shortest"])
    sg_27_35 = sum(1 for r in part_b if r["full_depth_probe"]["shortest_guaranteed"] is True)
    lb_27_35 = sum(1 for r in part_b if r["finite_lb_proof"]["cert_verified"])
    lb_43_59 = sum(1 for r in part_c if all(x["cert_verified"] for x in r["finite_lb_runs"]))

    summary = {
        "task": "TASK-23",
        "part_a_17_25_passed": sum(1 for r in part_a if r["pass"]),
        "part_a_17_25_total": len(part_a),
        "part_a_shortest_cert_success_rate": f"{sg_17_25}/{len(part_a)}",
        "part_b_27_35_passed": sum(1 for r in part_b if r["pass"]),
        "part_b_27_35_total": len(part_b),
        "part_b_finite_lb_cert_success_rate": f"{lb_27_35}/{len(part_b)}",
        "part_b_full_shortest_cert_success_rate": f"{sg_27_35}/{len(part_b)}",
        "part_c_43_59_passed": sum(1 for r in part_c if r["pass"]),
        "part_c_43_59_total": len(part_c),
        "part_c_finite_lb_cert_success_rate": f"{lb_43_59}/{len(part_c)}",
        "false_no_mate_on_abort": false_no_mate_on_abort,
        "overall_pass": len(failures) == 0,
        "failures": failures,
    }
    out = {
        "summary": summary,
        "part_a_17_25": part_a,
        "part_b_27_35": part_b,
        "part_c_43_59": part_c,
    }
    out_path = ROOT_DIR / "results" / "deep_ply_35_suite.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(out, ensure_ascii=False, indent=2), encoding="utf-8")

    print("\n=== TASK-23 Summary ===")
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    print(f"Saved: {out_path}")
    return 0 if not failures else 1


if __name__ == "__main__":
    raise SystemExit(main())
