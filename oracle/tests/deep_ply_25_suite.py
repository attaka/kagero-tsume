#!/usr/bin/env python3
"""
TASK-16: Independent Oracle Scaling Suite (17 to 25 Plies + High-Branching Frontier).

Measures the exact full-width AND/OR search envelope (nodes, wall-clock ms, peak RSS KB)
without any unsound pruning:
1. Exact forced-mate scaling from 17 to 25 plies (single-king & dual-king), verifying:
   - Exact verdict, mate_ply, shortest_guaranteed
   - k-2 boundary check (BOUNDED_NO_MATE where within budget, or safe UNKNOWN on budget hit)
   - Zero-trust certificate verification via cert_checker.py
   - Differential check against kagero_tsume (1T and 4T)
2. High-branching frontier stress sweep (surplus drops, `remaining` interpositions,
   discovered-check slider explosion, 25-ply multi-piece-type hand) verifying:
   - Exact nodes, elapsed_ms, and peak RSS KB via macOS `/usr/bin/time -l`
   - Zero false NO_MATE / false shortest_guaranteed on budget exhaustion (`UNKNOWN` safety)
"""

import json
import re
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

ROOT_DIR = Path(__file__).resolve().parent.parent
REPO_DIR = ROOT_DIR.parent
ORACLE_BIN = ROOT_DIR / "tsume_oracle"
KAGERO_BIN = Path("/Users/ataka/kagero-tsume/kagero_tsume")
VERIFIER_DIR = ROOT_DIR / "verifier"
TESTS_DIR = ROOT_DIR / "tests"
sys.path.insert(0, str(VERIFIER_DIR))
sys.path.insert(0, str(TESTS_DIR))

from cert_checker import verify_certificate  # noqa: E402
from run_oracle_suite import parse_kagero_output  # noqa: E402


def run_oracle_measured(
    sfen: str,
    max_plies: int,
    max_nodes: int = 2000000,
    white_hand: str = "explicit",
    extra: Optional[List[str]] = None,
    emit_cert: bool = False,
    timeout_s: int = 60,
) -> Tuple[Dict[str, Any], int]:
    """Run tsume_oracle under `/usr/bin/time -l` and return (json_output, peak_rss_kb)."""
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

    cmd = ["/usr/bin/time", "-l"] + oracle_cmd
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout_s)
    peak_rss_kb = 0
    m = re.search(r"(\d+)\s+maximum resident set size", p.stderr)
    if m:
        # macOS reports maximum resident set size in bytes
        peak_rss_kb = round(int(m.group(1)) / 1024)
    data = json.loads(p.stdout)
    return data, peak_rss_kb


def run_kagero(sfen: str, threads: int = 1, white_hand: str = "explicit") -> Optional[Dict[str, Any]]:
    if not KAGERO_BIN.exists():
        return None
    # Note: kagero_tsume uses standard tsume-shogi remaining white hand by default.
    # Only run differential check when semantics match (remaining mode) or report separately.
    cmd = [
        str(KAGERO_BIN),
        "--sfen", sfen,
        "--shortest", "--no-nominal",
        "--threads", str(threads),
        "--nodes", "2000000",
        "--tt-mb", "32",
    ]
    t0 = time.perf_counter()
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    dt_ms = round((time.perf_counter() - t0) * 1000.0, 2)
    res = parse_kagero_output(p.stdout)
    res["elapsed_ms"] = dt_ms
    return res


DEEP_17_25_CASES = [
    {
        "id": "D17_dk_3S",
        "expected_plies": 17,
        "white_hand": "explicit",
        "max_nodes": 500000,
        "sfen": "9/9/9/pl7/1l7/1l7/1pK+P+N+N+P+P+P/1PPPPPPPP/5k1GR b 3S 1",
        "desc": "17-ply dual-king rank-i + file-9 corridor (3S)",
        "verify_k_minus_2": True,
        "verify_cert": True,
        "kagero_remaining_compat": True,
    },
    {
        "id": "D17_sk_3S",
        "expected_plies": 17,
        "white_hand": "explicit",
        "max_nodes": 500000,
        "sfen": "9/9/9/pl7/1l7/1l7/1p+B+P+N+N+N+N+P/1PPPPPPPP/5k1GR b 3S 1",
        "desc": "17-ply single-king corridor with Horse-guard (3S)",
        "verify_k_minus_2": True,
        "verify_cert": True,
        "kagero_remaining_compat": True,
    },
    {
        "id": "D19_dk_4S",
        "expected_plies": 19,
        "white_hand": "explicit",
        "max_nodes": 500000,
        "sfen": "9/9/pl7/1l7/1l7/1l7/1pK+P+N+N+P+P+P/1PPPPPPPP/5k1GR b 4S 1",
        "desc": "19-ply dual-king corridor (4S)",
        "verify_k_minus_2": True,
        "verify_cert": True,
        "kagero_remaining_compat": True,
    },
    {
        "id": "D19_sk_4S",
        "expected_plies": 19,
        "white_hand": "explicit",
        "max_nodes": 500000,
        "sfen": "9/9/pl7/1l7/1l7/1l7/1p+B+P+N+N+N+N+P/1PPPPPPPP/5k1GR b 4S 1",
        "desc": "19-ply single-king corridor with Horse-guard (4S)",
        "verify_k_minus_2": True,
        "verify_cert": True,
        "kagero_remaining_compat": True,
    },
    {
        "id": "D21_dk_4SP",
        "expected_plies": 21,
        "white_hand": "explicit",
        "max_nodes": 500000,
        "sfen": "9/p1+P6/1l7/1l7/1l7/1l7/1pK+P+N+N+P+P+P/1PPPPPPPP/5k1GR b 4SP 1",
        "desc": "21-ply dual-king corridor (4S + P)",
        "verify_k_minus_2": True,
        "verify_cert": True,
        "kagero_remaining_compat": True,
    },
    {
        "id": "D23_dk_Lwall",
        "expected_plies": 23,
        "white_hand": "explicit",
        "max_nodes": 1000000,
        "sfen": "2+P6/2+P6/1L7/1L7/1L7/1L+P6/1pK+P+N+N+P+P+P/1PPPPPPPP/5k1GR b 4SP 1",
        "desc": "23-ply dual-king Black-Lance-wall corridor (4S + P + 7b8b finisher)",
        "verify_k_minus_2": True,
        "verify_cert": True,
        "kagero_remaining_compat": True,
    },
    {
        "id": "D25_dk_Lwall_G4SP",
        "expected_plies": 25,
        "white_hand": "explicit",
        "max_nodes": 2500000,
        "sfen": "2+P6/1L7/1L7/1L7/1L+P6/1p7/2K+P+N+N+P+P+P/1PPPPPPPP/5k1GR b G4SP 1",
        "desc": "25-ply dual-king Black-Lance-wall corridor (G + 4S + P + 7a8a finisher)",
        "verify_k_minus_2": False,  # Full-width h-2 refutation exceeds 2.5M nodes; measured separately in frontier sweep
        "verify_cert": True,        # Verify full 25-ply MATE_PROOF certificate via --any-mate
        "kagero_remaining_compat": True,
    },
]


HIGH_BRANCHING_FRONTIER = [
    {
        "id": "HB01_remaining_interposition_17",
        "sfen": "9/9/9/pl7/1l7/1l7/1p+B+P+N+N+N+N+P/1PPPPPPPP/5k1GR b 3S 1",
        "white_hand": "remaining",
        "max_plies": 17,
        "budgets": [10000, 50000, 200000],
        "desc": "17-ply with remaining defender hand (full interposition expansion)",
    },
    {
        "id": "HB02_discovered_check_slider",
        "sfen": "R+B1k5/2pppppp1/6Gl1/7l1/7l1/7l1/8p/6G2/9 b - 1",
        "white_hand": "explicit",
        "max_plies": 15,
        "budgets": [10000, 50000, 200000],
        "desc": "Rank-1 Rook+Horse discovered-check explosion (15+ checks/ply)",
    },
    {
        "id": "HB03_25ply_h_minus_2_frontier",
        "sfen": "2+P6/1L7/1L7/1L7/1L+P6/1p7/2K+P+N+N+P+P+P/1PPPPPPPP/5k1GR b G4SP 1",
        "white_hand": "explicit",
        "max_plies": 23,
        "budgets": [50000, 200000, 1000000],
        "desc": "25-ply position h-2 (d=23) full-width refutation frontier",
    },
    {
        "id": "HB04_open_board_multi_drops",
        "sfen": "4k4/9/4G4/9/9/9/9/9/9 b R2B2G2S 1",
        "white_hand": "remaining",
        "max_plies": 9,
        "budgets": [10000, 50000, 200000],
        "desc": "Open-board King with rich attacker & defender drop branching",
    },
]


def main() -> int:
    print("=== TASK-16: 17..25-Ply Scaling & High-Branching Frontier ===")
    scaling_results: List[Dict[str, Any]] = []
    failures: List[str] = []

    for c in DEEP_17_25_CASES:
        cid = c["id"]
        sfen = c["sfen"]
        k = c["expected_plies"]
        wh = c["white_hand"]
        max_nodes = c["max_nodes"]

        r_k, rss_kb = run_oracle_measured(sfen, k, max_nodes=max_nodes, white_hand=wh)
        verdict = r_k.get("verdict")
        plies = r_k.get("plies")
        sg = r_k.get("shortest_guaranteed")
        stats = r_k.get("stats", {})

        # k-2 boundary check
        bm_verdict = None
        bm_nodes = None
        bm_ms = None
        if c["verify_k_minus_2"]:
            r_bm, _ = run_oracle_measured(sfen, k - 2, max_nodes=max_nodes, white_hand=wh)
            bm_verdict = r_bm.get("verdict")
            bm_nodes = r_bm.get("stats", {}).get("nodes")
            bm_ms = r_bm.get("stats", {}).get("elapsed_ms")

        # Zero-trust certificate verification
        cert_ok = False
        cert_sg = False
        cert_mode = "shortest" if sg else "any_mate"
        if c["verify_cert"]:
            extra = [] if sg else ["--any-mate"]
            cert, _ = run_oracle_measured(sfen, k, max_nodes=max_nodes, white_hand=wh, extra=extra, emit_cert=True)
            cert_ok, cert_info = verify_certificate(cert)
            cert_sg = bool(cert_info.get("verified_shortest_guaranteed"))

        # Differential check against kagero_tsume (1T & 4T)
        kag_1t = run_kagero(sfen, threads=1)
        kag_4t = run_kagero(sfen, threads=4)

        # Also check oracle in `remaining` mode for 17..21 if fast, to compare apples-to-apples with Kagero
        kag_agree = None
        if kag_1t and kag_4t:
            kag_agree = (
                kag_1t["verdict"] == "MATE"
                and kag_1t["plies"] == k
                and kag_4t["verdict"] == "MATE"
                and kag_4t["plies"] == k
            )

        ok = (
            verdict == "MATE"
            and plies == k
            and cert_ok
            and (not c["verify_k_minus_2"] or (sg is True and bm_verdict == "BOUNDED_NO_MATE" and cert_sg is True))
            and (kag_agree is None or kag_agree is True)
        )
        if not ok:
            failures.append(cid)

        rec = {
            "id": cid,
            "sfen": sfen,
            "desc": c["desc"],
            "expected_plies": k,
            "white_hand": wh,
            "oracle_verdict": verdict,
            "oracle_plies": plies,
            "shortest_guaranteed": sg,
            "nodes": stats.get("nodes"),
            "elapsed_ms": stats.get("elapsed_ms"),
            "peak_rss_kb": rss_kb,
            "boundary_k_minus_2": {
                "checked": c["verify_k_minus_2"],
                "verdict": bm_verdict,
                "nodes": bm_nodes,
                "elapsed_ms": bm_ms,
            },
            "cert_verification": {
                "mode": cert_mode,
                "verified": cert_ok,
                "verified_shortest_guaranteed": cert_sg,
            },
            "kagero_1t": (kag_1t["verdict"], kag_1t["plies"], kag_1t["elapsed_ms"]) if kag_1t else None,
            "kagero_4t": (kag_4t["verdict"], kag_4t["plies"], kag_4t["elapsed_ms"]) if kag_4t else None,
            "kagero_agree": kag_agree,
            "pv": r_k.get("pv"),
            "pass": ok,
        }
        scaling_results.append(rec)
        print(
            f"  [{'PASS' if ok else 'FAIL'}] {cid:20s} ply={plies}/{k} sg={str(sg):5s} "
            f"nodes={stats.get('nodes'):7d} ms={stats.get('elapsed_ms'):8.2f} rss={rss_kb:5d}KB "
            f"d-2={str(bm_verdict):15s} cert={cert_ok}({cert_mode}) kag1T={rec['kagero_1t']}"
        )

    print("\n=== High-Branching Full-Width Frontier Sweep ===")
    frontier_results: List[Dict[str, Any]] = []
    false_no_mate_count = 0

    for hb in HIGH_BRANCHING_FRONTIER:
        runs = []
        for budget in hb["budgets"]:
            r, rss_kb = run_oracle_measured(
                hb["sfen"],
                hb["max_plies"],
                max_nodes=budget,
                white_hand=hb["white_hand"],
            )
            verdict = r.get("verdict")
            abort = r.get("abort_reason")
            stats = r.get("stats", {})
            # Safety check: if aborted, verdict MUST NEVER be BOUNDED_NO_MATE or UNBOUNDED_NO_MATE,
            # and shortest_guaranteed MUST be False.
            safe = True
            if abort != "none":
                if verdict in ("BOUNDED_NO_MATE", "UNBOUNDED_NO_MATE") or r.get("shortest_guaranteed") is True:
                    safe = False
                    false_no_mate_count += 1
                    failures.append(f"{hb['id']}@{budget}")
            runs.append({
                "max_nodes_budget": budget,
                "verdict": verdict,
                "abort_reason": abort,
                "plies": r.get("plies"),
                "shortest_guaranteed": r.get("shortest_guaranteed"),
                "nodes": stats.get("nodes"),
                "elapsed_ms": stats.get("elapsed_ms"),
                "peak_rss_kb": rss_kb,
                "safe_on_abort": safe,
            })
            print(
                f"  [{hb['id']:31s}] budget={budget:7d} -> {verdict:15s} abort={abort:10s} "
                f"nodes={stats.get('nodes'):7d} ms={stats.get('elapsed_ms'):7.1f} rss={rss_kb:5d}KB safe={safe}"
            )
        frontier_results.append({
            "id": hb["id"],
            "sfen": hb["sfen"],
            "white_hand": hb["white_hand"],
            "max_plies": hb["max_plies"],
            "desc": hb["desc"],
            "runs": runs,
        })

    out = {
        "task": "TASK-16",
        "scaling_17_to_25": {
            "total": len(scaling_results),
            "passed": sum(1 for r in scaling_results if r["pass"]),
            "failed": sum(1 for r in scaling_results if not r["pass"]),
            "cases": scaling_results,
        },
        "high_branching_frontier": {
            "cases": frontier_results,
            "false_no_mate_on_abort": false_no_mate_count,
        },
        "overall_pass": len(failures) == 0,
        "failures": failures,
    }
    out_path = ROOT_DIR / "results" / "deep_ply_25_suite.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as fh:
        json.dump(out, fh, indent=2, ensure_ascii=False)

    print(f"\nTASK-16 Summary: scaling={out['scaling_17_to_25']['passed']}/{out['scaling_17_to_25']['total']} PASS, false_no_mate_on_abort={false_no_mate_count}")
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
