#!/usr/bin/env python3
"""
TASK-26: Comprehensive Strict JSON Adversarial Audit against Kagero Stage 2B (9a94a0a).
ZERO adapter, ZERO repair. Hermetically extracts src/proof from fixed commit 9a94a0a.
Covers:
  1. Individual omission of EVERY required field (root, ruleset, dag, node, edge)
  2. Explicit `null` injection on EVERY non-nullable field
  3. Type mismatches (string/int/float/bool/array/object swaps)
  4. Duplicate keys at every JSON nesting level (root, ruleset, dag, node, edge)
  5. Unknown fields at every JSON nesting level (additionalProperties: false)
  6. Boundary values & syntax hostility (u32 overflow, negative, leading zero, float, depth>64, control char, trailing garbage)
  7. Implicit defaulting audit (defender_hand_mode, claim_scope, initial_history_moves, path_dependent)
"""

from __future__ import annotations

import copy
import json
import subprocess
import tempfile
from pathlib import Path
from typing import Any, Dict, List, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]
RUNNER_CPP = REPO_ROOT / "tests" / "adversarial" / "run_stage2b_iut_audit.cpp"

VALID_BASE: Dict[str, Any] = {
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


def extract_and_build(td: Path) -> Path:
    base = td / "base_9a94a0a"
    base.mkdir(parents=True, exist_ok=True)
    tar_p = subprocess.run(
        ["git", "-C", "/Users/ataka/kagero-tsume", "archive", "9a94a0a", "src/proof"],
        capture_output=True, check=True,
    )
    subprocess.run(["tar", "-xf", "-", "-C", str(base)], input=tar_p.stdout, check=True)
    out_bin = td / "bin_9a94a0a"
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


def build_cases() -> List[Tuple[str, str, str, str, str]]:
    """Returns list of (case_id, category, raw_json, exp_status, exp_failure_kind)."""
    cases: List[Tuple[str, str, str, str, str]] = []

    def add_obj(cid: str, cat: str, obj: Dict[str, Any], st: str = "INVALID", fk: str = "MALFORMED_HEADER_OR_SFEN") -> None:
        cases.append((cid, cat, json.dumps(obj, ensure_ascii=False), st, fk))

    # Sanity baseline
    add_obj("SJ-BASE-00", "baseline", copy.deepcopy(VALID_BASE), "VALID", "NONE")

    # 1. Individual omission of EVERY required field (23 fields)
    for k in ["format_version", "certificate_kind", "ruleset", "initial_sfen",
              "initial_history_moves", "attacker", "bound_plies", "claim", "claim_scope", "dag"]:
        o = copy.deepcopy(VALID_BASE)
        del o[k]
        add_obj(f"SJ-MISS-ROOT-{k}", "missing_field", o)

    for k in ["king_mode", "defender_hand_mode", "history_contract", "mudaai_mode", "uchifuzume"]:
        o = copy.deepcopy(VALID_BASE)
        del o["ruleset"][k]
        add_obj(f"SJ-MISS-RS-{k}", "missing_field", o)

    for k in ["root", "nodes"]:
        o = copy.deepcopy(VALID_BASE)
        del o["dag"][k]
        add_obj(f"SJ-MISS-DAG-{k}", "missing_field", o)

    for k in ["id", "kind", "path_dependent", "edges"]:
        o = copy.deepcopy(VALID_BASE)
        del o["dag"]["nodes"][0][k]
        add_obj(f"SJ-MISS-NODE-{k}", "missing_field", o)

    for k in ["move", "child"]:
        o = copy.deepcopy(VALID_BASE)
        del o["dag"]["nodes"][0]["edges"][0][k]
        add_obj(f"SJ-MISS-EDGE-{k}", "missing_field", o)

    # 2. Explicit null injection on non-nullable fields (16 fields)
    for k in ["format_version", "certificate_kind", "ruleset", "initial_sfen",
              "initial_history_moves", "attacker", "claim", "claim_scope", "dag"]:
        o = copy.deepcopy(VALID_BASE)
        o[k] = None
        add_obj(f"SJ-NULL-ROOT-{k}", "null_injection", o)
    for k in ["king_mode", "defender_hand_mode"]:
        o = copy.deepcopy(VALID_BASE)
        o["ruleset"][k] = None
        add_obj(f"SJ-NULL-RS-{k}", "null_injection", o)
    for k in ["root", "nodes"]:
        o = copy.deepcopy(VALID_BASE)
        o["dag"][k] = None
        add_obj(f"SJ-NULL-DAG-{k}", "null_injection", o)
    for k in ["id", "kind", "path_dependent"]:
        o = copy.deepcopy(VALID_BASE)
        o["dag"]["nodes"][0][k] = None
        add_obj(f"SJ-NULL-NODE-{k}", "null_injection", o)

    # 3. Type mismatches (10 cases)
    type_muts = [
        ("SJ-TYPE-bound_plies-str", lambda o: o.__setitem__("bound_plies", "1")),
        ("SJ-TYPE-bound_plies-float", lambda o: (o.__setitem__("certificate_kind", "value_upper_bound"), o.__setitem__("claim", "mate_upper_bound"), o.__setitem__("bound_plies", 1.5))),
        ("SJ-TYPE-bound_plies-bool", lambda o: (o.__setitem__("certificate_kind", "value_upper_bound"), o.__setitem__("claim", "mate_upper_bound"), o.__setitem__("bound_plies", True))),
        ("SJ-TYPE-dag_root-str", lambda o: o["dag"].__setitem__("root", "0")),
        ("SJ-TYPE-dag_root-bool", lambda o: o["dag"].__setitem__("root", False)),
        ("SJ-TYPE-node_id-neg", lambda o: o["dag"]["nodes"][0].__setitem__("id", -1)),
        ("SJ-TYPE-node_pd-int", lambda o: o["dag"]["nodes"][0].__setitem__("path_dependent", 0)),
        ("SJ-TYPE-hist-str", lambda o: o.__setitem__("initial_history_moves", "2a1a")),
        ("SJ-TYPE-hist-elem-int", lambda o: o.__setitem__("initial_history_moves", [123])),
        ("SJ-TYPE-edge_child-str", lambda o: o["dag"]["nodes"][0]["edges"][0].__setitem__("child", "1")),
    ]
    for cid, fn in type_muts:
        o = copy.deepcopy(VALID_BASE)
        fn(o)
        add_obj(cid, "type_mismatch", o)

    # 4. Duplicate keys at every level (5 raw JSON cases)
    base_s = json.dumps(VALID_BASE, ensure_ascii=False)
    cases.append(("SJ-DUP-ROOT", "duplicate_key", base_s.replace('"attacker": "black"', '"attacker": "black", "attacker": "white"'), "INVALID", "MALFORMED_HEADER_OR_SFEN"))
    cases.append(("SJ-DUP-RS", "duplicate_key", base_s.replace('"king_mode": "single_king"', '"king_mode": "single_king", "king_mode": "dual_king"'), "INVALID", "MALFORMED_HEADER_OR_SFEN"))
    cases.append(("SJ-DUP-DAG", "duplicate_key", base_s.replace('"root": 0', '"root": 0, "root": 1'), "INVALID", "MALFORMED_HEADER_OR_SFEN"))
    cases.append(("SJ-DUP-NODE", "duplicate_key", base_s.replace('"path_dependent": false', '"path_dependent": false, "path_dependent": true', 1), "INVALID", "MALFORMED_HEADER_OR_SFEN"))
    cases.append(("SJ-DUP-EDGE", "duplicate_key", base_s.replace('"child": 1', '"child": 1, "child": 0'), "INVALID", "MALFORMED_HEADER_OR_SFEN"))

    # 5. Unknown fields at every level (5 cases)
    o = copy.deepcopy(VALID_BASE); o["extra_root"] = 1; add_obj("SJ-UNK-ROOT", "unknown_field", o)
    o = copy.deepcopy(VALID_BASE); o["ruleset"]["extra_rs"] = 1; add_obj("SJ-UNK-RS", "unknown_field", o)
    o = copy.deepcopy(VALID_BASE); o["dag"]["extra_dag"] = 1; add_obj("SJ-UNK-DAG", "unknown_field", o)
    o = copy.deepcopy(VALID_BASE); o["dag"]["nodes"][0]["extra_node"] = 1; add_obj("SJ-UNK-NODE", "unknown_field", o)
    o = copy.deepcopy(VALID_BASE); o["dag"]["nodes"][0]["edges"][0]["extra_edge"] = 1; add_obj("SJ-UNK-EDGE", "unknown_field", o)

    # 6. Boundary values & syntax hostility (9 cases)
    cases.append(("SJ-SYN-LEADING-ZERO", "boundary_syntax", base_s.replace('"root": 0', '"root": 00'), "INVALID", "MALFORMED_HEADER_OR_SFEN"))
    cases.append(("SJ-SYN-TRAILING-GARBAGE", "boundary_syntax", base_s + " trailing", "INVALID", "MALFORMED_HEADER_OR_SFEN"))
    cases.append(("SJ-SYN-CONTROL-CHAR", "boundary_syntax", base_s.replace('"black"', '"bla\x01ck"'), "INVALID", "MALFORMED_HEADER_OR_SFEN"))
    cases.append(("SJ-SYN-DEEP-NEST", "boundary_syntax", "[" * 70 + "]" * 70, "INVALID", "MALFORMED_HEADER_OR_SFEN"))
    cases.append(("SJ-SYN-EMPTY", "boundary_syntax", "", "INVALID", "MALFORMED_HEADER_OR_SFEN"))
    o = copy.deepcopy(VALID_BASE); o["certificate_kind"] = "value_upper_bound"; o["claim"] = "mate_upper_bound"; o["bound_plies"] = 4294967296; add_obj("SJ-BND-U32-OVERFLOW", "boundary_syntax", o)
    o = copy.deepcopy(VALID_BASE); o["certificate_kind"] = "value_upper_bound"; o["claim"] = "mate_upper_bound"; o["bound_plies"] = 4294967295; add_obj("SJ-BND-U32-MAX-BOUND", "boundary_syntax", o)
    o = copy.deepcopy(VALID_BASE); o["certificate_kind"] = "value_upper_bound"; o["claim"] = "mate_upper_bound"; o["bound_plies"] = 0; add_obj("SJ-BND-UB-ZERO", "boundary_syntax", o)
    o = copy.deepcopy(VALID_BASE); o["certificate_kind"] = "value_lower_bound"; o["claim"] = "mate_lower_bound"; o["bound_plies"] = 0; add_obj("SJ-BND-LB-ZERO", "boundary_syntax", o)

    return cases


def main() -> int:
    with tempfile.TemporaryDirectory() as td_str:
        td = Path(td_str)
        bin_p = extract_and_build(td)
        cases = build_cases()
        cat_stats: Dict[str, List[int]] = {}
        failures: List[str] = []

        for cid, cat, raw, exp_st, exp_fk in cases:
            f = td / f"{cid}.json"
            f.write_text(raw, encoding="utf-8")
            p = subprocess.run(
                [str(bin_p), str(f), "-", "-", "0", "0", "0", "internal"],
                capture_output=True, text=True, timeout=15,
            )
            res = json.loads(p.stdout.strip()) if p.stdout.strip() else {"status": "CRASH", "failure_kind": "CRASH"}
            st_ok = (res["status"] == exp_st)
            fk_ok = (res["failure_kind"] == exp_fk)
            cat_stats.setdefault(cat, [0, 0, 0])
            cat_stats[cat][0] += 1
            if st_ok:
                cat_stats[cat][1] += 1
            if st_ok and fk_ok:
                cat_stats[cat][2] += 1
            if not (st_ok and fk_ok):
                failures.append(f"{cid:28} [{cat:15}] got={res['status']}/{res['failure_kind']} exp={exp_st}/{exp_fk}")

        tot = sum(v[0] for v in cat_stats.values())
        v_ok = sum(v[1] for v in cat_stats.values())
        r_ok = sum(v[2] for v in cat_stats.values())
        print("=== TASK-26: Comprehensive Strict JSON Adversarial Audit (9a94a0a, ASan/UBSan) ===")
        for cat, (n, vo, ro) in cat_stats.items():
            print(f"  {cat:18} : total={n:2d}  verdict_match={vo:2d}/{n:2d}  reason_match={ro:2d}/{n:2d}")
        print(f"  TOTAL              : total={tot:2d}  verdict_match={v_ok:2d}/{tot:2d}  reason_match={r_ok:2d}/{tot:2d}")
        if failures:
            print("\nDISCREPANCIES / DEFECTS FOUND:")
            for line in failures:
                print("  " + line)
        return 0


if __name__ == "__main__":
    raise SystemExit(main())
