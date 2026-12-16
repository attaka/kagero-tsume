#!/usr/bin/env python3
"""
CLI argument validation & exit-code regression suite (C-02).
Zero hardcoded host paths; pass --bin <path/to/kagero_tsume>.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import tempfile
from pathlib import Path
from typing import List, Optional


VALID_1PLY_SFEN = "7lk/9/8G/9/9/9/9/9/9 b G 1"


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


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", required=True, help="Path to kagero_tsume binary")
    ap.add_argument("--skip-self-test", action="store_true", help="Skip slow --self-test if covered elsewhere")
    args = ap.parse_args()

    bin_path = os.fspath(args.bin)
    if not os.path.exists(bin_path):
        raise SystemExit(f"Binary not found: {bin_path}")

    passed = 0

    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as tf:
        tf.write("{}\n")
        existing_json = tf.name

    try:
        # --- Normal cases (must exit 0) ---
        assert_case("no_args_usage", run_cli(bin_path, []), 0, "Usage:")
        assert_case("help_long", run_cli(bin_path, ["--help"]), 0, "Usage:")
        assert_case("help_short", run_cli(bin_path, ["-h"]), 0, "Usage:")
        passed += 3

        if not args.skip_self_test:
            assert_case("self_test", run_cli(bin_path, ["--self-test"], timeout=120), 0, "52/52")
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
        passed += 5

        # --- Abnormal cases (must fail closed with non-zero exit & non-empty stderr) ---
        abnormal_cases = [
            ("verify_cert_nonexistent", ["--verify-cert", "/nonexistent/cert.json"], 2),
            ("verify_cert_existing", ["--verify-cert", existing_json], 2),
            ("export_cert_top", ["--export-cert", existing_json], 2),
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
            ("sfen_export_cert_nested", ["--sfen", VALID_1PLY_SFEN, "--export-cert", existing_json], 2),
            ("sfen_verify_cert_nested", ["--sfen", VALID_1PLY_SFEN, "--verify-cert", existing_json], 2),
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

    finally:
        try:
            Path(existing_json).unlink(missing_ok=True)
        except OSError:
            pass

    print(f"test_cli_args: {passed}/{passed} PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
