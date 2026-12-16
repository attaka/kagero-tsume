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
                return 0, "52/52", 1.0  # missing "Summary: 52/52 passed"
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

    print("test_cdx_negative_cases: ALL PASSED")
    print(f"[TEST_SUMMARY] suite=test_cdx_negative_cases build_mode=PYTHON assertions_checked={checked}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
