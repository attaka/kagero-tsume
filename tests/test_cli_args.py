#!/usr/bin/env python3
"""
CLI argument validation, --verify-cert, and --export-cert regression suite (C-02 / GMN-00 R2).
Zero hardcoded host paths; pass --bin <path/to/kagero_tsume>.
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import tempfile
from pathlib import Path
from typing import List, Optional


VALID_1PLY_SFEN = "7lk/9/8G/9/9/9/9/9/9 b G 1"
NO_MATE_SFEN = "9/9/9/9/9/9/9/8k/9 b G 1"
# Synthetic 9-ply mate whose normal-mode PV is 21 plies (nominal search needs budget to shorten it).
NOMINAL_GAP_SFEN = "9/7k1/9/9/9/5+S3/9/9/9 b 2R2GP 1"


def run_cli(
    bin_path: str,
    args: List[str],
    stdin_text: Optional[str] = None,
    timeout: int = 30,
) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [bin_path, *args],
        input=stdin_text,
        capture_output=True,
        text=True,
        timeout=timeout,
    )


def assert_case(
    name: str,
    proc: subprocess.CompletedProcess[str],
    expected_rc: int,
    stdout_sub: Optional[str] = None,
    stderr_nonempty: bool = False,
) -> None:
    if proc.returncode != expected_rc:
        raise AssertionError(
            f"[{name}] expected exit={expected_rc}, got {proc.returncode}\n"
            f"stdout={proc.stdout!r}\nstderr={proc.stderr!r}"
        )
    if stdout_sub is not None and stdout_sub not in proc.stdout:
        raise AssertionError(
            f"[{name}] expected stdout substring {stdout_sub!r}, got {proc.stdout!r}"
        )
    if stderr_nonempty and not proc.stderr.strip():
        raise AssertionError(f"[{name}] expected non-empty stderr, got empty")


def assert_verify_json(
    name: str,
    proc: subprocess.CompletedProcess[str],
    expected_rc: int,
    expected_status: str,
    expected_failure: Optional[str] = None,
) -> dict:
    assert_case(name, proc, expected_rc)
    try:
        payload = json.loads(proc.stdout.strip())
    except json.JSONDecodeError as exc:
        raise AssertionError(
            f"[{name}] expected valid STDOUT JSON, got {proc.stdout!r}: {exc}"
        ) from exc
    for key in (
        "status",
        "failure_kind",
        "certificate_kind",
        "verified_nodes",
        "verified_edges",
        "proven_upper_bound",
        "proven_lower_bound",
        "message",
    ):
        if key not in payload:
            raise AssertionError(f"[{name}] missing key {key!r} in STDOUT JSON: {payload}")
    if payload["status"] != expected_status:
        raise AssertionError(
            f"[{name}] expected status={expected_status!r}, got {payload['status']!r}"
        )
    if expected_failure is not None and payload["failure_kind"] != expected_failure:
        raise AssertionError(
            f"[{name}] expected failure_kind={expected_failure!r}, got {payload['failure_kind']!r}"
        )
    return payload


def find_case_file(dataset_dir: Path, prefix: str) -> Path:
    matches = sorted((dataset_dir / "cases").glob(f"{prefix}*.json"))
    if not matches:
        raise FileNotFoundError(f"No case matching {prefix!r} in {dataset_dir / 'cases'}")
    return matches[0]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", required=True, help="Path to kagero_tsume binary")
    ap.add_argument(
        "--dataset-dir",
        default=str(Path(__file__).resolve().parent.parent / "docs" / "phase2_adversarial_dataset"),
        help="Path to phase2_adversarial_dataset directory",
    )
    ap.add_argument("--skip-self-test", action="store_true", help="Skip slow --self-test if covered elsewhere")
    args = ap.parse_args()

    bin_path = os.fspath(args.bin)
    if not os.path.exists(bin_path):
        raise SystemExit(f"Binary not found: {bin_path}")
    dataset_dir = Path(args.dataset_dir)
    if not (dataset_dir / "cases").is_dir():
        raise SystemExit(f"Dataset directory missing cases/: {dataset_dir}")

    base01 = find_case_file(dataset_dir, "BASE-01")
    adv01a = find_case_file(dataset_dir, "ADV-01A")
    adv11f = find_case_file(dataset_dir, "ADV-11F_truncated")
    nat01 = dataset_dir / "native_direct" / "NAT-01_valid_native_mate.json"
    if not nat01.is_file():
        raise SystemExit(f"Missing native_direct case: {nat01}")

    passed = 0

    with tempfile.TemporaryDirectory() as tmpdir_str:
        tmpdir = Path(tmpdir_str)
        existing_json = tmpdir / "existing.json"
        existing_json.write_text('{"sentinel":true}\n', encoding="utf-8")
        sentinel_bytes = existing_json.read_bytes()

        # --- Normal cases (must exit 0) ---
        assert_case("no_args_usage", run_cli(bin_path, []), 0, "Usage:")
        assert_case("help_long", run_cli(bin_path, ["--help"]), 0, "Usage:")
        assert_case("help_short", run_cli(bin_path, ["-h"]), 0, "Usage:")
        passed += 3

        if not args.skip_self_test:
            proc = run_cli(bin_path, ["--self-test"], timeout=120)
            assert_case("self_test", proc, 0)
            import re
            summary = re.search(r"^Summary: (\d+)/(\d+) passed\b", proc.stdout, re.MULTILINE)
            if not summary or int(summary[1]) == 0 or summary[1] != summary[2]: raise AssertionError(f"[self_test] missing or incomplete summary: {proc.stdout!r}")
            passed += 1

        assert_case(
            "sfen_1ply_normal",
            run_cli(bin_path, [
                "--sfen", VALID_1PLY_SFEN,
                "--shortest", "--eval", "--sakui-mode", "--sakui-max-pvs", "4",
                "--surplus-policy", "allowed_note",
                "--eval-nodes", "10000", "--no-nominal", "--no-staged-inter",
                "--nominal-nodes", "1000", "--nominal-ms", "100",
                "--nodes", "10000", "--max-depth", "20", "--time-ms", "1000",
                "--threads", "1", "--tt-mb", "4",
            ]),
            0,
            "Verdict : MATE",
        )
        assert_case(
            "sfen_surplus_defect",
            run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, "--surplus-policy", "defect", "--no-nominal"]),
            0,
            "Verdict : MATE",
        )
        assert_case(
            "sfen_surplus_note",
            run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, "--surplus-policy", "note", "--no-nominal"]),
            0,
            "Verdict : MATE",
        )
        # D5-5: an unfinished operational nominal search must report UNKNOWN, never same_as_strict.
        nm_budget = run_cli(bin_path, ["--sfen", NOMINAL_GAP_SFEN, "--nodes", "200000", "--nominal-nodes", "1000"])
        assert_case("nomudaai_budget_unknown", nm_budget, 0,
                    "status=UNKNOWN reason=nominal_budget_exhausted")
        if "method=same_as_strict" in nm_budget.stdout:
            raise AssertionError(f"[nomudaai_budget_unknown] same_as_strict on exhausted budget: {nm_budget.stdout!r}")
        assert_case(
            "nomudaai_disabled_unknown",
            run_cli(bin_path, ["--sfen", NOMINAL_GAP_SFEN, "--nodes", "200000", "--no-nominal"]),
            0,
            "status=UNKNOWN reason=nominal_disabled",
        )
        assert_case(
            "nomudaai_completed_operational",
            run_cli(bin_path, ["--sfen", NOMINAL_GAP_SFEN, "--shortest"], timeout=120),
            0,
            "NoMudaai: plies=9 claim=operational_mudaai_length method=same_as_strict",
        )
        assert_case(
            "sfen_unique",
            run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, "--unique", "--nodes", "10000"]),
            0,
            "Root-move uniqueness check",
        )
        assert_case(
            "usi_normal",
            run_cli(bin_path, ["--usi"], stdin_text="usi\nisready\nquit\n"),
            0,
            "readyok",
        )
        passed += 8

        # --- R2: --verify-cert standalone (TT uninitialized) ---
        assert_verify_json(
            "verify_cert_base01_valid",
            run_cli(bin_path, ["--verify-cert", str(base01)]),
            0,
            "VALID",
            "NONE",
        )
        assert_verify_json(
            "verify_cert_adv01a_invalid",
            run_cli(bin_path, ["--verify-cert", str(adv01a)]),
            1,
            "INVALID",
        )
        assert_verify_json(
            "verify_cert_adv11f_invalid_json",
            run_cli(bin_path, ["--verify-cert", str(adv11f)]),
            1,
            "INVALID",
            "MALFORMED_HEADER_OR_SFEN",
        )
        assert_verify_json(
            "verify_cert_missing_file",
            run_cli(bin_path, ["--verify-cert", str(tmpdir / "does_not_exist.json")]),
            1,
            "INVALID",
            "MALFORMED_HEADER_OR_SFEN",
        )
        assert_verify_json(
            "verify_cert_directory",
            run_cli(bin_path, ["--verify-cert", str(tmpdir)]),
            1,
            "INVALID",
            "MALFORMED_HEADER_OR_SFEN",
        )
        assert_verify_json(
            "verify_cert_nat01_unknown_nodes",
            run_cli(bin_path, ["--verify-cert", str(nat01), "--max-verify-nodes", "1"]),
            2,
            "UNKNOWN",
            "VERIFY_NODE_LIMIT",
        )
        assert_verify_json(
            "verify_cert_bytes_limit_unknown",
            run_cli(bin_path, ["--verify-cert", str(base01), "--max-verify-bytes", "8"]),
            2,
            "UNKNOWN",
            "VERIFY_MEMORY_LIMIT",
        )
        passed += 7

        # --- R2: --export-cert & round-trip --verify-cert ---
        exported_mate = tmpdir / "out_mate.json"
        assert_case(
            "export_cert_mate_new",
            run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, "--export-cert", str(exported_mate)]),
            0,
            "CertOut :",
        )
        assert_verify_json(
            "verify_exported_mate",
            run_cli(bin_path, ["--verify-cert", str(exported_mate)]),
            0,
            "VALID",
            "NONE",
        )

        # Default overwrite prohibited (must exit 2 and preserve existing file contents)
        assert_case(
            "export_cert_refuse_overwrite",
            run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, "--export-cert", str(existing_json)]),
            2,
            stderr_nonempty=True,
        )
        if existing_json.read_bytes() != sentinel_bytes:
            raise AssertionError("existing_json was modified despite missing --force")

        # --force allows atomic overwrite
        assert_case(
            "export_cert_force_overwrite",
            run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, "--export-cert", str(existing_json), "--force"]),
            0,
            "CertOut :",
        )
        assert_verify_json(
            "verify_forced_overwrite",
            run_cli(bin_path, ["--verify-cert", str(existing_json)]),
            0,
            "VALID",
            "NONE",
        )

        # Certificate kinds: ub, nomate, lb
        exported_ub = tmpdir / "out_ub.json"
        assert_case(
            "export_cert_ub",
            run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, "--shortest", "--cert-kind", "ub", "--export-cert", str(exported_ub)]),
            0,
            "kind=value_upper_bound",
        )
        assert_verify_json("verify_exported_ub", run_cli(bin_path, ["--verify-cert", str(exported_ub)]), 0, "VALID", "NONE")

        exported_nomate = tmpdir / "out_nomate.json"
        assert_case(
            "export_cert_nomate",
            run_cli(bin_path, ["--sfen", NO_MATE_SFEN, "--cert-kind", "nomate", "--export-cert", str(exported_nomate)]),
            0,
            "kind=no_mate",
        )
        assert_verify_json("verify_exported_nomate", run_cli(bin_path, ["--verify-cert", str(exported_nomate)]), 0, "VALID", "NONE")

        exported_lb = tmpdir / "out_lb.json"
        assert_case(
            "export_cert_lb",
            run_cli(bin_path, ["--sfen", NO_MATE_SFEN, "--cert-kind", "lb", "--cert-bound", "2", "--export-cert", str(exported_lb)]),
            0,
            "kind=value_lower_bound",
        )
        assert_verify_json("verify_exported_lb", run_cli(bin_path, ["--verify-cert", str(exported_lb)]), 0, "VALID", "NONE")

        # Mismatched --cert-kind mate on NO_MATE position must fail closed without creating file
        failed_mate_out = tmpdir / "should_not_exist.json"
        assert_case(
            "export_cert_mate_on_nomate_fails",
            run_cli(bin_path, ["--sfen", NO_MATE_SFEN, "--cert-kind", "mate", "--export-cert", str(failed_mate_out)]),
            2,
            stderr_nonempty=True,
        )
        if failed_mate_out.exists():
            raise AssertionError("Failed --export-cert created output file unexpectedly")
        passed += 11

        # KT-INSTANT-008: candidate-B arguments must fail closed before the evaluator is connected.
        candidate_invalid = [
            ("candidate_b_ms_missing", ["--candidate-b", "--candidate-b-ms"]),
            ("candidate_b_ms_zero", ["--candidate-b", "--candidate-b-ms", "0"]),
            ("candidate_b_ms_negative", ["--candidate-b", "--candidate-b-ms", "-1"]),
            ("candidate_b_ms_overflow", ["--candidate-b", "--candidate-b-ms", "18446744073709551616"]),
            ("candidate_b_ms_nonnumeric", ["--candidate-b", "--candidate-b-ms", "nan"]),
            ("candidate_b_ms_decimal", ["--candidate-b", "--candidate-b-ms", "1.5"]),
            ("candidate_b_ms_without_enable", ["--candidate-b-ms", "20"]),
            ("candidate_b_with_unique", ["--candidate-b", "--unique"]),
            ("candidate_b_with_export", ["--candidate-b", "--export-cert", str(tmpdir / "b.json")]),
            ("candidate_b_with_verify", ["--candidate-b", "--verify-cert", str(base01)]),
            ("candidate_b_with_self_test", ["--candidate-b", "--self-test"]),
        ]
        for cname, cargs in candidate_invalid:
            proc = run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, *cargs])
            assert_case(cname, proc, 2, stderr_nonempty=True)
            expected_error = (
                "missing value for --candidate-b-ms" if cname == "candidate_b_ms_missing"
                else "invalid integer for --candidate-b-ms" if cname.startswith("candidate_b_ms_") and cname != "candidate_b_ms_without_enable"
                else "--candidate-b-ms requires --candidate-b" if cname == "candidate_b_ms_without_enable"
                else "--candidate-b cannot be combined" if cname in ("candidate_b_with_unique", "candidate_b_with_export")
                else "standalone mode" if cname == "candidate_b_with_verify"
                else "unknown or unexpected argument"  # --self-test in --sfen mode
            )
            if expected_error not in proc.stderr:
                raise AssertionError(f"[{cname}] expected error {expected_error!r}, got {proc.stderr!r}")
            if "Verdict :" in proc.stdout:
                raise AssertionError(f"[{cname}] search ran before argument rejection: {proc.stdout!r}")
            passed += 1

        # Until 009/010, candidate-B valid inputs must not expose a success/result path.
        for cname, cargs, expected_ms in [
            ("candidate_b_gate_default", ["--candidate-b"], 3000),
            ("candidate_b_gate_budget", ["--candidate-b", "--candidate-b-ms", "7"], 7),
            ("candidate_b_gate_shortest", ["--shortest", "--candidate-b"], 3000),
        ]:
            proc = run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, *cargs])
            assert_case(cname, proc, 2, stderr_nonempty=True)
            if ("evaluation is not available until Phase 3-3 integration" not in proc.stderr
                    or f"configured budget {expected_ms} ms" not in proc.stderr):
                raise AssertionError(f"[{cname}] candidate-B arguments did not reach intended gate: {proc.stderr!r}")
            if "Verdict :" in proc.stdout or "Nominal :" in proc.stdout:
                raise AssertionError(f"[{cname}] unconnected evaluator result was exposed: {proc.stdout!r}")
            passed += 1

        # --- Abnormal cases (must fail closed with non-zero exit & non-empty stderr) ---
        abnormal_cases = [
            ("verify_cert_missing_path", ["--verify-cert"], 2),
            ("verify_cert_unknown_flag", ["--verify-cert", str(base01), "--bad-flag"], 2),
            ("verify_cert_bad_scope", ["--verify-cert", str(base01), "--scope", "unknown"], 2),
            ("verify_cert_zero_nodes", ["--verify-cert", str(base01), "--max-verify-nodes", "0"], 2),
            ("export_cert_top_without_sfen", ["--export-cert", str(existing_json)], 2),
            ("cert_kind_top_without_sfen", ["--cert-kind", "mate"], 2),
            ("unknown_top_flag", ["--unknown-flag"], 2),
            ("positional_garbage", ["garbage"], 2),
            ("help_with_extra", ["--help", "--extra"], 2),
            ("short_help_with_extra", ["-h", "extra"], 2),
            ("self_test_with_extra", ["--self-test", "--extra"], 2),
            ("bench_with_extra", ["--bench", "--extra"], 2),
            ("usi_with_extra", ["--usi", "--extra"], 2),
            ("sfen_missing_value", ["--sfen"], 2),
            ("sfen_empty_value", ["--sfen", ""], 2),
            ("sfen_invalid_string", ["--sfen", "invalid sfen string"], 1),
            ("sfen_unknown_flag", ["--sfen", VALID_1PLY_SFEN, "--unknown-opt"], 2),
            ("sfen_unexpected_positional", ["--sfen", VALID_1PLY_SFEN, "extra_pos"], 2),
            ("sfen_verify_cert_mixed", ["--sfen", VALID_1PLY_SFEN, "--verify-cert", str(base01)], 2),
            ("sfen_export_cert_missing_path", ["--sfen", VALID_1PLY_SFEN, "--export-cert"], 2),
            ("sfen_unique_with_export", ["--sfen", VALID_1PLY_SFEN, "--unique", "--export-cert", str(tmpdir / "u.json")], 2),
            ("sfen_bad_cert_kind", ["--sfen", VALID_1PLY_SFEN, "--export-cert", str(tmpdir / "b.json"), "--cert-kind", "bogus"], 2),
            ("sfen_orphan_cert_kind", ["--sfen", VALID_1PLY_SFEN, "--cert-kind", "mate"], 2),
            ("sfen_missing_nodes_val", ["--sfen", VALID_1PLY_SFEN, "--nodes"], 2),
            ("sfen_nodes_alpha", ["--sfen", VALID_1PLY_SFEN, "--nodes", "abc"], 2),
            ("sfen_nodes_trailing", ["--sfen", VALID_1PLY_SFEN, "--nodes", "100abc"], 2),
            ("sfen_nodes_negative", ["--sfen", VALID_1PLY_SFEN, "--nodes", "-5"], 2),
            ("sfen_nodes_zero", ["--sfen", VALID_1PLY_SFEN, "--nodes", "0"], 2),
            ("sfen_threads_zero", ["--sfen", VALID_1PLY_SFEN, "--threads", "0"], 2),
            ("sfen_threads_neg", ["--sfen", VALID_1PLY_SFEN, "--threads", "-1"], 2),
            ("sfen_threads_missing", ["--sfen", VALID_1PLY_SFEN, "--threads"], 2),
            ("sfen_max_depth_zero", ["--sfen", VALID_1PLY_SFEN, "--max-depth", "0"], 2),
            ("sfen_max_depth_missing", ["--sfen", VALID_1PLY_SFEN, "--max-depth"], 2),
            ("sfen_tt_mb_zero", ["--sfen", VALID_1PLY_SFEN, "--tt-mb", "0"], 2),
            ("sfen_tt_mb_missing", ["--sfen", VALID_1PLY_SFEN, "--tt-mb"], 2),
            ("sfen_sakui_pvs_zero", ["--sfen", VALID_1PLY_SFEN, "--sakui-max-pvs", "0"], 2),
            ("sfen_sakui_pvs_missing", ["--sfen", VALID_1PLY_SFEN, "--sakui-max-pvs"], 2),
            ("sfen_eval_nodes_zero", ["--sfen", VALID_1PLY_SFEN, "--eval-nodes", "0"], 2),
            ("sfen_eval_nodes_missing", ["--sfen", VALID_1PLY_SFEN, "--eval-nodes"], 2),
            ("sfen_nominal_nodes_zero", ["--sfen", VALID_1PLY_SFEN, "--nominal-nodes", "0"], 2),
            ("sfen_nominal_nodes_missing", ["--sfen", VALID_1PLY_SFEN, "--nominal-nodes"], 2),
            ("sfen_time_ms_negative", ["--sfen", VALID_1PLY_SFEN, "--time-ms", "-1"], 2),
            ("sfen_time_ms_nan", ["--sfen", VALID_1PLY_SFEN, "--time-ms", "nan"], 2),
            ("sfen_time_ms_inf", ["--sfen", VALID_1PLY_SFEN, "--time-ms", "inf"], 2),
            ("sfen_time_ms_trailing", ["--sfen", VALID_1PLY_SFEN, "--time-ms", "10ms"], 2),
            ("sfen_time_ms_missing", ["--sfen", VALID_1PLY_SFEN, "--time-ms"], 2),
            ("sfen_nominal_ms_negative", ["--sfen", VALID_1PLY_SFEN, "--nominal-ms", "-0.5"], 2),
            ("sfen_nominal_ms_missing", ["--sfen", VALID_1PLY_SFEN, "--nominal-ms"], 2),
            ("sfen_surplus_policy_bad", ["--sfen", VALID_1PLY_SFEN, "--surplus-policy", "bad_value"], 2),
            ("sfen_surplus_policy_missing", ["--sfen", VALID_1PLY_SFEN, "--surplus-policy"], 2),
            ("sfen_unique_with_eval", ["--sfen", VALID_1PLY_SFEN, "--unique", "--eval"], 2),
            ("sfen_unique_with_sakui", ["--sfen", VALID_1PLY_SFEN, "--unique", "--sakui-mode"], 2),
        ]

        for cname, cargs, exp_rc in abnormal_cases:
            assert_case(cname, run_cli(bin_path, cargs), exp_rc, stderr_nonempty=True)
            passed += 1

    print(f"test_cli_args: {passed}/{passed} PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
