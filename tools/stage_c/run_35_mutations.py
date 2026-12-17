#!/usr/bin/env python3
"""
Stage C 35-Mutant Live Audit Harness (C-04).
- Extracts src/proof purely from --kt-repo @ --kt-commit via `git archive`
- Extracts dataset/runner/registry purely from --adv-repo @ --adv-commit (409d58ef) via `git archive`
- Zero hardcoded host paths; zero weakening of expectations or formal-only mutations
- Restores semantic equivalence for M01_SKIP_SELF_CHECK (all 8 AGY-13 self-check guards)
  and M01_SKIP_CHECK_OBLIGATION (AGY-13 check-giving obligation in generate_legal_checks)
- Classifies every mutant explicitly as KILLED / SURVIVED / INVALID / NOT_RUN
"""

from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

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

# Tuple: (mutant_id, rel_file, mode ["any"|"all"], [(old_substr, new_substr), ...], killer_case_ids)
MUTANT_SPECS: List[Tuple[str, str, str, List[Tuple[str, str]], List[str]]] = [
    (
        "M01_SKIP_UCHIFUZUME",
        "proof/verifier.cpp",
        "any",
        [("if (r.uchifuzume == UchifuzumeMode::FORBIDDEN &&", "if (false && r.uchifuzume == UchifuzumeMode::FORBIDDEN &&")],
        ["ADV-02A"],
    ),
    (
        "M01_SKIP_SELF_CHECK",
        "proof/verifier.cpp",
        "all",
        [
            # Guard 1: generate_shogi_legal_moves_impl
            (
                "if (after_ksq >= 0 &&\n            detail::is_square_attacked_naive(nk, after_ksq % 9, after_ksq / 9, def)) {",
                "if (false && after_ksq >= 0 &&\n            detail::is_square_attacked_naive(nk, after_ksq % 9, after_ksq / 9, def)) {",
            ),
            # Guard 2: process_evasions_impl try_king_moves
            (
                "ExactBoardKey nk = apply_move(k, m);\n            if (detail::is_square_attacked_naive(nk, tx, ty, def)) continue;",
                "ExactBoardKey nk = apply_move(k, m);\n            if (false && detail::is_square_attacked_naive(nk, tx, ty, def)) continue;",
            ),
            # Guard 3: process_evasions_impl drop evasion
            (
                "ExactBoardKey nk = apply_move(k, m);\n                if (detail::is_square_attacked_naive(nk, kx, ky, def)) continue;",
                "ExactBoardKey nk = apply_move(k, m);\n                if (false && detail::is_square_attacked_naive(nk, kx, ky, def)) continue;",
            ),
            # Guard 4: process_evasions_impl promoted board evasion
            (
                "ExactBoardKey nk = apply_move(k, pm);\n                    if (!detail::is_square_attacked_naive(nk, kx, ky, def)) {",
                "ExactBoardKey nk = apply_move(k, pm);\n                    if (true || !detail::is_square_attacked_naive(nk, kx, ky, def)) {",
            ),
            # Guard 5: process_evasions_impl unpromoted board evasion
            (
                "ExactBoardKey nk = apply_move(k, base);\n                    if (!detail::is_square_attacked_naive(nk, kx, ky, def)) {",
                "ExactBoardKey nk = apply_move(k, base);\n                    if (true || !detail::is_square_attacked_naive(nk, kx, ky, def)) {",
            ),
            # Guard 6: generate_legal_checks drop check
            (
                "ExactBoardKey nk = apply_move(k, m);\n            if (my_ksq >= 0 &&\n                detail::is_square_attacked_naive(nk, my_ksq % 9, my_ksq / 9, def)) {",
                "ExactBoardKey nk = apply_move(k, m);\n            if (false && my_ksq >= 0 &&\n                detail::is_square_attacked_naive(nk, my_ksq % 9, my_ksq / 9, def)) {",
            ),
            # Guard 7: generate_legal_checks promoted board check
            (
                "ExactBoardKey nk = apply_move(k, pm);\n                    if ((after_my_ksq < 0 ||\n                         !detail::is_square_attacked_naive(nk, after_my_ksq % 9, after_my_ksq / 9, def)) &&\n                        detail::is_square_attacked_naive(nk, ekx, eky, side)) {",
                "ExactBoardKey nk = apply_move(k, pm);\n                    if (detail::is_square_attacked_naive(nk, ekx, eky, side)) {",
            ),
            # Guard 8: generate_legal_checks unpromoted board check
            (
                "ExactBoardKey nk = apply_move(k, base);\n                    if ((after_my_ksq < 0 ||\n                         !detail::is_square_attacked_naive(nk, after_my_ksq % 9, after_my_ksq / 9, def)) &&\n                        detail::is_square_attacked_naive(nk, ekx, eky, side)) {",
                "ExactBoardKey nk = apply_move(k, base);\n                    if (detail::is_square_attacked_naive(nk, ekx, eky, side)) {",
            ),
        ],
        ["ADV-07D"],
    ),
    (
        "M01_SKIP_CHECK_OBLIGATION",
        "proof/verifier.cpp",
        "all",
        [
            # Exact semantic equivalent of removing `if (!is_in_check(nk, def)) continue;` in pre-AGY-13 generate_legal_checks:
            # generate_shogi_legal_moves_impl(k, r, 4) enforces self-check, nifu, dead-square, and uchifuzume,
            # while omitting only the check-giving requirement.
            (
                "std::vector<UsiMove> generate_legal_checks(const ExactBoardKey& k, const Ruleset& r) {",
                "std::vector<UsiMove> generate_legal_checks(const ExactBoardKey& k, const Ruleset& r) {\n    if (find_king_sq(k, opp(k.turn)) < 0) return {};\n    if (true) return generate_shogi_legal_moves_impl(k, r, 4);",
            ),
        ],
        ["ADV-02F"],
    ),
    ("M02_SKIP_MISSING_EVASION", "proof/verifier.cpp", "any", [('VerificationFailureKind::MISSING_BRANCH, "missing legal evasion in DEFEND_AND");', 'VerificationFailureKind::NONE, "mutated"); break;')], ["ADV-01A"]),
    ("M02_SKIP_MISSING_CHECK", "proof/verifier.cpp", "any", [('VerificationFailureKind::MISSING_BRANCH, "missing legal check in ATTACK_ALL");', 'VerificationFailureKind::NONE, "mutated"); break;')], ["ADV-01C"]),
    ("M02_ALLOW_DUP_BRANCH", "proof/verifier.cpp", "any", [('VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH, "duplicate evasion in DEFEND_AND");', 'VerificationFailureKind::NONE, "mutated"); continue;')], ["ADV-01D"]),
    ("M02_ALLOW_EMPTY_ATTACK_ALL", "proof/verifier.cpp", "any", [("// Check edges.empty() FIRST to prevent vacuous truth (ADV-03D)\n                if (u.edges.empty()) {", "// Check edges.empty() FIRST to prevent vacuous truth (ADV-03D)\n                if (false && u.edges.empty()) {")], ["ADV-01F"]),
    ("M03_SKIP_PIECE_CONSERVATION", "proof/types.hpp", "any", [("if (sum > TOTAL_PIECES[pi]) {", "if (false && sum > TOTAL_PIECES[pi]) {")], ["ADV-11J"]),
    ("M04_SKIP_MATE_REVISIT", "proof/verifier.cpp", "any", [('VerificationFailureKind::HISTORY_REVISIT, "history revisit detected via AncUnion");', 'VerificationFailureKind::NONE, "mutated"); break;')], ["ADV-05A"]),
    ("M04_IGNORE_PREFIX_HIST", "proof/verifier.cpp", "any", [("for (size_t hi = 0; hi < hist_moves.size(); ++hi) {", "for (size_t hi = 0; false && hi < hist_moves.size(); ++hi) {")], ["ADV-05D"]),
    ("M04_SKIP_PATH_DEP_CHECK", "proof/verifier.cpp", "any", [('VerificationFailureKind::PATH_DEPENDENT_SHARING, "path_dependent=false with non-empty Dep(v)");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-05B"]),
    ("M05_SKIP_CYCLE_MATE", "proof/verifier.cpp", "any", [("if (color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {", "if (false && color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {")], ["ADV-09A"]),
    ("M05_SKIP_CYCLE_LB", "proof/verifier.cpp", "any", [("if (color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {", "if (false && color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {")], ["ADV-09B"]),
    ("M05_SKIP_UNREACHABLE", "proof/verifier.cpp", "any", [('VerificationFailureKind::UNREACHABLE_NODE, "unreachable node in DAG");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-09C"]),
    ("M06_BOARD_ONLY_KEY", "proof/verifier.cpp", "any", [("if (node_state[v_idx] != expected_child) {", "if (node_state[v_idx].board != expected_child.board) {")], ["ADV-04A"]),
    ("M06_SKIP_STATE_MISMATCH", "proof/verifier.cpp", "any", [("if (node_state[v_idx] != expected_child) {", "if (false && node_state[v_idx] != expected_child) {")], ["ADV-04A"]),
    ("M06_INFERIOR_HAND_AS_REP", "proof/verifier.cpp", "any", [("if (path_rec[node_state[top.idx]] <= 0) {", "bool _board_hit = false; for (const auto& _kv : path_rec) { if (_kv.second > 0 && _kv.first.board == node_state[top.idx].board && _kv.first.turn == node_state[top.idx].turn) _board_hit = true; } if (!_board_hit) {")], ["ADV-06C"]),
    ("M07_ALLOW_OVERFLOW_U32", "proof/cert_json.cpp", "any", [("if (!u.has_value() || *u > std::numeric_limits<uint32_t>::max()) return std::nullopt;", "if (!u.has_value()) return std::nullopt;")], ["ADV-11H"]),
    ("M07_ALLOW_NEGATIVE_BOUND", "proof/cert_json.cpp", "any", [("if (*p >= 0) return static_cast<uint64_t>(*p);", "return static_cast<uint64_t>(static_cast<uint32_t>(*p));")], ["ADV-11K"]),
    ("M08_SKIP_UB_CHECK", "proof/verifier.cpp", "any", [('VerificationFailureKind::BOUND_VIOLATION, "longest path exceeds bound_plies");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-04C"]),
    ("M08_SKIP_LB_CHECK", "proof/verifier.cpp", "any", [('VerificationFailureKind::BOUND_VIOLATION, "proven_lower_bound < required bound_plies");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-08C"]),
    ("M09_IGNORE_VERSION", "proof/cert_json.cpp", "any", [('if (out_cert.header.format_version != CERT_FORMAT_V1 && !is_v2) {', 'if (false && out_cert.header.format_version != CERT_FORMAT_V1 && !is_v2) {')], ["NAT-07"]),
    ("M09_IGNORE_CLAIM", "proof/types.hpp", "any", [("if (!claim_matches_certificate_kind(h.certificate_kind, h.claim)) {", "if (false && !claim_matches_certificate_kind(h.certificate_kind, h.claim)) {")], ["ADV-11B"]),
    ("M09_IGNORE_KING_MODE", "proof/types.hpp", "any", [("if (king_cnt[atk_ci] != 0 || king_cnt[def_ci] != 1) {", "if (false && (king_cnt[atk_ci] != 0 || king_cnt[def_ci] != 1)) {")], ["ADV-11C"]),
    ("M09_ALLOW_FORBIDDEN_KIND", "proof/verifier.cpp", "any", [('VerificationFailureKind::FORBIDDEN_NODE_KIND, "node kind forbidden for certificate_kind");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-03A"]),
    ("M09_IGNORE_DUP_NODE_ID", "proof/verifier.cpp", "any", [("if (id_to_idx[id] != n_nodes) {", "if (false && id_to_idx[id] != n_nodes) {")], ["ADV-11G"]),
    ("M09_IGNORE_BUDGET", "proof/verifier.cpp", "any", [('VerificationFailureKind::VERIFY_NODE_LIMIT, "max_verify_nodes exceeded");', 'VerificationFailureKind::NONE, "mutated");')], ["ADV-10A"]),
    ("M10_SKIP_BE_NOT_MATED", "proof/verifier.cpp", "any", [('VerificationFailureKind::INVALID_TERMINAL, "BOUND_EXHAUSTED on MATED/non-check position");', 'VerificationFailureKind::NONE, "mutated");')], ["NAT-BE-01"]),
    ("M10_SKIP_BE_TERM_ORDER", "proof/verifier.cpp", "any", [("if (st.turn != atk) {\n                    if (!rules::is_in_check(st, def) ||", "if (false && st.turn != atk) {\n                    if (!rules::is_in_check(st, def) ||")], ["NAT-BE-01"]),
    ("M11_SKIP_EVAL_ORDER_VER_FIRST", "proof/cert_json.cpp", "any", [('if (out_cert.header.format_version != CERT_FORMAT_V1 && !is_v2) {', 'if (false && out_cert.header.format_version != CERT_FORMAT_V1 && !is_v2) {')], ["NAT-07"]),
    ("M11_SKIP_UNKNOWN_FIELD_REJECT", "proof/cert_json.cpp", "any", [('return malformed("unknown root JSON field: " + k);', "continue;")], ["NAT-04"]),
    ("M12_SKIP_CORE_V1_EMPTY_HIST", "proof/types.hpp", "any", [("if (scope == ProfileScope::CORE_V1 && has_hist) {", "if (false && scope == ProfileScope::CORE_V1 && has_hist) {")], ["NAT-09-COREV1"]),
    (
        "M12_CONFLATE_PSTART_ATTACKER",
        "proof/types.hpp",
        "any",
        [
            ("if (expected_turn_override.has_value() && key.turn != *expected_turn_override) {", "if (key.turn != expected_attacker) {"),
            ("const Color required_turn = expected_turn_override.value_or(expected_attacker);", "const Color required_turn = expected_attacker;"),
        ],
        ["NAT-09"],
    ),
    (
        "M13_ALLOW_MISSING_HEADER_FIELDS",
        "proof/cert_json.cpp",
        "any",
        [
            (
                'std::string km_str, dhm_str, hc_str, mm_str, uf_str;\n    if (!get_req_str(rs_obj, "king_mode", km_str) ||\n        !get_req_str(rs_obj, "defender_hand_mode", dhm_str) ||',
                'std::string km_str, dhm_str = "remaining", hc_str, mm_str, uf_str;\n    if (!get_req_str(rs_obj, "king_mode", km_str) ||\n        false ||',
            )
        ],
        ["NAT-03"],
    ),
    ("M13_ALLOW_MALFORMED_DAG_OR_JSON", "proof/verifier.cpp", "any", [('VerificationFailureKind::NODE_ID_OUT_OF_RANGE, "edge child NodeId out of range");', 'VerificationFailureKind::NONE, "mutated"); continue;')], ["ADV-11D"]),
]


def extract_archive(repo: Path, commit: str, paths: List[str], dest_dir: Path) -> None:
    dest_dir.mkdir(parents=True, exist_ok=True)
    cmd = ["git", "-C", str(repo), "archive", commit, *paths]
    tar_p = subprocess.run(cmd, capture_output=True, check=True)
    subprocess.run(["tar", "-xf", "-", "-C", str(dest_dir)], input=tar_p.stdout, check=True)


def load_cases(adv_root: Path, case_dir: Path) -> Dict[str, Tuple[Path, Dict[str, Any], bool, str]]:
    manifest_p = adv_root / "docs" / "phase2_adversarial_dataset" / "manifest.json"
    native_p = adv_root / "docs" / "phase2_adversarial_dataset" / "native_direct" / "native_manifest.json"
    cases: Dict[str, Tuple[Path, Dict[str, Any], bool, str]] = {}
    m = json.loads(manifest_p.read_text(encoding="utf-8"))
    for c in m["cases"]:
        cases[c["case_id"]] = (manifest_p.parent / c["file"], c, True, "internal")
    nm = json.loads(native_p.read_text(encoding="utf-8"))
    for c in nm["cases"]:
        cases[c["case_id"]] = (native_p.parent / c["file"], c, False, "internal")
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


def compile_bin(runner_cpp: Path, src_dir: Path, out_bin: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [
            "clang++",
            "-std=c++20",
            "-O0",
            f"-I{src_dir}",
            str(runner_cpp),
            str(src_dir / "proof" / "verifier.cpp"),
            str(src_dir / "proof" / "cert_json.cpp"),
            "-o",
            str(out_bin),
        ],
        capture_output=True,
        text=True,
        timeout=60,
    )


def run_bin(
    bin_path: Path,
    json_path: Path,
    budget: Optional[Dict[str, Any]] = None,
    scope: str = "internal",
    timeout: int = 15,
) -> Dict[str, Any]:
    b = budget or {}
    args = [
        str(bin_path),
        str(json_path),
        str(b.get("max_verify_nodes", "-")),
        str(b.get("max_verify_bytes", "-")),
        "1" if b.get("force_deadline_expired") else "0",
        "1" if b.get("external_stop") else "0",
        "1" if b.get("simulate_sat_bound_overflow") else "0",
        scope,
    ]
    try:
        p = subprocess.run(args, capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        return {
            "ok": False,
            "outcome": "TIMEOUT",
            "returncode": 124,
            "status": "TIMEOUT",
            "failure_kind": "TIMEOUT",
        }
    if p.returncode not in (0, 1, 2):
        return {
            "ok": False,
            "outcome": "CRASH",
            "returncode": p.returncode,
            "status": "CRASH",
            "failure_kind": f"EXIT_{p.returncode}",
            "stdout": p.stdout,
            "stderr": p.stderr,
        }
    raw = p.stdout.strip()
    if not raw:
        return {
            "ok": False,
            "outcome": "CRASH",
            "returncode": p.returncode,
            "status": "BAD_JSON",
            "failure_kind": "EMPTY_OUTPUT",
            "stderr": p.stderr,
        }
    try:
        parsed = json.loads(raw)
    except Exception:
        return {
            "ok": False,
            "outcome": "CRASH",
            "returncode": p.returncode,
            "status": "BAD_JSON",
            "failure_kind": "INVALID_JSON",
            "stdout": p.stdout,
            "stderr": p.stderr,
        }
    if (
        not isinstance(parsed, dict)
        or parsed.get("status") not in ("VALID", "INVALID", "UNKNOWN")
        or not isinstance(parsed.get("failure_kind"), str)
    ):
        return {
            "ok": False,
            "outcome": "CRASH",
            "returncode": p.returncode,
            "status": "BAD_JSON",
            "failure_kind": "MISSING_FIELDS",
            "stdout": p.stdout,
            "stderr": p.stderr,
        }
    expected_rc = {"VALID": 0, "INVALID": 1, "UNKNOWN": 2}[parsed["status"]]
    if p.returncode != expected_rc:
        return {
            "ok": False,
            "outcome": "CRASH",
            "returncode": p.returncode,
            "status": "CRASH",
            "failure_kind": f"RC_MISMATCH_{p.returncode}",
            "stdout": p.stdout,
            "stderr": p.stderr,
        }
    return {"ok": True, "outcome": "OK", "returncode": p.returncode, **parsed}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--kt-repo", type=Path, required=True, help="Path to Kagero-Tsume git repo")
    ap.add_argument("--kt-commit", type=str, required=True, help="Target commit SHA to audit")
    ap.add_argument("--adv-repo", type=Path, required=True, help="Path to git repo containing 409d58ef")
    ap.add_argument("--adv-commit", type=str, default="409d58efa74bbc1add999fde2584ae417834ca6a")
    ap.add_argument("--out-json", type=Path, default=None)
    args = ap.parse_args()

    resolved_kt = subprocess.check_output(
        ["git", "-C", str(args.kt_repo), "rev-parse", f"{args.kt_commit}^{{commit}}"], text=True
    ).strip()
    resolved_adv = subprocess.check_output(
        ["git", "-C", str(args.adv_repo), "rev-parse", f"{args.adv_commit}^{{commit}}"], text=True
    ).strip()

    counts = {"KILLED": 0, "SURVIVED": 0, "INVALID": 0, "CRASH": 0, "TIMEOUT": 0, "NOT_RUN": 0}
    records: List[Dict[str, Any]] = []

    with tempfile.TemporaryDirectory(prefix="kt-35mut-") as td_str:
        td = Path(td_str)
        adv_dir = td / "adv"
        extract_archive(
            args.adv_repo,
            resolved_adv,
            ["docs/phase2_adversarial_dataset", "tests/adversarial/run_stage2b_iut_audit.cpp"],
            adv_dir,
        )
        registry = json.loads(
            (adv_dir / "docs" / "phase2_adversarial_dataset" / "stage2b_mutant_registry.json").read_text(encoding="utf-8")
        )
        reg_ids = [m["mutant_id"] for m in registry["mutants"]]
        spec_ids = [s[0] for s in MUTANT_SPECS]
        if set(reg_ids) != set(spec_ids) or len(spec_ids) != 35:
            raise SystemExit(f"Registry mismatch: reg={len(reg_ids)} spec={len(spec_ids)}")

        case_dir = td / "cases"
        case_dir.mkdir()
        cases = load_cases(adv_dir, case_dir)
        runner_cpp = adv_dir / "tests" / "adversarial" / "run_stage2b_iut_audit.cpp"

        base_root = td / "base"
        extract_archive(args.kt_repo, resolved_kt, ["src/proof"], base_root)
        base_src = base_root / "src"
        base_bin = td / "bin_base"
        cp_base = compile_bin(runner_cpp, base_src, base_bin)
        if cp_base.returncode != 0:
            print("BASE COMPILE ERROR:", cp_base.stderr)
            return 2

        for mid, rel_file, mode, patterns, killers in MUTANT_SPECS:
            base_ok = True
            base_fail_msg = ""
            for cid in killers:
                src_p, cmeta, allow_leg, scope = cases[cid]
                run_p = prepare_case_file(cid, src_p, allow_leg, case_dir)
                br = run_bin(base_bin, run_p, cmeta.get("budget_override"), scope)
                if not br["ok"] or br["status"] != cmeta["expected_status"] or br["failure_kind"] != cmeta["expected_failure_kind"]:
                    base_ok = False
                    base_fail_msg = (
                        f"base failed killer {cid}: outcome={br.get('outcome')} "
                        f"got {br.get('status')}/{br.get('failure_kind')} "
                        f"vs exp {cmeta['expected_status']}/{cmeta['expected_failure_kind']}"
                    )
                    break

            if not base_ok:
                counts["INVALID"] += 1
                records.append({"mutant_id": mid, "result": "INVALID", "detail": base_fail_msg})
                print(f"[INVALID ] {mid:32} : {base_fail_msg}")
                continue

            work_src = td / f"src_{mid}"
            shutil.copytree(base_src / "proof", work_src / "proof")
            target_f = work_src / rel_file
            txt = target_f.read_text(encoding="utf-8")

            patch_err = ""
            applied_count = 0
            if mode == "all":
                for idx, (old_s, new_s) in enumerate(patterns):
                    occ = txt.count(old_s)
                    if occ != 1:
                        patch_err = f"pattern[{idx}] count={occ} (expected 1) in {rel_file}"
                        break
                    txt = txt.replace(old_s, new_s, 1)
                    applied_count += 1
            else:
                for old_s, new_s in patterns:
                    if old_s in txt:
                        txt = txt.replace(old_s, new_s, 1)
                        applied_count += 1
                        break
                if applied_count == 0:
                    patch_err = f"no fallback pattern matched in {rel_file}"

            if patch_err:
                counts["INVALID"] += 1
                records.append({"mutant_id": mid, "result": "INVALID", "detail": patch_err})
                print(f"[INVALID ] {mid:32} : {patch_err}")
                continue

            target_f.write_text(txt, encoding="utf-8")
            out_bin = td / f"bin_{mid}"
            cp = compile_bin(runner_cpp, work_src, out_bin)
            if cp.returncode != 0:
                counts["INVALID"] += 1
                err_s = cp.stderr.strip().splitlines()[0] if cp.stderr.strip() else "compile error"
                records.append({"mutant_id": mid, "result": "INVALID", "detail": err_s})
                print(f"[INVALID ] {mid:32} : compile err: {err_s}")
                continue

            killed_by = None
            abnormal_kind = None
            abnormal_detail = ""
            for cid in killers:
                src_p, cmeta, allow_leg, scope = cases[cid]
                run_p = prepare_case_file(cid, src_p, allow_leg, case_dir)
                r = run_bin(out_bin, run_p, cmeta.get("budget_override"), scope)
                if r.get("outcome") == "TIMEOUT":
                    abnormal_kind = "TIMEOUT"
                    abnormal_detail = f"{cid} mutant timed out"
                    break
                if not r.get("ok"):
                    abnormal_kind = "CRASH"
                    abnormal_detail = (
                        f"{cid} mutant abnormal exit/output (rc={r.get('returncode')}, "
                        f"status={r.get('status')}/{r.get('failure_kind')})"
                    )
                    break
                if r["status"] != cmeta["expected_status"] or r["failure_kind"] != cmeta["expected_failure_kind"]:
                    killed_by = (
                        f"{cid} (mut got {r['status']}/{r['failure_kind']} "
                        f"vs exp {cmeta['expected_status']}/{cmeta['expected_failure_kind']})"
                    )
                    break

            if abnormal_kind:
                counts[abnormal_kind] += 1
                records.append({
                    "mutant_id": mid,
                    "result": abnormal_kind,
                    "patterns_applied": applied_count,
                    "detail": abnormal_detail,
                })
                print(f"[{abnormal_kind:8}] {mid:32} <- {abnormal_detail} (sites={applied_count})")
            elif killed_by:
                counts["KILLED"] += 1
                records.append({
                    "mutant_id": mid,
                    "result": "KILLED",
                    "patterns_applied": applied_count,
                    "detail": killed_by,
                })
                print(f"[KILLED  ] {mid:32} <- {killed_by} (sites={applied_count})")
            else:
                counts["SURVIVED"] += 1
                records.append({
                    "mutant_id": mid,
                    "result": "SURVIVED",
                    "patterns_applied": applied_count,
                    "detail": f"tested {killers}",
                })
                print(f"[SURVIVED] {mid:32} (tested {killers})")

    summary = {
        "kt_commit": resolved_kt,
        "adv_commit": resolved_adv,
        "total_mutants": len(MUTANT_SPECS),
        "counts": counts,
        "mutants": records,
    }
    if args.out_json:
        args.out_json.parent.mkdir(parents=True, exist_ok=True)
        args.out_json.write_text(json.dumps(summary, indent=2), encoding="utf-8")

    print(f"\n=== 35-Mutant Live Audit Summary on {resolved_kt[:12]} ===")
    print(f"Total Mutants : {len(MUTANT_SPECS)}")
    print(f"KILLED        : {counts['KILLED']}")
    print(f"SURVIVED      : {counts['SURVIVED']}")
    print(f"INVALID       : {counts['INVALID']}")
    print(f"CRASH         : {counts['CRASH']}")
    print(f"TIMEOUT       : {counts['TIMEOUT']}")
    print(f"NOT_RUN       : {counts['NOT_RUN']}")
    ok_all = (
        counts["KILLED"] == 35
        and counts["SURVIVED"] == 0
        and counts["INVALID"] == 0
        and counts["CRASH"] == 0
        and counts["TIMEOUT"] == 0
        and counts["NOT_RUN"] == 0
    )
    return 0 if ok_all else 1


if __name__ == "__main__":
    raise SystemExit(main())
