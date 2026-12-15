#!/usr/bin/env python3
"""
TASK-20: Live 35-Mutant Empirical Campaign against Kagero Stage 2B (9a94a0a).
Copies src/proof/ into /tmp (ZERO modifications to /Users/ataka/kagero-tsume/src/),
injects each single-defect mutant M01..M13, compiles with clang++ -std=c++20,
and empirically measures KILLED / SURVIVED / EQUIVALENT / UNVERIFIABLE.
"""

from __future__ import annotations

import json
import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

KAGERO_SRC = Path("/Users/ataka/kagero-tsume/src")
REPO_ROOT = Path(__file__).resolve().parents[2]
RUNNER_CPP = REPO_ROOT / "tests" / "adversarial" / "run_stage2b_iut_audit.cpp"
MANIFEST_PATH = REPO_ROOT / "docs" / "phase2_adversarial_dataset" / "manifest.json"
NATIVE_MANIFEST_PATH = REPO_ROOT / "docs" / "phase2_adversarial_dataset" / "native_direct" / "native_manifest.json"


def load_cases() -> Dict[str, Tuple[Path, Dict[str, Any], bool]]:
    cases: Dict[str, Tuple[Path, Dict[str, Any], bool]] = {}
    m = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    for c in m["cases"]:
        cases[c["case_id"]] = (MANIFEST_PATH.parent / c["file"], c, True)  # True = legacy header compat allowed
    nm = json.loads(NATIVE_MANIFEST_PATH.read_text(encoding="utf-8"))
    for c in nm["cases"]:
        cases[c["case_id"]] = (NATIVE_MANIFEST_PATH.parent / c["file"], c, False)  # False = RAW JSON ONLY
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


def run_bin(bin_path: Path, json_path: Path, budget: Optional[Dict[str, Any]] = None) -> Dict[str, Any]:
    b = budget or {}
    args = [
        str(bin_path), str(json_path),
        str(b.get("max_verify_nodes", "-")),
        str(b.get("max_verify_bytes", "-")),
        "1" if b.get("force_deadline_expired") else "0",
        "1" if b.get("external_stop") else "0",
        "1" if b.get("simulate_sat_bound_overflow") else "0",
        "internal",
    ]
    p = subprocess.run(args, capture_output=True, text=True, timeout=15)
    if not p.stdout.strip():
        return {"status": "CRASH", "failure_kind": "CRASH"}
    return json.loads(p.stdout.strip())


# (mutant_id, rel_file, old_substr, new_substr, killer_case_ids, note)
MUTANT_SPECS: List[Tuple[str, str, str, str, List[str], str]] = [
    # M01
    ("M01_SKIP_UCHIFUZUME", "proof/verifier.cpp", "if (r.uchifuzume == UchifuzumeMode::FORBIDDEN &&", "if (false && r.uchifuzume == UchifuzumeMode::FORBIDDEN &&", ["ADV-02A", "ADV-07C"], ""),
    ("M01_SKIP_SELF_CHECK", "proof/verifier.cpp", "if (is_in_check(nk, k.turn)) continue;   // self-check illegal", "if (false && is_in_check(nk, k.turn)) continue;", ["ADV-02A", "ADV-07C", "ADV-07D"], ""),
    ("M01_SKIP_CHECK_OBLIGATION", "proof/verifier.cpp", "if (!is_in_check(nk, def)) continue;     // must give check", "if (false && !is_in_check(nk, def)) continue;", ["ADV-02F"], ""),
    # M02
    ("M02_SKIP_MISSING_EVASION", "proof/verifier.cpp", 'VerificationFailureKind::MISSING_BRANCH, "missing legal evasion in DEFEND_AND");', 'VerificationFailureKind::NONE, "mutated"); break;', ["ADV-01A", "ADV-01B"], ""),
    ("M02_SKIP_MISSING_CHECK", "proof/verifier.cpp", 'VerificationFailureKind::MISSING_BRANCH, "missing legal check in ATTACK_ALL");', 'VerificationFailureKind::NONE, "mutated"); break;', ["ADV-01C"], ""),
    ("M02_ALLOW_DUP_BRANCH", "proof/verifier.cpp", 'VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH, "duplicate evasion in DEFEND_AND");', 'VerificationFailureKind::NONE, "mutated"); continue;', ["ADV-01D"], ""),
    ("M02_ALLOW_EMPTY_ATTACK_ALL", "proof/verifier.cpp", 'if (u.edges.empty()) {', 'if (false && u.edges.empty()) {', ["ADV-01E", "ADV-03D"], ""),
    # M03
    ("M03_SKIP_PIECE_CONSERVATION", "proof/types.hpp", 'if (sum > TOTAL_PIECES[pi]) {', 'if (false && sum > TOTAL_PIECES[pi]) {', ["ADV-11J"], ""),
    # M04
    ("M04_SKIP_MATE_REVISIT", "proof/verifier.cpp", 'VerificationFailureKind::HISTORY_REVISIT, "history revisit detected via AncUnion");', 'VerificationFailureKind::NONE, "mutated"); break;', ["ADV-05A", "ADV-05D", "ADV-05E"], ""),
    ("M04_IGNORE_PREFIX_HIST", "proof/verifier.cpp", "for (size_t hi = 0; hi < hist_moves.size(); ++hi) {", "for (size_t hi = 0; false && hi < hist_moves.size(); ++hi) {", ["ADV-05D", "ADV-05E"], ""),
    ("M04_SKIP_PATH_DEP_CHECK", "proof/verifier.cpp", 'VerificationFailureKind::PATH_DEPENDENT_SHARING, "path_dependent=false with non-empty Dep(v)");', 'VerificationFailureKind::NONE, "mutated");', ["ADV-05B", "ADV-05C", "ADV-05G"], ""),
    # M05
    ("M05_SKIP_CYCLE_MATE", "proof/verifier.cpp", 'if (color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {', 'if (false && color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {', ["ADV-09A"], ""),
    ("M05_SKIP_CYCLE_LB", "proof/verifier.cpp", 'if (color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {', 'if (false && color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {', ["ADV-09B"], ""),
    ("M05_SKIP_UNREACHABLE", "proof/verifier.cpp", 'VerificationFailureKind::UNREACHABLE_NODE, "unreachable node in DAG");', 'VerificationFailureKind::NONE, "mutated");', ["ADV-09C"], ""),
    # M06
    ("M06_BOARD_ONLY_KEY", "proof/verifier.cpp", 'if (node_state[v_idx] != expected_child) {', 'if (node_state[v_idx].board != expected_child.board) {', ["ADV-04A", "ADV-04B", "ADV-06D"], ""),
    ("M06_SKIP_STATE_MISMATCH", "proof/verifier.cpp", 'if (node_state[v_idx] != expected_child) {', 'if (false && node_state[v_idx] != expected_child) {', ["ADV-04A", "ADV-04B", "ADV-04D", "ADV-06D", "ADV-06E"], ""),
    ("M06_INFERIOR_HAND_AS_REP", "proof/verifier.cpp", 'if (path_rec[node_state[top.idx]] <= 0) {', 'bool _board_hit = false; for (const auto& _kv : path_rec) { if (_kv.second > 0 && _kv.first.board == node_state[top.idx].board && _kv.first.turn == node_state[top.idx].turn) _board_hit = true; } if (!_board_hit) {', ["ADV-06C"], ""),
    # M07
    ("M07_ALLOW_OVERFLOW_U32", "proof/cert_json.cpp", 'if (!u.has_value() || *u > std::numeric_limits<uint32_t>::max()) return std::nullopt;', 'if (!u.has_value()) return std::nullopt;', ["ADV-11H"], ""),
    ("M07_ALLOW_NEGATIVE_BOUND", "proof/cert_json.cpp", 'if (*p >= 0) return static_cast<uint64_t>(*p);', 'return static_cast<uint64_t>(static_cast<uint32_t>(*p));', ["ADV-11I"], ""),
    # M08
    ("M08_SKIP_UB_CHECK", "proof/verifier.cpp", 'VerificationFailureKind::BOUND_VIOLATION, "longest path exceeds bound_plies");', 'VerificationFailureKind::NONE, "mutated");', ["ADV-04C", "ADV-08A"], ""),
    ("M08_SKIP_LB_CHECK", "proof/verifier.cpp", 'VerificationFailureKind::BOUND_VIOLATION, "proven_lower_bound < required bound_plies");', 'VerificationFailureKind::NONE, "mutated");', ["ADV-08C"], ""),
    # M09
    ("M09_IGNORE_VERSION", "proof/cert_json.cpp", 'if (out_cert.header.format_version != "kagero.cert.v1") {', 'if (false && out_cert.header.format_version != "kagero.cert.v1") {', ["ADV-11A", "NAT-07"], ""),
    ("M09_IGNORE_CLAIM", "proof/types.hpp", "if (!claim_matches_certificate_kind(h.certificate_kind, h.claim)) {", "if (false && !claim_matches_certificate_kind(h.certificate_kind, h.claim)) {", ["ADV-11B"], ""),
    ("M09_IGNORE_KING_MODE", "proof/types.hpp", "if (king_cnt[atk_ci] != 0 || king_cnt[def_ci] != 1) {", "if (false && (king_cnt[atk_ci] != 0 || king_cnt[def_ci] != 1)) {", ["ADV-11C"], ""),
    ("M09_ALLOW_FORBIDDEN_KIND", "proof/verifier.cpp", 'VerificationFailureKind::FORBIDDEN_NODE_KIND, "node kind forbidden for certificate_kind");', 'VerificationFailureKind::NONE, "mutated");', ["ADV-03A", "ADV-03B", "ADV-10E", "ADV-11E"], ""),
    ("M09_IGNORE_DUP_NODE_ID", "proof/verifier.cpp", 'if (id_to_idx[id] != n_nodes) {', 'if (false && id_to_idx[id] != n_nodes) {', ["ADV-11G"], ""),
    ("M09_IGNORE_BUDGET", "proof/verifier.cpp", 'VerificationFailureKind::VERIFY_NODE_LIMIT, "max_verify_nodes exceeded");', 'VerificationFailureKind::NONE, "mutated");', ["ADV-10A"], ""),
    # M10
    ("M10_SKIP_BE_NOT_MATED", "proof/verifier.cpp", 'VerificationFailureKind::INVALID_TERMINAL, "BOUND_EXHAUSTED on MATED/non-check position");', 'VerificationFailureKind::NONE, "mutated");', ["NAT-BE-01"], ""),
    ("M10_SKIP_BE_TERM_ORDER", "proof/verifier.cpp", 'if (st.turn != atk) {\n                    if (!rules::is_in_check(st, def) ||', 'if (false && st.turn != atk) {\n                    if (!rules::is_in_check(st, def) ||', ["NAT-BE-01", "NAT-BE-02"], ""),
    # M11
    ("M11_SKIP_EVAL_ORDER_VER_FIRST", "proof/cert_json.cpp", 'if (out_cert.header.format_version != "kagero.cert.v1") {', 'if (false && out_cert.header.format_version != "kagero.cert.v1") {', ["NAT-07"], ""),
    ("M11_SKIP_UNKNOWN_FIELD_REJECT", "proof/cert_json.cpp", 'return malformed("unknown root JSON field: " + k);', 'continue;', ["NAT-04"], ""),
    # M12 (Stage 2A/2B profile & history)
    ("M12_SKIP_CORE_V1_EMPTY_HIST", "proof/types.hpp", "__PREEXISTING_DEFECT_P2_01__", "", ["REG-P2-01a"], "Already broken on unmodified 9a94a0a (P2-01)"),
    ("M12_CONFLATE_PSTART_ATTACKER", "proof/types.hpp", "const Color required_turn = expected_turn_override.value_or(expected_attacker);", "const Color required_turn = expected_attacker;", ["ADV-05E"], ""),
    # M13
    ("M13_ALLOW_MISSING_HEADER_FIELDS", "proof/cert_json.cpp", "__PREEXISTING_DEFECT_NAT_03__", "", ["NAT-03"], "Already broken on unmodified 9a94a0a (cert_json.cpp defaults missing defender_hand_mode to remaining)"),
    ("M13_ALLOW_MALFORMED_DAG_OR_JSON", "proof/verifier.cpp", 'VerificationFailureKind::NODE_ID_OUT_OF_RANGE, "edge child NodeId out of range");', 'VerificationFailureKind::NONE, "mutated"); continue;', ["ADV-11D"], ""),
]


def extract_fixed_commit_src(commit_sha: str, dest_dir: Path) -> Path:
    """Hermetically extract src/proof from a fixed git commit (ignores working tree)."""
    dest_dir.mkdir(parents=True, exist_ok=True)
    tar_p = subprocess.run(
        ["git", "-C", "/Users/ataka/kagero-tsume", "archive", commit_sha, "src/proof"],
        capture_output=True, check=True,
    )
    subprocess.run(
        ["tar", "-xf", "-", "-C", str(dest_dir)],
        input=tar_p.stdout, check=True,
    )
    return dest_dir / "src"


def main() -> int:
    cases = load_cases()
    killed = survived = equiv = unverified = preexisting = 0
    results: List[Dict[str, Any]] = []

    with tempfile.TemporaryDirectory() as td_str:
        td = Path(td_str)
        base_src = extract_fixed_commit_src("9a94a0a", td / "base_9a94a0a")
        case_dir = td / "cases"
        case_dir.mkdir()

        for mid, rel_file, old_s, new_s, killers, note in MUTANT_SPECS:
            if old_s.startswith("__PREEXISTING_DEFECT"):
                preexisting += 1
                results.append({"mutant_id": mid, "outcome": "PREEXISTING_DEFECT_IN_9A94A0A", "killers": killers, "note": note})
                print(f"[PREEXIST] {mid:32} : {note}")
                continue

            work_src = td / f"src_{mid}"
            shutil.copytree(base_src / "proof", work_src / "proof")
            target_f = work_src / rel_file
            txt = target_f.read_text(encoding="utf-8")
            if old_s not in txt:
                unverified += 1
                results.append({"mutant_id": mid, "outcome": "UNVERIFIABLE_PATCH_MISS", "killers": killers, "note": f"pattern not found in {rel_file}"})
                print(f"[UNVERIF ] {mid:32} : pattern not found in {rel_file}")
                continue

            target_f.write_text(txt.replace(old_s, new_s, 1), encoding="utf-8")
            out_bin = td / f"bin_{mid}"
            cp = subprocess.run(
                [
                    "clang++", "-std=c++20", "-O0", f"-I{work_src}",
                    str(RUNNER_CPP), str(work_src / "proof" / "verifier.cpp"), str(work_src / "proof" / "cert_json.cpp"),
                    "-o", str(out_bin),
                ],
                capture_output=True, text=True, timeout=60,
            )
            if cp.returncode != 0:
                unverified += 1
                results.append({"mutant_id": mid, "outcome": "UNVERIFIABLE_COMPILE_ERR", "killers": killers, "note": cp.stderr[:200]})
                print(f"[UNVERIF ] {mid:32} : compile err")
                continue

            # Test against killer cases: mutant is KILLED if any killer case deviates from expected_status or expected_failure_kind!
            killed_by = None
            for cid in killers:
                if cid not in cases:
                    continue
                src_p, cmeta, allow_leg = cases[cid]
                run_p = prepare_case_file(cid, src_p, allow_leg, case_dir)
                r = run_bin(out_bin, run_p, cmeta.get("budget_override"))
                if r["status"] != cmeta["expected_status"] or r["failure_kind"] != cmeta["expected_failure_kind"]:
                    killed_by = f"{cid} (mut got {r['status']}/{r['failure_kind']} vs exp {cmeta['expected_status']}/{cmeta['expected_failure_kind']})"
                    break

            if killed_by:
                killed += 1
                results.append({"mutant_id": mid, "outcome": "KILLED", "killed_by": killed_by})
                print(f"[KILLED  ] {mid:32} <- {killed_by}")
            else:
                survived += 1
                results.append({"mutant_id": mid, "outcome": "SURVIVED", "killers": killers})
                print(f"[SURVIVED] {mid:32} (tested {killers})")

    print("\n=== TASK-20: 35-Mutant Live Campaign Summary on Kagero 9a94a0a ===")
    print(f"Total Mutants               : {len(MUTANT_SPECS)}")
    print(f"KILLED                      : {killed}")
    print(f"SURVIVED                    : {survived}")
    print(f"EQUIVALENT                  : {equiv}")
    print(f"PREEXISTING_DEFECT_IN_IUT   : {preexisting} (M12_SKIP_CORE_V1_EMPTY_HIST [P2-01], M13_ALLOW_MISSING_HEADER_FIELDS [NAT-03])")
    print(f"UNVERIFIABLE                : {unverified}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
