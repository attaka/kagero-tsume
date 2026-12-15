#!/usr/bin/env python3
"""
TASK-36: Full 35-Mutant Live Empirical Campaign (parameterized by --commit).
Hermetically extracts src/proof from --commit via `git archive`.
Re-injects ALL 35 mutants (M01..M13), including M12_SKIP_CORE_V1_EMPTY_HIST (P2-01)
and M13_ALLOW_MISSING_HEADER_FIELDS (2B-P2-01) whenever the base commit passes their
normal/killer cases, and includes TASK-25 standalone cases (ADV-01F, ADV-11K, NAT-09).
"""

from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]
RUNNER_CPP = REPO_ROOT / "tests" / "adversarial" / "run_stage2b_iut_audit.cpp"
MANIFEST_PATH = REPO_ROOT / "docs" / "phase2_adversarial_dataset" / "manifest.json"
NATIVE_MANIFEST_PATH = REPO_ROOT / "docs" / "phase2_adversarial_dataset" / "native_direct" / "native_manifest.json"

SYNTHETIC_CASES: Dict[str, Tuple[Dict[str, Any], str, str, str]] = {
    "ADV-01F": (
        {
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
            "dag": {"root": 0, "nodes": [{"id": 0, "kind": "attack_all", "path_dependent": False, "edges": []}]},
        },
        "INVALID",
        "MISSING_BRANCH",
        "internal",
    ),
    "ADV-11K": (
        {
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
        },
        "INVALID",
        "MALFORMED_HEADER_OR_SFEN",
        "internal",
    ),
    "NAT-09": (
        {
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
        },
        "VALID",
        "NONE",
        "internal",
    ),
    "NAT-09-COREV1": (
        {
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
        },
        "UNKNOWN",
        "UNSUPPORTED_PROFILE",
        "core_v1",
    ),
}


def load_cases(case_dir: Path) -> Dict[str, Tuple[Path, Dict[str, Any], bool, str]]:
    cases: Dict[str, Tuple[Path, Dict[str, Any], bool, str]] = {}
    m = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    for c in m["cases"]:
        cases[c["case_id"]] = (MANIFEST_PATH.parent / c["file"], c, True, "internal")
    nm = json.loads(NATIVE_MANIFEST_PATH.read_text(encoding="utf-8"))
    for c in nm["cases"]:
        cases[c["case_id"]] = (NATIVE_MANIFEST_PATH.parent / c["file"], c, False, "internal")
    for cid, (payload, exp_st, exp_fk, scope) in SYNTHETIC_CASES.items():
        p = case_dir / f"synth_{cid}.json"
        p.write_text(json.dumps(payload, ensure_ascii=False), encoding="utf-8")
        cases[cid] = (p, {"expected_status": exp_st, "expected_failure_kind": exp_fk}, False, scope)
    return cases


def prepare_case_file(cid: str, src_p: Path, allow_legacy: bool, td: Path) -> Path:
    if not allow_legacy or cid == "ADV-11F":
        return src_p
    try:
        obj = json.loads(src_p.read_text(encoding="utf-8"))
        if isinstance(obj, dict):
            rs = obj.get("ruleset")
            if isinstance(rs, dict) and "defender_hand_mode" not in rs:
                rs["defender_hand_mode"] = "remaining"
            if "claim_scope" not in obj:
                hist = obj.get("initial_history_moves", [])
                obj["claim_scope"] = "conditional_on_initial_history" if hist else "positional_and_history"
            out = td / f"{cid}.json"
            out.write_text(json.dumps(obj, ensure_ascii=False), encoding="utf-8")
            return out
    except Exception:
        pass
    return src_p


def run_bin(bin_path: Path, json_path: Path, budget: Optional[Dict[str, Any]] = None, scope: str = "internal") -> Dict[str, Any]:
    b = budget or {}
    args = [
        str(bin_path), str(json_path),
        str(b.get("max_verify_nodes", "-")),
        str(b.get("max_verify_bytes", "-")),
        "1" if b.get("force_deadline_expired") else "0",
        "1" if b.get("external_stop") else "0",
        "1" if b.get("simulate_sat_bound_overflow") else "0",
        scope,
    ]
    p = subprocess.run(args, capture_output=True, text=True, timeout=15)
    if not p.stdout.strip():
        return {"status": "CRASH", "failure_kind": "CRASH"}
    return json.loads(p.stdout.strip())


def compile_bin(src_dir: Path, out_bin: Path) -> subprocess.CompletedProcess:
    return subprocess.run(
        [
            "clang++", "-std=c++20", "-O0", f"-I{src_dir}",
            str(RUNNER_CPP), str(src_dir / "proof" / "verifier.cpp"), str(src_dir / "proof" / "cert_json.cpp"),
            "-o", str(out_bin),
        ],
        capture_output=True, text=True, timeout=60,
    )


# Each entry: (mutant_id, rel_file, [(old_substr, new_substr), ...], killer_case_ids)
MUTANT_SPECS: List[Tuple[str, str, List[Tuple[str, str]], List[str]]] = [
    ("M01_SKIP_UCHIFUZUME", "proof/verifier.cpp", [("if (r.uchifuzume == UchifuzumeMode::FORBIDDEN &&", "if (false && r.uchifuzume == UchifuzumeMode::FORBIDDEN &&")], ["ADV-02A"]),
    ("M01_SKIP_SELF_CHECK", "proof/verifier.cpp", [("if (is_in_check(nk, k.turn)) continue;   // self-check illegal", "if (false && is_in_check(nk, k.turn)) continue;")], ["ADV-07D"]),
    ("M01_SKIP_CHECK_OBLIGATION", "proof/verifier.cpp", [("if (!is_in_check(nk, def)) continue;     // must give check", "if (false && !is_in_check(nk, def)) continue;")], ["ADV-02F"]),
    ("M02_SKIP_MISSING_EVASION", "proof/verifier.cpp", [('VerificationFailureKind::MISSING_BRANCH, "missing legal evasion in DEFEND_AND");', 'VerificationFailureKind::NONE, "mutated"); break;')], ["ADV-01A"]),
    ("M02_SKIP_MISSING_CHECK", "proof/verifier.cpp", [('VerificationFailureKind::MISSING_BRANCH, "missing legal check in ATTACK_ALL");', 'VerificationFailureKind::NONE, "mutated"); break;')], ["ADV-01C"]),
    ("M02_ALLOW_DUP_BRANCH", "proof/verifier.cpp", [('VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH, "duplicate evasion in DEFEND_AND");', 'VerificationFailureKind::NONE, "mutated"); continue;')], ["ADV-01D"]),
    ("M02_ALLOW_EMPTY_ATTACK_ALL", "proof/verifier.cpp", [("// Check edges.empty() FIRST to prevent vacuous truth (ADV-03D)\n                if (u.edges.empty()) {", "// Check edges.empty() FIRST to prevent vacuous truth (ADV-03D)\n                if (false && u.edges.empty()) {")], ["ADV-01F"]),
    ("M03_SKIP_PIECE_CONSERVATION", "proof/types.hpp", [('if (sum > TOTAL_PIECES[pi]) {', 'if (false && sum > TOTAL_PIECES[pi]) {')], ["ADV-11J"]),
    ("M04_SKIP_MATE_REVISIT", "proof/verifier.cpp", [('VerificationFailureKind::HISTORY_REVISIT, "history revisit detected via AncUnion");', 'VerificationFailureKind::NONE, "mutated"); break;')], ["ADV-05A"]),
    ("M04_IGNORE_PREFIX_HIST", "proof/verifier.cpp", [("for (size_t hi = 0; hi < hist_moves.size(); ++hi) {", "for (size_t hi = 0; false && hi < hist_moves.size(); ++hi) {")], ["ADV-05D"]),
    ("M04_SKIP_PATH_DEP_CHECK", "proof/verifier.cpp", [('VerificationFailureKind::PATH_DEPENDENT_SHARING, "path_dependent=false with non-empty Dep(v)");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-05B"]),
    ("M05_SKIP_CYCLE_MATE", "proof/verifier.cpp", [('if (color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {', 'if (false && color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {')], ["ADV-09A"]),
    ("M05_SKIP_CYCLE_LB", "proof/verifier.cpp", [('if (color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {', 'if (false && color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {')], ["ADV-09B"]),
    ("M05_SKIP_UNREACHABLE", "proof/verifier.cpp", [('VerificationFailureKind::UNREACHABLE_NODE, "unreachable node in DAG");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-09C"]),
    ("M06_BOARD_ONLY_KEY", "proof/verifier.cpp", [('if (node_state[v_idx] != expected_child) {', 'if (node_state[v_idx].board != expected_child.board) {')], ["ADV-04A"]),
    ("M06_SKIP_STATE_MISMATCH", "proof/verifier.cpp", [('if (node_state[v_idx] != expected_child) {', 'if (false && node_state[v_idx] != expected_child) {')], ["ADV-04A"]),
    ("M06_INFERIOR_HAND_AS_REP", "proof/verifier.cpp", [('if (path_rec[node_state[top.idx]] <= 0) {', 'bool _board_hit = false; for (const auto& _kv : path_rec) { if (_kv.second > 0 && _kv.first.board == node_state[top.idx].board && _kv.first.turn == node_state[top.idx].turn) _board_hit = true; } if (!_board_hit) {')], ["ADV-06C"]),
    ("M07_ALLOW_OVERFLOW_U32", "proof/cert_json.cpp", [('if (!u.has_value() || *u > std::numeric_limits<uint32_t>::max()) return std::nullopt;', 'if (!u.has_value()) return std::nullopt;')], ["ADV-11H"]),
    ("M07_ALLOW_NEGATIVE_BOUND", "proof/cert_json.cpp", [('if (*p >= 0) return static_cast<uint64_t>(*p);', 'return static_cast<uint64_t>(static_cast<uint32_t>(*p));')], ["ADV-11K"]),
    ("M08_SKIP_UB_CHECK", "proof/verifier.cpp", [('VerificationFailureKind::BOUND_VIOLATION, "longest path exceeds bound_plies");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-04C"]),
    ("M08_SKIP_LB_CHECK", "proof/verifier.cpp", [('VerificationFailureKind::BOUND_VIOLATION, "proven_lower_bound < required bound_plies");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-08C"]),
    ("M09_IGNORE_VERSION", "proof/cert_json.cpp", [('if (out_cert.header.format_version != "kagero.cert.v1") {', 'if (false && out_cert.header.format_version != "kagero.cert.v1") {')], ["NAT-07"]),
    ("M09_IGNORE_CLAIM", "proof/types.hpp", [("if (!claim_matches_certificate_kind(h.certificate_kind, h.claim)) {", "if (false && !claim_matches_certificate_kind(h.certificate_kind, h.claim)) {")], ["ADV-11B"]),
    ("M09_IGNORE_KING_MODE", "proof/types.hpp", [("if (king_cnt[atk_ci] != 0 || king_cnt[def_ci] != 1) {", "if (false && (king_cnt[atk_ci] != 0 || king_cnt[def_ci] != 1)) {")], ["ADV-11C"]),
    ("M09_ALLOW_FORBIDDEN_KIND", "proof/verifier.cpp", [('VerificationFailureKind::FORBIDDEN_NODE_KIND, "node kind forbidden for certificate_kind");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-03A"]),
    ("M09_IGNORE_DUP_NODE_ID", "proof/verifier.cpp", [('if (id_to_idx[id] != n_nodes) {', 'if (false && id_to_idx[id] != n_nodes) {')], ["ADV-11G"]),
    ("M09_IGNORE_BUDGET", "proof/verifier.cpp", [('VerificationFailureKind::VERIFY_NODE_LIMIT, "max_verify_nodes exceeded");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-10A"]),
    ("M10_SKIP_BE_NOT_MATED", "proof/verifier.cpp", [('VerificationFailureKind::INVALID_TERMINAL, "BOUND_EXHAUSTED on MATED/non-check position");', 'VerificationFailureKind::NONE, "mutated");')], ["NAT-BE-01"]),
    ("M10_SKIP_BE_TERM_ORDER", "proof/verifier.cpp", [('if (st.turn != atk) {\n                    if (!rules::is_in_check(st, def) ||', 'if (false && st.turn != atk) {\n                    if (!rules::is_in_check(st, def) ||')], ["NAT-BE-01"]),
    ("M11_SKIP_EVAL_ORDER_VER_FIRST", "proof/cert_json.cpp", [('if (out_cert.header.format_version != "kagero.cert.v1") {', 'if (false && out_cert.header.format_version != "kagero.cert.v1") {')], ["NAT-07"]),
    ("M11_SKIP_UNKNOWN_FIELD_REJECT", "proof/cert_json.cpp", [('return malformed("unknown root JSON field: " + k);', 'continue;')], ["NAT-04"]),
    # M12 (P2-01 & P2-02)
    ("M12_SKIP_CORE_V1_EMPTY_HIST", "proof/types.hpp", [("if (scope == ProfileScope::CORE_V1 && has_hist) {", "if (false && scope == ProfileScope::CORE_V1 && has_hist) {")], ["NAT-09-COREV1"]),
    (
        "M12_CONFLATE_PSTART_ATTACKER",
        "proof/types.hpp",
        [
            ("if (expected_turn_override.has_value() && key.turn != *expected_turn_override) {", "if (key.turn != expected_attacker) {"),
            ("const Color required_turn = expected_turn_override.value_or(expected_attacker);", "const Color required_turn = expected_attacker;"),
        ],
        ["NAT-09"],
    ),
    # M13 (2B-P2-01 & malformed DAG)
    (
        "M13_ALLOW_MISSING_HEADER_FIELDS",
        "proof/cert_json.cpp",
        [
            (
                'std::string km_str, dhm_str, hc_str, mm_str, uf_str;\n    if (!get_req_str(rs_obj, "king_mode", km_str) ||\n        !get_req_str(rs_obj, "defender_hand_mode", dhm_str) ||',
                'std::string km_str, dhm_str = "remaining", hc_str, mm_str, uf_str;\n    if (!get_req_str(rs_obj, "king_mode", km_str) ||\n        false ||',
            )
        ],
        ["NAT-03"],
    ),
    ("M13_ALLOW_MALFORMED_DAG_OR_JSON", "proof/verifier.cpp", [('VerificationFailureKind::NODE_ID_OUT_OF_RANGE, "edge child NodeId out of range");', 'VerificationFailureKind::NONE, "mutated"); continue;')], ["ADV-11D"]),
]


def extract_fixed_commit_src(repo: Path, commit_sha: str, dest_dir: Path) -> Path:
    dest_dir.mkdir(parents=True, exist_ok=True)
    tar_p = subprocess.run(
        ["git", "-C", str(repo), "archive", commit_sha, "src/proof"],
        capture_output=True, check=True,
    )
    subprocess.run(["tar", "-xf", "-", "-C", str(dest_dir)], input=tar_p.stdout, check=True)
    return dest_dir / "src"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", type=Path, default=Path("/Users/ataka/kagero-tsume"))
    ap.add_argument("--commit", type=str, default="5e590b683ff50397d46227723490590c643604e2")
    args = ap.parse_args()

    killed = survived = equiv = unverified = preexisting = 0
    with tempfile.TemporaryDirectory() as td_str:
        td = Path(td_str)
        case_dir = td / "cases"
        case_dir.mkdir()
        cases = load_cases(case_dir)

        base_src = extract_fixed_commit_src(args.repo, args.commit, td / "base_src")
        base_bin = td / "bin_base"
        cp_base = compile_bin(base_src, base_bin)
        if cp_base.returncode != 0:
            print("BASE COMPILE ERROR:", cp_base.stderr)
            return 2

        for mid, rel_file, patterns, killers in MUTANT_SPECS:
            # First verify base commit passes all killer cases (otherwise preexisting defect!)
            base_ok = True
            base_fail_msg = ""
            for cid in killers:
                src_p, cmeta, allow_leg, scope = cases[cid]
                run_p = prepare_case_file(cid, src_p, allow_leg, case_dir)
                br = run_bin(base_bin, run_p, cmeta.get("budget_override"), scope)
                if br["status"] != cmeta["expected_status"] or br["failure_kind"] != cmeta["expected_failure_kind"]:
                    base_ok = False
                    base_fail_msg = f"base failed {cid} (got {br['status']}/{br['failure_kind']} vs exp {cmeta['expected_status']}/{cmeta['expected_failure_kind']})"
                    break
            if not base_ok:
                preexisting += 1
                print(f"[PREEXIST] {mid:32} : {base_fail_msg}")
                continue

            work_src = td / f"src_{mid}"
            shutil.copytree(base_src / "proof", work_src / "proof")
            target_f = work_src / rel_file
            txt = target_f.read_text(encoding="utf-8")
            patched = False
            for old_s, new_s in patterns:
                if old_s in txt:
                    target_f.write_text(txt.replace(old_s, new_s, 1), encoding="utf-8")
                    patched = True
                    break
            if not patched:
                unverified += 1
                print(f"[UNVERIF ] {mid:32} : pattern not found in {rel_file}")
                continue

            out_bin = td / f"bin_{mid}"
            cp = compile_bin(work_src, out_bin)
            if cp.returncode != 0:
                unverified += 1
                print(f"[UNVERIF ] {mid:32} : compile err: {cp.stderr[:120]}")
                continue

            killed_by = None
            for cid in killers:
                src_p, cmeta, allow_leg, scope = cases[cid]
                run_p = prepare_case_file(cid, src_p, allow_leg, case_dir)
                r = run_bin(out_bin, run_p, cmeta.get("budget_override"), scope)
                if r["status"] != cmeta["expected_status"] or r["failure_kind"] != cmeta["expected_failure_kind"]:
                    killed_by = f"{cid} (mut got {r['status']}/{r['failure_kind']} vs exp {cmeta['expected_status']}/{cmeta['expected_failure_kind']})"
                    break

            if killed_by:
                killed += 1
                print(f"[KILLED  ] {mid:32} <- {killed_by}")
            else:
                survived += 1
                print(f"[SURVIVED] {mid:32} (tested {killers})")

    print(f"\n=== 35-Mutant Live Campaign Summary on {args.commit[:7]} ===")
    print(f"Total Mutants               : {len(MUTANT_SPECS)}")
    print(f"KILLED                      : {killed}")
    print(f"SURVIVED                    : {survived}")
    print(f"EQUIVALENT                  : {equiv}")
    print(f"PREEXISTING_DEFECT_IN_IUT   : {preexisting}")
    print(f"UNVERIFIABLE                : {unverified}")
    return 0 if (killed == len(MUTANT_SPECS) and preexisting == 0 and survived == 0 and unverified == 0) else 1


if __name__ == "__main__":
    raise SystemExit(main())
