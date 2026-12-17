#!/usr/bin/env python3
"""
Negative regression tests for GMN-00 R5 (CDX-01 .. CDX-05).
Verifies that tampered locks, empty/unknown suite items, missing assertion
markers, unverified/wrong-ply D27 output, and crashing/timing-out mutants
fail closed as required. Zero hardcoded host paths.
"""

from __future__ import annotations

import argparse
import importlib.util
import itertools
import json
import subprocess
import sys
import tempfile
from pathlib import Path
from unittest.mock import patch


def load_module(path: Path, name: str):
    spec = importlib.util.spec_from_file_location(name, path)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--kt-root", type=Path, required=True, help="Extracted/root repo containing tools/stage_c")
    ap.add_argument("--kt-repo", type=Path, required=True)
    ap.add_argument("--oracle-repo", type=Path, required=True)
    ap.add_argument("--adv-repo", type=Path, required=True)
    ap.add_argument("--stress-repo", type=Path, default=None)
    ap.add_argument("--audit-repo", type=Path, default=None)
    args = ap.parse_args()

    stress_repo = args.stress_repo or args.adv_repo
    audit_repo = args.audit_repo or args.adv_repo

    verify_lock_py = args.kt_root / "tools" / "stage_c" / "verify_repro_lock.py"
    lock_json = args.kt_root / "docs" / "stage_c_remediation" / "STAGE_C_REPRODUCIBILITY_LOCK.json"
    suite_py = args.kt_root / "tools" / "stage_c" / "run_stage_c_suite.py"
    mut_py = args.kt_root / "tools" / "stage_c" / "run_35_mutations.py"

    checked = 0
    with tempfile.TemporaryDirectory(prefix="cdx-neg-") as td_str:
        td = Path(td_str)

        # CDX-01a: deleting 1 file from base_rc must fail non-zero (exit 2)
        lock_data = json.loads(lock_json.read_text(encoding="utf-8"))
        omitted_file_lock = json.loads(json.dumps(lock_data))
        omitted_file_lock["components"]["base_rc"]["files"].pop()
        f1 = td / "lock_omitted_file.json"
        f1.write_text(json.dumps(omitted_file_lock), encoding="utf-8")
        p1 = subprocess.run(
            [
                sys.executable, str(verify_lock_py),
                "--lock", str(f1),
                "--kt-repo", str(args.kt_repo),
                "--oracle-repo", str(args.oracle_repo),
                "--adv-repo", str(args.adv_repo),
                "--stress-repo", str(stress_repo),
                "--audit-repo", str(audit_repo),
            ],
            capture_output=True, text=True,
        )
        if p1.returncode == 0:
            raise AssertionError(f"CDX-01a expected non-zero exit, got 0: {p1.stdout}")
        checked += 1

        # CDX-01b: deleting 1 whole component must fail non-zero (exit 2)
        omitted_comp_lock = json.loads(json.dumps(lock_data))
        del omitted_comp_lock["components"]["stress"]
        f2 = td / "lock_omitted_comp.json"
        f2.write_text(json.dumps(omitted_comp_lock), encoding="utf-8")
        p2 = subprocess.run(
            [
                sys.executable, str(verify_lock_py),
                "--lock", str(f2),
                "--kt-repo", str(args.kt_repo),
                "--oracle-repo", str(args.oracle_repo),
                "--adv-repo", str(args.adv_repo),
                "--stress-repo", str(stress_repo),
                "--audit-repo", str(audit_repo),
            ],
            capture_output=True, text=True,
        )
        if p2.returncode == 0:
            raise AssertionError(f"CDX-01b expected non-zero exit, got 0: {p2.stdout}")
        checked += 1

        # CDX-02: empty / malformed / unknown --items must fail non-zero
        for bad_items in ("", "   ", ",,,", "D27,", "NO_SUCH_ITEM"):
            pr = subprocess.run(
                [
                    sys.executable, str(suite_py),
                    "--kt-repo", str(args.kt_repo),
                    "--kt-commit", "HEAD",
                    "--oracle-repo", str(args.oracle_repo),
                    "--adv-repo", str(args.adv_repo),
                    "--items", bad_items,
                    "--out-dir", str(td / "empty_out"),
                ],
                capture_output=True, text=True,
            )
            if pr.returncode == 0:
                raise AssertionError(f"CDX-02 expected failure for --items={bad_items!r}, got 0: {pr.stdout}")
            checked += 1

        # CDX-03 & CDX-05: mock empty/missing-marker output & D27 wrong ply/no proof
        suite_mod = load_module(suite_py, "stage_c_suite_neg")

        def fake_empty_run(cmd, cwd, log_path, *rargs, **rkwargs):
            return 0, "", 1.0

        def fake_partial_self_test(cmd, cwd, log_path, *rargs, **rkwargs):
            if "--self-test" in cmd:
                return 0, "53/53", 1.0  # missing "Summary: 53/53 passed"
            if "--sfen" in cmd:
                return 0, "Verdict : MATE plies=1\nStats : nodes=1\n", 1.0
            return 0, "", 1.0

        for label, item, fake_fn in (
            ("CDX-03_build_empty", "BUILD_PLAIN", fake_empty_run),
            ("CDX-03_build_missing_summary", "BUILD_PLAIN", fake_partial_self_test),
            ("CDX-05_d27_wrong_ply_no_cert", "D27", fake_partial_self_test),
        ):
            argv = [
                "suite",
                "--kt-repo", str(td),
                "--kt-commit", "x",
                "--oracle-repo", str(td),
                "--adv-repo", str(td),
                "--items", item,
                "--out-dir", str(td / label),
            ]
            with (
                patch.object(sys, "argv", argv),
                patch.object(suite_mod.subprocess, "check_output", return_value="deadbeef"),
                patch.object(suite_mod, "extract_archive"),
                patch.object(suite_mod, "parse_deep_sfens", return_value={"D27": "fake_sfen"}),
                patch.object(suite_mod, "run_cmd", side_effect=fake_fn),
                patch.object(suite_mod, "compile_phase2_tests", return_value=td / "fake_bin"),
            ):
                rc = suite_mod.main()
            if rc == 0:
                raise AssertionError(f"{label} expected suite.main() != 0, got 0")
            checked += 1

        # CDX-04: mutant runner exiting 42 with VALID/NONE JSON MUST be classified CRASH, not OK/KILLED
        mut_mod = load_module(mut_py, "run_35_mutations_neg")
        crash_runner = td / "crash_runner.sh"
        crash_runner.write_text('#!/bin/sh\nprintf \'{"status":"VALID","failure_kind":"NONE"}\\n\'\nexit 42\n', encoding="utf-8")
        crash_runner.chmod(0o755)
        r_crash = mut_mod.run_bin(crash_runner, td / "dummy.json")
        if r_crash.get("ok") is not False or r_crash.get("outcome") != "CRASH":
            raise AssertionError(f"CDX-04a expected CRASH/ok=False, got {r_crash}")
        checked += 1

        timeout_runner = td / "timeout_runner.sh"
        timeout_runner.write_text("#!/bin/sh\nsleep 2\n", encoding="utf-8")
        timeout_runner.chmod(0o755)
        r_to = mut_mod.run_bin(timeout_runner, td / "dummy.json", timeout=1)
        if r_to.get("ok") is not False or r_to.get("outcome") != "TIMEOUT":
            raise AssertionError(f"CDX-04b expected TIMEOUT/ok=False, got {r_to}")
        checked += 1

        mismatch_runner = td / "mismatch_runner.sh"
        mismatch_runner.write_text('#!/bin/sh\nprintf \'{"status":"VALID","failure_kind":"NONE"}\\n\'\nexit 1\n', encoding="utf-8")
        mismatch_runner.chmod(0o755)
        r_mis = mut_mod.run_bin(mismatch_runner, td / "dummy.json")
        if r_mis.get("ok") is not False or r_mis.get("outcome") != "CRASH":
            raise AssertionError(f"CDX-04c expected CRASH/ok=False, got {r_mis}")
        checked += 1

        # P2-02: D27/D35 certificate binding and D35 shortest=UNKNOWN negative/mock checks
        d27_sfen = "3n5/1lpp5/1l7/1l7/1l7/1p7/2K+P+N+N+P+P+P/1PPPPPPPP/5k1GR b 3G4SP 1"
        d35_sfen = "7n1/1lpppppp1/1l7/1l7/1l7/1p7/2K+N+N+N+P+P1/1PPPPPPPP/5k1GR b 3G4SP2B 1"
        other_sfen = "7lk/9/8G/9/9/9/9/9/9 b G 1"

        def write_cert_file(path: Path, sfen: str, kind: str, claim: str, bound: object, hist: list) -> None:
            path.write_text(
                json.dumps(
                    {
                        "format_version": "kagero.cert.v1",
                        "certificate_kind": kind,
                        "ruleset": {
                            "king_mode": "single_king",
                            "defender_hand_mode": "remaining",
                            "history_contract": "contract_b",
                            "mudaai_mode": "none_base_model",
                            "uchifuzume": "forbidden",
                        },
                        "initial_sfen": sfen,
                        "initial_history_moves": hist,
                        "attacker": "black",
                        "bound_plies": bound,
                        "claim": claim,
                        "claim_scope": "conditional_on_initial_history" if hist else "positional_and_history",
                        "dag": {"root": 0, "nodes": []},
                    }
                ),
                encoding="utf-8",
            )

        def run_mock_deep(label: str, item: str, sfen_map: dict, fake_fn) -> tuple[int, dict]:
            out_dir = td / label
            argv = [
                "suite",
                "--kt-repo", str(td),
                "--kt-commit", "x",
                "--oracle-repo", str(td),
                "--adv-repo", str(td),
                "--items", item,
                "--out-dir", str(out_dir),
            ]
            with (
                patch.object(sys, "argv", argv),
                patch.object(suite_mod.subprocess, "check_output", return_value="deadbeef"),
                patch.object(suite_mod, "extract_archive"),
                patch.object(suite_mod, "parse_deep_sfens", return_value=sfen_map),
                patch.object(suite_mod, "run_cmd", side_effect=fake_fn),
            ):
                rc = suite_mod.main()
            summary = json.loads((out_dir / "summary.json").read_text(encoding="utf-8"))
            return rc, summary

        # P2-02a: mirrors d27_wrong_position_probe.py (valid UB=3 cert on different SFEN paired with solve=27 output)
        def fake_p2_02a(cmd, cwd, log_path, *rargs, **rkwargs):
            if "--export-cert" in cmd:
                dest = Path(cmd[cmd.index("--export-cert") + 1])
                dest.parent.mkdir(parents=True, exist_ok=True)
                if dest.name == "d27_solve.json":
                    write_cert_file(dest, other_sfen, "value_upper_bound", "mate_upper_bound", 3, [])
                    return 0, "Verdict : MATE (verified=YES, plies=27)\nStats : nodes=1\n", 1.0
                write_cert_file(dest, d27_sfen, "value_upper_bound", "mate_upper_bound", 27, [])
                return 0, "Verdict : MATE (verified=YES, plies=27, shortest=YES) claim=strict_mate_exact\nStats : nodes=1\n", 1.0
            if "--verify-cert" in cmd:
                cpath = Path(cmd[-1])
                if cpath.name == "d27_solve.json":
                    return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "value_upper_bound", "proven_upper_bound": 3}), 1.0
                return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "value_upper_bound", "proven_upper_bound": 27}), 1.0
            return 0, "", 1.0

        rc_a, _ = run_mock_deep("P2_02a", "D27", {"D27": d27_sfen}, fake_p2_02a)
        if rc_a == 0:
            raise AssertionError("P2-02a expected D27 failure on alternate position/kind cert")
        checked += 1

        # P2-02b: matching SFEN, mate cert with proven_upper_bound=25 != search plies=27
        def fake_p2_02b(cmd, cwd, log_path, *rargs, **rkwargs):
            if "--export-cert" in cmd:
                dest = Path(cmd[cmd.index("--export-cert") + 1])
                dest.parent.mkdir(parents=True, exist_ok=True)
                if dest.name == "d27_solve.json":
                    write_cert_file(dest, d27_sfen, "mate", "forced_mate", None, [])
                    return 0, "Verdict : MATE (verified=YES, plies=27)\nStats : nodes=1\n", 1.0
                write_cert_file(dest, d27_sfen, "value_upper_bound", "mate_upper_bound", 27, [])
                return 0, "Verdict : MATE (verified=YES, plies=27, shortest=YES) claim=strict_mate_exact\nStats : nodes=1\n", 1.0
            if "--verify-cert" in cmd:
                cpath = Path(cmd[-1])
                if cpath.name == "d27_solve.json":
                    return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "mate", "proven_upper_bound": 25}), 1.0
                return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "value_upper_bound", "proven_upper_bound": 27}), 1.0
            return 0, "", 1.0

        rc_b, _ = run_mock_deep("P2_02b", "D27", {"D27": d27_sfen}, fake_p2_02b)
        if rc_b == 0:
            raise AssertionError("P2-02b expected D27 failure on ply mismatch (25 vs 27)")
        checked += 1

        # P2-02c: shortest cert has wrong initial_sfen despite UB=27
        def fake_p2_02c(cmd, cwd, log_path, *rargs, **rkwargs):
            if "--export-cert" in cmd:
                dest = Path(cmd[cmd.index("--export-cert") + 1])
                dest.parent.mkdir(parents=True, exist_ok=True)
                if dest.name == "d27_solve.json":
                    write_cert_file(dest, d27_sfen, "mate", "forced_mate", None, [])
                    return 0, "Verdict : MATE (verified=YES, plies=27)\nStats : nodes=1\n", 1.0
                write_cert_file(dest, other_sfen, "value_upper_bound", "mate_upper_bound", 27, [])
                return 0, "Verdict : MATE (verified=YES, plies=27, shortest=YES) claim=strict_mate_exact\nStats : nodes=1\n", 1.0
            if "--verify-cert" in cmd:
                cpath = Path(cmd[-1])
                if cpath.name == "d27_solve.json":
                    return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "mate", "proven_upper_bound": 27}), 1.0
                return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "value_upper_bound", "proven_upper_bound": 27}), 1.0
            return 0, "", 1.0

        rc_c, _ = run_mock_deep("P2_02c", "D27", {"D27": d27_sfen}, fake_p2_02c)
        if rc_c == 0:
            raise AssertionError("P2-02c expected D27 failure on shortest wrong SFEN")
        checked += 1

        # P2-02d: non-empty initial_history_moves rejected
        def fake_p2_02d(cmd, cwd, log_path, *rargs, **rkwargs):
            if "--export-cert" in cmd:
                dest = Path(cmd[cmd.index("--export-cert") + 1])
                dest.parent.mkdir(parents=True, exist_ok=True)
                if dest.name == "d27_solve.json":
                    write_cert_file(dest, d27_sfen, "mate", "forced_mate", None, ["2a1a"])
                    return 0, "Verdict : MATE (verified=YES, plies=27)\nStats : nodes=1\n", 1.0
                write_cert_file(dest, d27_sfen, "value_upper_bound", "mate_upper_bound", 27, [])
                return 0, "Verdict : MATE (verified=YES, plies=27, shortest=YES) claim=strict_mate_exact\nStats : nodes=1\n", 1.0
            if "--verify-cert" in cmd:
                cpath = Path(cmd[-1])
                if cpath.name == "d27_solve.json":
                    return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "mate", "proven_upper_bound": 27}), 1.0
                return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "value_upper_bound", "proven_upper_bound": 27}), 1.0
            return 0, "", 1.0

        rc_d, _ = run_mock_deep("P2_02d", "D27", {"D27": d27_sfen}, fake_p2_02d)
        if rc_d == 0:
            raise AssertionError("P2-02d expected D27 failure on non-empty initial_history_moves")
        checked += 1

        # P2-02e: D35 with verified MATE(33)/UB(31) and shortest=NO -> mate_status=PASS, shortest_status=UNKNOWN, status=UNKNOWN
        def fake_p2_02e(cmd, cwd, log_path, *rargs, **rkwargs):
            if "--export-cert" in cmd:
                dest = Path(cmd[cmd.index("--export-cert") + 1])
                dest.parent.mkdir(parents=True, exist_ok=True)
                if dest.name == "d35_solve.json":
                    write_cert_file(dest, d35_sfen, "mate", "forced_mate", None, [])
                    return 0, "Verdict : MATE (verified=YES, plies=33) claim=strict_mate_upper_bound\nStats : nodes=100\n", 1.0
                write_cert_file(dest, d35_sfen, "value_upper_bound", "mate_upper_bound", 31, [])
                return 0, "Verdict : MATE (verified=YES, plies=31, shortest=NO) claim=strict_mate_upper_bound\nStats : nodes=3000000\n", 1.0
            if "--verify-cert" in cmd:
                cpath = Path(cmd[-1])
                if cpath.name == "d35_solve.json":
                    return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "mate", "proven_upper_bound": 33}), 1.0
                return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "value_upper_bound", "proven_upper_bound": 31}), 1.0
            return 0, "", 1.0

        rc_e, sum_e = run_mock_deep("P2_02e", "D35", {"D35": d35_sfen}, fake_p2_02e)
        d35_entry = sum_e["items"][0]
        if (
            rc_e != 0
            or d35_entry.get("status") != "UNKNOWN"
            or d35_entry.get("mate_status") != "PASS"
            or d35_entry.get("shortest_status") != "UNKNOWN"
        ):
            raise AssertionError(f"P2-02e unexpected D35 classification: rc={rc_e} entry={d35_entry}")
        checked += 1

        # P2-SEP-2: End-to-end decoupled D35 state matrix (solve x shortest outcomes, 12 cases)
        priority_rank = {"FAIL": 3, "TIMEOUT": 2, "UNKNOWN": 1, "PASS": 0}
        def make_d35_mode_runner(solve_state: str, shortest_state: str, solve_plies: int = 33, shortest_plies: int = 31):
            def _runner(cmd, cwd, log_path, *rargs, **rkwargs):
                if "--export-cert" in cmd:
                    dest = Path(cmd[cmd.index("--export-cert") + 1])
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    is_short = (dest.name == "d35_shortest.json")
                    st = shortest_state if is_short else solve_state
                    if st == "TIMEOUT":
                        return 124, "TIMEOUT", 60000.0
                    if st == "FAIL":
                        return 1, "Error: simulated mode failure\n", 10.0
                    if not is_short:
                        write_cert_file(dest, d35_sfen, "mate", "forced_mate", None, [])
                        return 0, f"Verdict : MATE (verified=YES, plies={solve_plies}) claim=strict_mate_upper_bound\nStats : nodes=100\n", 1.0
                    write_cert_file(dest, d35_sfen, "value_upper_bound", "mate_upper_bound", shortest_plies, [])
                    if shortest_state == "UNKNOWN":
                        return 0, f"Verdict : MATE (verified=YES, plies={shortest_plies}, shortest=NO) claim=strict_mate_upper_bound\nStats : nodes=3000000\n", 1.0
                    return 0, f"Verdict : MATE (verified=YES, plies={shortest_plies}, shortest=YES) claim=strict_mate_exact\nStats : nodes=500000\n", 1.0
                if "--verify-cert" in cmd:
                    cpath = Path(cmd[-1])
                    if cpath.name == "d35_solve.json":
                        return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "mate", "proven_upper_bound": solve_plies}), 1.0
                    return 0, json.dumps({"status": "VALID", "failure_kind": "NONE", "certificate_kind": "value_upper_bound", "proven_upper_bound": shortest_plies}), 1.0
                return 0, "", 1.0
            return _runner

        for s_st in ("PASS", "TIMEOUT", "FAIL"):
            for sh_st in ("PASS", "UNKNOWN", "TIMEOUT", "FAIL"):
                lbl = f"P2_SEP_D35_{s_st}_{sh_st}"
                rc_m, sum_m = run_mock_deep(lbl, "D35", {"D35": d35_sfen}, make_d35_mode_runner(s_st, sh_st))
                entry = sum_m["items"][0]
                exp_overall = s_st if priority_rank[s_st] >= priority_rank[sh_st] else sh_st
                exp_rc = 0 if exp_overall in ("PASS", "UNKNOWN") else 1
                if (
                    entry.get("mate_status") != s_st
                    or entry.get("shortest_status") != sh_st
                    or entry.get("status") != exp_overall
                    or rc_m != exp_rc
                ):
                    raise AssertionError(
                        f"{lbl} mismatch: got (mate={entry.get('mate_status')}, short={entry.get('shortest_status')}, "
                        f"status={entry.get('status')}, rc={rc_m}), expected ({s_st}, {sh_st}, {exp_overall}, {exp_rc})"
                    )
                if s_st == "PASS" and entry["modes"]["solve"].get("cert_status") != "VALID":
                    raise AssertionError(f"{lbl} lost solve cert_status when shortest={sh_st}")
                if sh_st in ("PASS", "UNKNOWN") and entry["modes"]["shortest"].get("cert_status") != "VALID":
                    raise AssertionError(f"{lbl} lost shortest cert_status when solve={s_st}")
                checked += 1

        # P2-SEP-3: End-to-end decoupled D59 matrix (completing all 4x4 combinations including UNKNOWN solve)
        d59_sfen = "8k/9/7P1/9/9/9/9/9/9 b R 1"
        d59_cases = [
            ("UNKNOWN", "UNKNOWN", 0),
            ("UNKNOWN", "TIMEOUT", 1),
            ("UNKNOWN", "FAIL", 1),
            ("TIMEOUT", "UNKNOWN", 1),
            ("FAIL", "UNKNOWN", 1),
        ]
        for idx_c, (s_st, sh_st, exp_rc) in enumerate(d59_cases):
            def _make_d59_runner(sa: str, sb: str):
                def _r(cmd, cwd, log_path, *rargs, **rkwargs):
                    if "--sfen" in cmd:
                        st = sb if "--shortest" in cmd else sa
                        if st == "TIMEOUT":
                            return 124, "TIMEOUT", 60000.0
                        if st == "FAIL":
                            return 1, "Error: simulated d59 failure\n", 10.0
                        return 0, "Verdict : UNKNOWN (reason=node_limit)\nStats : nodes=3000000\n", 1.0
                    return 0, "", 1.0
                return _r

            lbl = f"P2_SEP_D59_{idx_c}_{s_st}_{sh_st}"
            rc_d59, sum_d59 = run_mock_deep(lbl, "D59", {"D59": d59_sfen}, _make_d59_runner(s_st, sh_st))
            e59 = sum_d59["items"][0]
            exp_o = s_st if priority_rank[s_st] >= priority_rank[sh_st] else sh_st
            if (
                e59.get("mate_status") != s_st
                or e59.get("shortest_status") != sh_st
                or e59.get("status") != exp_o
                or rc_d59 != exp_rc
            ):
                raise AssertionError(f"{lbl} mismatch: rc={rc_d59} entry={e59}")
            checked += 1

        # P2-SEP-4: Ply consistency violation (both pass individually, shortest_plies=33 > solve_plies=31) -> only shortest_status=FAIL, mate_status=PASS preserved
        rc_cv, sum_cv = run_mock_deep(
            "P2_SEP_PLY_VIOLATION",
            "D35",
            {"D35": d35_sfen},
            make_d35_mode_runner("PASS", "PASS", solve_plies=31, shortest_plies=33),
        )
        ecv = sum_cv["items"][0]
        if (
            rc_cv == 0
            or ecv.get("mate_status") != "PASS"
            or ecv.get("shortest_status") != "FAIL"
            or ecv.get("status") != "FAIL"
            or "ply_consistency_violation" not in str(ecv.get("consistency_error"))
            or "ply_consistency_violation" not in str(ecv["modes"]["shortest"].get("consistency_error"))
        ):
            raise AssertionError(f"P2-SEP ply consistency mismatch: rc={rc_cv} entry={ecv}")
        checked += 1

        # P2-SEP-1: Parameterized 4x4 state aggregation matrix (FAIL > TIMEOUT > UNKNOWN > PASS)
        all_statuses = ("PASS", "UNKNOWN", "TIMEOUT", "FAIL")
        for ms, ss in itertools.product(all_statuses, repeat=2):
            exp_agg = ms if priority_rank[ms] >= priority_rank[ss] else ss
            got_agg = suite_mod.aggregate_deep_statuses(ms, ss)
            if got_agg != exp_agg:
                raise AssertionError(
                    f"P2-SEP aggregate_deep_statuses({ms}, {ss}) got {got_agg}, expected {exp_agg}"
                )
            checked += 1

    print("test_cdx_negative_cases: ALL PASSED")
    print(f"[TEST_SUMMARY] suite=test_cdx_negative_cases build_mode=PYTHON assertions_checked={checked}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
