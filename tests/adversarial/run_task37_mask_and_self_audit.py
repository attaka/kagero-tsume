#!/usr/bin/env python3
"""
TASK-37: Complete Elimination of Defect Masking (MASK-01..05) + 2B-01 Option A empirical check
against fixed commits 9a94a0a (baseline) and 5e590b6 (fixed).
"""

from __future__ import annotations

import argparse
import copy
import json
import subprocess
import tempfile
from pathlib import Path
from typing import Any, Dict, List, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]
RUNNER_CPP = REPO_ROOT / "tests" / "adversarial" / "run_stage2b_iut_audit.cpp"
NAT_BE_02_PATH = REPO_ROOT / "docs" / "phase2_adversarial_dataset" / "native_direct" / "NAT-BE-02_bound_exhausted_non_mated_d1.json"

VALID_MATE: Dict[str, Any] = {
    "format_version": "kagero.cert.v1",
    "certificate_kind": "mate",
    "ruleset": {
        "king_mode": "single_king",
        "defender_hand_mode": "remaining",
        "history_contract": "contract_b",
        "mudaai_mode": "none_base_model",
        "uchifuzume": "forbidden",
    },
    "initial_sfen": "7lk/9/8P/9/9/9/9/9/9 b G 1",
    "initial_history_moves": [],
    "attacker": "black",
    "bound_plies": None,
    "claim": "forced_mate",
    "claim_scope": "positional_and_history",
    "dag": {
        "root": 0,
        "nodes": [
            {"id": 0, "kind": "attack_or", "path_dependent": False, "edges": [{"move": "G*1b", "child": 1}]},
            {"id": 1, "kind": "mated", "path_dependent": False, "edges": []},
        ],
    },
}

NAT_09_HIST: Dict[str, Any] = {
    "format_version": "kagero.cert.v1",
    "certificate_kind": "mate",
    "ruleset": {
        "king_mode": "single_king",
        "defender_hand_mode": "remaining",
        "history_contract": "contract_b",
        "mudaai_mode": "none_base_model",
        "uchifuzume": "forbidden",
    },
    "initial_sfen": "6lk1/9/8P/9/9/9/9/9/9 w G 1",
    "initial_history_moves": ["2a1a"],
    "attacker": "black",
    "bound_plies": None,
    "claim": "forced_mate",
    "claim_scope": "conditional_on_initial_history",
    "dag": {
        "root": 0,
        "nodes": [
            {"id": 0, "kind": "attack_or", "path_dependent": False, "edges": [{"move": "G*1b", "child": 1}]},
            {"id": 1, "kind": "mated", "path_dependent": False, "edges": []},
        ],
    },
}


def extract_and_build(td: Path, repo: Path, commit: str) -> Path:
    base = td / f"base_{commit[:8]}"
    base.mkdir(parents=True, exist_ok=True)
    tar_p = subprocess.run(
        ["git", "-C", str(repo), "archive", commit, "src/proof"],
        capture_output=True, check=True,
    )
    subprocess.run(["tar", "-xf", "-", "-C", str(base)], input=tar_p.stdout, check=True)
    out_bin = td / f"bin_iut_{commit[:8]}"
    subprocess.run(
        [
            "clang++", "-std=c++20", "-O0", "-fsanitize=address,undefined",
            f"-I{base / 'src'}",
            str(RUNNER_CPP),
            str(base / "src" / "proof" / "verifier.cpp"),
            str(base / "src" / "proof" / "cert_json.cpp"),
            "-o", str(out_bin),
        ],
        check=True, capture_output=True, text=True,
    )
    return out_bin


def run_one(bin_p: Path, td: Path, cid: str, obj: Dict[str, Any], scope: str = "internal") -> Dict[str, Any]:
    f = td / f"{cid}.json"
    f.write_text(json.dumps(obj, ensure_ascii=False), encoding="utf-8")
    p = subprocess.run(
        [str(bin_p), str(f), "-", "-", "0", "0", "0", scope],
        capture_output=True, text=True, timeout=15,
    )
    return json.loads(p.stdout.strip())


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", type=Path, default=Path("/Users/ataka/kagero-tsume"))
    ap.add_argument("--commit", type=str, default="5e590b683ff50397d46227723490590c643604e2")
    ap.add_argument("--baseline", type=str, default="9a94a0a")
    args = ap.parse_args()

    valid_vlb = json.loads(NAT_BE_02_PATH.read_text(encoding="utf-8"))

    with tempfile.TemporaryDirectory() as td_str:
        td = Path(td_str)
        bin_new = extract_and_build(td, args.repo, args.commit)
        bin_old = extract_and_build(td, args.repo, args.baseline)

        cases: List[Tuple[str, str, Dict[str, Any], str]] = []

        # MASK-01: Single defect = missing defender_hand_mode on otherwise valid MATE cert
        o = copy.deepcopy(VALID_MATE)
        del o["ruleset"]["defender_hand_mode"]
        cases.append(("MASK-01", "Missing defender_hand_mode (single defect, MATE)", o, "internal"))

        # MASK-02: Single defect = missing path_dependent on VALUE_LOWER_BOUND (vs MATE Option A)
        cases.append(("MASK-02-BASE", "Valid VALUE_LOWER_BOUND baseline (NAT-BE-02)", copy.deepcopy(valid_vlb), "internal"))
        o = copy.deepcopy(valid_vlb)
        del o["dag"]["nodes"][0]["path_dependent"]
        cases.append(("MASK-02-VLB", "Missing path_dependent on VALUE_LOWER_BOUND (single defect)", o, "internal"))

        o = copy.deepcopy(VALID_MATE)
        del o["dag"]["nodes"][0]["path_dependent"]
        cases.append(("MASK-02-MATE", "Missing path_dependent on MATE (2B-01 Option A check)", o, "internal"))

        # MASK-03: Single defect = CORE_V1 + non-empty initial_history_moves (vs internal)
        cases.append(("MASK-03-INT", "Odd history P_start under internal scope (NAT-09 baseline)", copy.deepcopy(NAT_09_HIST), "internal"))
        cases.append(("MASK-03-CORE", "CORE_V1 + non-empty history (single defect, NAT-09-COREV1)", copy.deepcopy(NAT_09_HIST), "core_v1"))

        # MASK-04: Single defect = uppercase 'B' in initial_sfen (otherwise valid MATE)
        o = copy.deepcopy(VALID_MATE)
        o["initial_sfen"] = "7lk/9/8P/9/9/9/9/9/9 B G 1"
        cases.append(("MASK-04", "Uppercase SFEN turn 'B' (single defect)", o, "internal"))

        # MASK-05: VLB bound_plies=0 masked (with MATE nodes) vs unmasked (with valid VLB nodes)
        o_masked = copy.deepcopy(VALID_MATE)
        o_masked["certificate_kind"] = "value_lower_bound"
        o_masked["claim"] = "mate_lower_bound"
        o_masked["bound_plies"] = 0
        cases.append(("MASK-05-MASKED", "VLB bound_plies=0 WITH forbidden MATE nodes (masked)", o_masked, "internal"))

        o_unmasked = copy.deepcopy(valid_vlb)
        o_unmasked["bound_plies"] = 0
        cases.append(("MASK-05-UNMASKED", "VLB bound_plies=0 WITH valid VLB nodes (unmasked)", o_unmasked, "internal"))

        print(f"=== TASK-37: MASK-01..05 Re-Verification ({args.baseline[:7]} vs {args.commit[:7]}) ===")
        for cid, desc, obj, scope in cases:
            r_old = run_one(bin_old, td, f"old_{cid}", obj, scope)
            r_new = run_one(bin_new, td, f"new_{cid}", obj, scope)
            print(f"{cid:16} [{scope:8}] | old={r_old['status']}/{r_old['failure_kind']:26} | new={r_new['status']}/{r_new['failure_kind']:26} | {desc}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
