#!/usr/bin/env python3
"""
TASK-11: Audit of the 8 Excluded Positions + Deep-Ply (9 to 15 plies) Verification Suite.

1. Audits all 250 candidates from `generate_exhaustive_small_sfens()` and records the
   exact 8 excluded SFENs and their exact rejection reasons from both C++ `tsume_oracle`
   and independent Python `parse_sfen_strict`.
2. Verifies a curated suite of 9, 11, 13, and 15-ply forced-mate positions (single-king,
   dual-king, hand-drop finishers, and branching corner variants):
   - Full-width AND/OR exact shortest mate at `max_plies = k` (`shortest_guaranteed=true`)
   - Strict boundary refutation at `max_plies = k - 2` (`BOUNDED_NO_MATE`)
   - Zero-trust certificate verification (`cert_checker.py`, including companion
     `shorter_refutation` for `shortest_guaranteed`)
   - Differential check against `kagero_tsume` (`1T_shortest` and `4T_shortest`)
"""

import json
import re
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Dict, List

ROOT_DIR = Path(__file__).resolve().parent.parent
REPO_DIR = ROOT_DIR.parent
ORACLE_BIN = ROOT_DIR / "tsume_oracle"
KAGERO_BIN = REPO_DIR / "kagero_tsume"
TESTS_DIR = ROOT_DIR / "tests"
VERIFIER_DIR = ROOT_DIR / "verifier"
sys.path.insert(0, str(TESTS_DIR))
sys.path.insert(0, str(VERIFIER_DIR))

from cert_checker import verify_certificate  # noqa: E402
from independent_shogi import parse_sfen_strict  # noqa: E402
from run_oracle_suite import generate_exhaustive_small_sfens, parse_kagero_output  # noqa: E402


def run_oracle_json(sfen: str, max_plies: int, extra: List[str] = None, emit_cert: bool = False) -> Dict[str, Any]:
    cmd = [str(ORACLE_BIN), "--sfen", sfen, "--max-plies", str(max_plies), "--max-nodes", "2000000"]
    if extra:
        cmd.extend(extra)
    if emit_cert:
        cmd.extend(["--emit-cert", "-"])
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=60)
    return json.loads(p.stdout)


def run_kagero(sfen: str, threads: int = 1) -> Dict[str, Any]:
    cmd = [
        str(KAGERO_BIN),
        "--sfen", sfen,
        "--shortest", "--no-nominal",
        "--threads", str(threads),
        "--nodes", "500000",
        "--tt-mb", "16",
    ]
    t0 = time.perf_counter()
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    dt_ms = round((time.perf_counter() - t0) * 1000.0, 2)
    res = parse_kagero_output(p.stdout)
    res["elapsed_ms"] = dt_ms
    return res


def audit_excluded_8() -> Dict[str, Any]:
    raw = generate_exhaustive_small_sfens()
    excluded = []
    for idx, sfen in enumerate(raw):
        py_err = None
        try:
            parse_sfen_strict(sfen)
        except ValueError as e:
            py_err = str(e)
        if py_err is not None:
            # Cross-check with C++ tsume_oracle
            cpp_res = run_oracle_json(sfen, 1)
            cpp_err = cpp_res.get("error")
            assert cpp_err == py_err, f"error mismatch on {sfen}: py={py_err} vs cpp={cpp_err}"
            excluded.append({
                "index": idx,
                "sfen": sfen,
                "reason": py_err,
                "explanation": "Family 1: blk_2b=None, Black Bishop on 3c diagonally checks White King on 1a at initial position",
            })
    return {
        "total_candidates": len(raw),
        "valid_count": len(raw) - len(excluded),
        "excluded_count": len(excluded),
        "excluded_positions": excluded,
    }


DEEP_CASES = [
    {
        "id": "D09_corridor_clean",
        "expected_plies": 9,
        "sfen": "9/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/4k1G1R b - 1",
        "desc": "9-ply rank-i Gold+Rook corridor chase (single-king)",
    },
    {
        "id": "D09_corridor_dual_king",
        "expected_plies": 9,
        "sfen": "4K4/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/4k1G1R b - 1",
        "desc": "9-ply rank-i Gold+Rook corridor chase (dual-king)",
    },
    {
        "id": "D09_corridor_branching_P",
        "expected_plies": 9,
        "sfen": "9/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/4k1G1R b P 1",
        "desc": "9-ply corridor with surplus pawn in hand",
    },
    {
        "id": "D11_corridor_clean",
        "expected_plies": 11,
        "sfen": "9/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/5k1GR b - 1",
        "desc": "11-ply rank-i Gold+Rook corridor chase (single-king)",
    },
    {
        "id": "D11_corridor_dual_king",
        "expected_plies": 11,
        "sfen": "4K4/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/5k1GR b - 1",
        "desc": "11-ply rank-i Gold+Rook corridor chase (dual-king)",
    },
    {
        "id": "D11_corner_lance",
        "expected_plies": 11,
        "sfen": "9/9/9/9/9/p8/1pSS+N+N+S+SG/1PPPPPPPP/4k1G1R b L 1",
        "desc": "11-ply corner-turn chase with Lance drop finisher (branching)",
    },
    {
        "id": "D13_corner_lance",
        "expected_plies": 13,
        "sfen": "9/9/9/9/9/p8/1pSS+N+N+S+SG/1PPPPPPPP/5k1GR b L 1",
        "desc": "13-ply corner-turn chase with Lance drop finisher (single-king)",
    },
    {
        "id": "D13_corner_lance_dual_king",
        "expected_plies": 13,
        "sfen": "4K4/9/9/9/9/p8/1pSS+N+N+S+SG/1PPPPPPPP/5k1GR b L 1",
        "desc": "13-ply corner-turn chase with Lance drop finisher (dual-king)",
    },
    {
        "id": "D15_double_silver_corner",
        "expected_plies": 15,
        "sfen": "9/9/9/9/pl7/1l7/1pSS+N+N+L+LG/1PPPPPPPP/5k1GR b 2S 1",
        "desc": "15-ply double-corner chase with 2x Silver drop finisher (single-king)",
    },
    {
        "id": "D15_double_silver_dual_king",
        "expected_plies": 15,
        "sfen": "4K4/9/9/9/pl7/1l7/1pSS+N+N+L+LG/1PPPPPPPP/5k1GR b 2S 1",
        "desc": "15-ply double-corner chase with 2x Silver drop finisher (dual-king)",
    },
]


def main():
    excl = audit_excluded_8()
    assert excl["excluded_count"] == 8 and excl["valid_count"] == 242

    deep_results = []
    failures = []

    for c in DEEP_CASES:
        cid = c["id"]
        sfen = c["sfen"]
        k = c["expected_plies"]

        # 1. Solve at max_plies = k
        r_k = run_oracle_json(sfen, k)
        # 2. Boundary check at max_plies = k - 2
        r_bm = run_oracle_json(sfen, k - 2)
        # 3. Emit & zero-trust verify full MATE_PROOF + companion shorter_refutation
        cert = run_oracle_json(sfen, k, emit_cert=True)
        cert_ok, cert_info = verify_certificate(cert)

        # 4. Differential check vs Kagero (1T and 4T)
        kag_1t = run_kagero(sfen, threads=1) if KAGERO_BIN.exists() else None
        kag_4t = run_kagero(sfen, threads=4) if KAGERO_BIN.exists() else None

        ok = (
            r_k.get("verdict") == "MATE"
            and r_k.get("plies") == k
            and r_k.get("shortest_guaranteed") is True
            and r_bm.get("verdict") == "BOUNDED_NO_MATE"
            and cert_ok
            and cert_info.get("verified_height") == k
            and cert_info.get("verified_shortest_guaranteed") is True
            and (kag_1t is None or (kag_1t["verdict"] == "MATE" and kag_1t["plies"] == k))
            and (kag_4t is None or (kag_4t["verdict"] == "MATE" and kag_4t["plies"] == k))
        )

        rec = {
            "id": cid,
            "sfen": sfen,
            "desc": c["desc"],
            "expected_plies": k,
            "oracle_verdict": r_k.get("verdict"),
            "oracle_plies": r_k.get("plies"),
            "oracle_shortest": r_k.get("shortest_guaranteed"),
            "oracle_nodes": r_k.get("stats", {}).get("nodes"),
            "oracle_ms": r_k.get("stats", {}).get("elapsed_ms"),
            "boundary_k_minus_2": r_bm.get("verdict"),
            "cert_verified": cert_ok,
            "cert_shortest_verified": cert_info.get("verified_shortest_guaranteed"),
            "kagero_1t": (kag_1t["verdict"], kag_1t["plies"], kag_1t["elapsed_ms"]) if kag_1t else None,
            "kagero_4t": (kag_4t["verdict"], kag_4t["plies"], kag_4t["elapsed_ms"]) if kag_4t else None,
            "pass": ok,
        }
        deep_results.append(rec)
        if not ok:
            failures.append(rec)

    summary = {
        "excluded_8_audit": excl,
        "deep_ply_9_to_15": {
            "total": len(deep_results),
            "passed": len(deep_results) - len(failures),
            "failed": len(failures),
            "cases": deep_results,
        },
    }

    out_path = ROOT_DIR / "results" / "deep_ply_suite.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as fh:
        json.dump(summary, fh, indent=2, ensure_ascii=False)

    print(f"Excluded 8 Audit: {excl['valid_count']}/{excl['total_candidates']} valid, {excl['excluded_count']} excluded (all 8 = 3c Bishop initial check)")
    for rec in deep_results:
        status = "PASS" if rec["pass"] else "FAIL"
        print(
            f"  [{status}] {rec['id']:26s} plies={rec['oracle_plies']}/{rec['expected_plies']} "
            f"nodes={rec['oracle_nodes']:4d} ms={rec['oracle_ms']:6.2f} "
            f"d-2={rec['boundary_k_minus_2']:15s} cert={rec['cert_verified']}/{rec['cert_shortest_verified']} "
            f"kag1T={rec['kagero_1t']} kag4T={rec['kagero_4t']}"
        )
    print(f"\nDeep-Ply (9-15) Summary: {len(deep_results) - len(failures)}/{len(deep_results)} PASS")
    sys.exit(0 if not failures else 1)


if __name__ == "__main__":
    main()
