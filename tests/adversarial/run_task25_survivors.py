#!/usr/bin/env python3
"""
TASK-25: Standalone Discriminating Cases for the 3 Surviving Mutants on 9a94a0a:
  1. M02_ALLOW_EMPTY_ATTACK_ALL   -> ADV-01F (ATTACK_ALL with 0 edges on NO_CHECKS position)
  2. M07_ALLOW_NEGATIVE_BOUND     -> ADV-11K (value_upper_bound with bound_plies: -2)
  3. M12_CONFLATE_PSTART_ATTACKER -> NAT-09  (odd-length initial_history_moves: P_start.turn != attacker)

Hermetically extracts src/proof from fixed commit 9a94a0a via `git archive`
(ZERO modifications to /Users/ataka/kagero-tsume/src/).
"""

from __future__ import annotations

import json
import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Any, Dict, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]
RUNNER_CPP = REPO_ROOT / "tests" / "adversarial" / "run_stage2b_iut_audit.cpp"


def extract_9a94a0a(dest: Path) -> Path:
    dest.mkdir(parents=True, exist_ok=True)
    tar_p = subprocess.run(
        ["git", "-C", "/Users/ataka/kagero-tsume", "archive", "9a94a0a", "src/proof"],
        capture_output=True, check=True,
    )
    subprocess.run(["tar", "-xf", "-", "-C", str(dest)], input=tar_p.stdout, check=True)
    return dest / "src"


def compile_bin(src_dir: Path, out_bin: Path) -> None:
    subprocess.run(
        [
            "clang++", "-std=c++20", "-O0", f"-I{src_dir}",
            str(RUNNER_CPP),
            str(src_dir / "proof" / "verifier.cpp"),
            str(src_dir / "proof" / "cert_json.cpp"),
            "-o", str(out_bin),
        ],
        check=True, capture_output=True, text=True,
    )


def run_case(bin_path: Path, payload: Dict[str, Any], td: Path, name: str) -> Dict[str, Any]:
    p = td / f"{name}.json"
    p.write_text(json.dumps(payload, ensure_ascii=False, indent=2), encoding="utf-8")
    r = subprocess.run(
        [str(bin_path), str(p), "-", "-", "0", "0", "0", "internal"],
        capture_output=True, text=True, timeout=15,
    )
    return json.loads(r.stdout.strip())


# Case 1 (ADV-01F): NO_CHECKS position (white king at 1a, black has no pieces & no hand -> 0 legal checks),
#                   certificate claims value_lower_bound with root kind="attack_all", edges=[]
CASE_ADV_01F: Dict[str, Any] = {
    "format_version": "kagero.cert.v1",
    "certificate_kind": "value_lower_bound",
    "ruleset": {
        "king_mode": "single_king",
        "defender_hand_mode": "remaining",
        "history_contract": "contract_b",
        "mudaai_mode": "none_base_model",
        "uchifuzume": "forbidden",
    },
    "initial_sfen": "8k/9/9/9/9/9/9/9/9 b - 1",
    "initial_history_moves": [],
    "attacker": "black",
    "bound_plies": 1,
    "claim": "mate_lower_bound",
    "claim_scope": "positional_and_history",
    "dag": {
        "root": 0,
        "nodes": [
            {"id": 0, "kind": "attack_all", "path_dependent": False, "edges": []}
        ],
    },
}

# Case 2 (ADV-11K): Valid 1-ply mate DAG (7lk/9/8P -> G*1b is mate), value_upper_bound, bound_plies=-3
#                   Under M07_ALLOW_NEGATIVE_BOUND (signed->u32 wrap), -3 becomes 4294967293 (odd, <= MAX_FINITE) -> FALSE VALID!
CASE_ADV_11K: Dict[str, Any] = {
    "format_version": "kagero.cert.v1",
    "certificate_kind": "value_upper_bound",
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
    "bound_plies": -3,
    "claim": "mate_upper_bound",
    "claim_scope": "positional_and_history",
    "dag": {
        "root": 0,
        "nodes": [
            {"id": 0, "kind": "attack_or", "path_dependent": False, "edges": [{"move": "G*1b", "child": 1}]},
            {"id": 1, "kind": "mated", "path_dependent": False, "edges": []},
        ],
    },
}

# Case 3 (NAT-09): Odd-length initial_history_moves (1 ply: white plays 2a1a, reaching black-to-move 1-ply mate).
#                  P_start has turn=white != attacker=black; P_root has turn=black == attacker=black.
#                  Under M12_CONFLATE_PSTART_ATTACKER, P_start is falsely rejected as INVALID/MALFORMED_HEADER_OR_SFEN!
CASE_NAT_09: Dict[str, Any] = {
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

TESTS: Tuple[Tuple[str, str, str, str, str, Dict[str, Any], str, str], ...] = (
    (
        "M02_ALLOW_EMPTY_ATTACK_ALL",
        "proof/verifier.cpp",
        "// Check edges.empty() FIRST to prevent vacuous truth (ADV-03D)\n                if (u.edges.empty()) {",
        "// Check edges.empty() FIRST to prevent vacuous truth (ADV-03D)\n                if (false && u.edges.empty()) {",
        "ADV-01F",
        CASE_ADV_01F,
        "INVALID",
        "MISSING_BRANCH",
    ),
    (
        "M07_ALLOW_NEGATIVE_BOUND",
        "proof/cert_json.cpp",
        "if (*p >= 0) return static_cast<uint64_t>(*p);",
        "return static_cast<uint64_t>(static_cast<uint32_t>(*p));",
        "ADV-11K",
        CASE_ADV_11K,
        "INVALID",
        "MALFORMED_HEADER_OR_SFEN",
    ),
    (
        "M12_CONFLATE_PSTART_ATTACKER",
        "proof/types.hpp",
        "const Color required_turn = expected_turn_override.value_or(expected_attacker);",
        "const Color required_turn = expected_attacker;",
        "NAT-09",
        CASE_NAT_09,
        "VALID",
        "NONE",
    ),
)


def main() -> int:
    with tempfile.TemporaryDirectory() as td_str:
        td = Path(td_str)
        base_src = extract_9a94a0a(td / "base")
        base_bin = td / "bin_base"
        compile_bin(base_src, base_bin)

        killed = 0
        for mid, rel_file, old_s, new_s, cid, payload, exp_st, exp_fk in TESTS:
            base_res = run_case(base_bin, payload, td, f"base_{cid}")
            mut_src = td / f"src_{mid}"
            shutil.copytree(base_src / "proof", mut_src / "proof")
            tf = mut_src / rel_file
            txt = tf.read_text(encoding="utf-8")
            assert old_s in txt, f"pattern missing in {rel_file}"
            tf.write_text(txt.replace(old_s, new_s, 1), encoding="utf-8")
            mut_bin = td / f"bin_{mid}"
            compile_bin(mut_src, mut_bin)
            mut_res = run_case(mut_bin, payload, td, f"mut_{cid}")

            base_ok = (base_res["status"] == exp_st and base_res["failure_kind"] == exp_fk)
            is_killed = (mut_res["status"] != base_res["status"] or mut_res["failure_kind"] != base_res["failure_kind"])
            if base_ok and is_killed:
                killed += 1
            print(
                f"{mid:30} | {cid:7} | base={base_res['status']}/{base_res['failure_kind']} (exp {exp_st}/{exp_fk}) "
                f"| mut={mut_res['status']}/{mut_res['failure_kind']} | {'KILLED' if (base_ok and is_killed) else 'FAIL'}"
            )
        print(f"\nTASK-25 Survivor Resolution: {killed}/{len(TESTS)} KILLED")
        return 0 if killed == len(TESTS) else 1


if __name__ == "__main__":
    raise SystemExit(main())
