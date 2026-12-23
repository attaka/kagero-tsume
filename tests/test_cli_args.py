#!/usr/bin/env python3
"""
CLI argument validation, --verify-cert, and --export-cert regression suite (C-02 / GMN-00 R2).
Zero hardcoded host paths; pass --bin <path/to/kagero_tsume>.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import tempfile
from pathlib import Path
from typing import List, Optional


VALID_1PLY_SFEN = "7lk/9/8G/9/9/9/9/9/9 b G 1"
NO_MATE_SFEN = "9/9/9/9/9/9/9/8k/9 b G 1"
# Synthetic 9-ply mate whose normal-mode PV is 21 plies (nominal search needs budget to shorten it).
NOMINAL_GAP_SFEN = "9/7k1/9/9/9/5+S3/9/9/9 b 2R2GP 1"
# Synthetic 9-ply mate whose strict PV already leaves no piece in hand.
SAME_LINE_SFEN = "7nk/7g1/6PPP/9/9/9/9/9/9 b R2G 1"
# GHI / hand-dominance counterexample cores (counterexamples/ghi_counterexamples.json)
GHI_SFENS = ["9/9/9/7+R1/6gPP/6p1k/6lR1/6GBB/9 b - 1", "9/9/9/7+R1/6gPP/6p1k/6lR1/6GBB/9 b N 1"]
# Public synthetic candidate-B example: D_strict=3, D_nominal=2, 14 certified YES pairs.
CANDIDATE_B_PAIRS_SFEN = "8k/6S2/4R4/6NN1/9/9/9/9/9 b - 1"


def is_sanitized_binary(bin_path: str) -> bool:
    """True when the binary was built with ASan or TSan (runtime symbols are linked in)."""
    data = Path(bin_path).read_bytes()
    return b"__asan_init" in data or b"__tsan_init" in data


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
        # Normal mode: the strict PV is 21 plies, so select_nominal_pv starts at max_depth = 21. The capped
        # probe there is inconclusive and the ascending scan must find the 9-ply nominal mate (1T and 4T).
        for threads in ("1", "4"):
            assert_case(
                f"nomudaai_ascend_from_strict_T{threads}",
                run_cli(bin_path, ["--sfen", NOMINAL_GAP_SFEN, "--nodes", "200000", "--nominal-ms", "60000",
                                  "--threads", threads],
                        timeout=120),
                0,
                "NoMudaai: plies=9 claim=operational_mudaai_length method=nominal_search",
            )
        # same_as_strict: the strict PV leaves no piece in hand, so the defender has nothing better.
        # ~6k nominal nodes, so it does not depend on the time budget.
        assert_case(
            "nomudaai_same_as_strict",
            run_cli(bin_path, ["--sfen", SAME_LINE_SFEN, "--shortest"], timeout=120),
            0,
            "NoMudaai: plies=9 claim=operational_mudaai_length method=same_as_strict",
        )
        # The search must also finish within the default --nominal-ms (3000 ms); natively it takes
        # ~1.5-2.5 s, so under ASan/TSan it always runs out of time. The method is not asserted: the
        # defender prefers a line leaving 2 pieces to the strict PV's 4, found only if time remains.
        if is_sanitized_binary(bin_path):
            print("[SKIP] nomudaai_completed_operational (sanitizer build: depends on the default time budget)")
        else:
            assert_case(
                "nomudaai_completed_operational",
                run_cli(bin_path, ["--sfen", NOMINAL_GAP_SFEN, "--shortest"], timeout=120),
                0,
                "NoMudaai: plies=9 claim=operational_mudaai_length method=",
            )
            passed += 1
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
        passed += 10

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

        bundle_path = tmpdir / "nominal-bundle.json"
        exported = run_cli(bin_path, ["--sfen", CANDIDATE_B_PAIRS_SFEN, "--candidate-b",
                                      "--export-bundle", str(bundle_path), "--json"])
        assert_case("bundle_export_json", exported, 0)
        json.loads(exported.stdout)
        bundle = json.loads(bundle_path.read_text())
        if not bundle.get("proofs"):
            raise AssertionError("[bundle_export_json] exported bundle has no proofs")
        passed += 1

        bundle_path.write_text("preserve")
        failed = run_cli(bin_path, ["--sfen", NO_MATE_SFEN, "--candidate-b",
                                    "--export-bundle", str(bundle_path)])
        assert_case("bundle_export_no_mate", failed, 2, stderr_nonempty=True)
        if bundle_path.read_text() != "preserve":
            raise AssertionError("[bundle_export_no_mate] existing file changed")
        passed += 1

        destination = tmpdir / "existing-bundle-dir"
        destination.mkdir()
        marker = destination / "keep.txt"
        marker.write_text("preserve")
        failed_publish = run_cli(bin_path, ["--sfen", CANDIDATE_B_PAIRS_SFEN, "--candidate-b",
                                            "--export-bundle", str(destination)])
        assert_case("bundle_export_publish_failure", failed_publish, 2, stderr_nonempty=True)
        if marker.read_text() != "preserve":
            raise AssertionError("[bundle_export_publish_failure] existing content changed")
        if list(tmpdir.glob("existing-bundle-dir.tmp.*")):
            raise AssertionError("[bundle_export_publish_failure] temporary file remains")
        passed += 1

        missing_enable = run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN,
                                            "--export-bundle", str(bundle_path)])
        assert_case("bundle_export_requires_candidate", missing_enable, 2, stderr_nonempty=True)
        passed += 1

        # KT-INSTANT-010: explicit activation, stable order and independent convention.
        baseline = run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN])
        assert_case("candidate_b_disabled", baseline, 0)
        if "Nominal :" in baseline.stdout:
            raise AssertionError("[candidate_b_disabled] candidate-B ran without --candidate-b")
        passed += 1

        for cname, cargs in [
            ("candidate_b_normal", ["--candidate-b"]),
            ("candidate_b_budget", ["--candidate-b", "--candidate-b-ms", "7"]),
            ("candidate_b_shortest", ["--shortest", "--candidate-b"]),
            ("candidate_b_without_convention", ["--candidate-b", "--no-nominal"]),
            ("candidate_b_convention_tiny_budget", ["--candidate-b", "--nominal-nodes", "1",
                                                    "--nominal-ms", "1"]),
        ]:
            proc = run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, *cargs])
            assert_case(cname, proc, 0, "Verdict : MATE")
            lines = proc.stdout.splitlines()
            nominal = [i for i, line in enumerate(lines) if line.startswith("Nominal :")]
            if len(nominal) != 1 or "status=CERTIFIED lb=1 ub=1" not in lines[nominal[0]]:
                raise AssertionError(f"[{cname}] missing/incorrect certified Nominal line: {proc.stdout!r}")
            if "pairs=yes:0,no:0,unknown:0 reason=none" not in lines[nominal[0]]:
                raise AssertionError(f"[{cname}] incorrect pair summary: {proc.stdout!r}")
            conventional = [i for i, line in enumerate(lines) if line.startswith("NoMudaai:")]
            if conventional and nominal[0] >= conventional[0]:
                raise AssertionError(f"[{cname}] Nominal must precede NoMudaai: {proc.stdout!r}")
            if lines[0].startswith("Nominal :") or not lines[0].startswith("Verdict :"):
                raise AssertionError(f"[{cname}] previous Verdict line was displaced: {proc.stdout!r}")
            passed += 1

        out_of_scope = run_cli(bin_path, ["--sfen", NO_MATE_SFEN, "--candidate-b"])
        assert_case("candidate_b_no_mate", out_of_scope, 0, "Verdict : NO_MATE")
        if "Nominal : status=UNKNOWN lb=null ub=null pairs=yes:0,no:0,unknown:0 reason=out_of_scope" not in out_of_scope.stdout:
            raise AssertionError(f"[candidate_b_no_mate] incorrect scope result: {out_of_scope.stdout!r}")
        passed += 1

        interrupted_args = ["--sfen", NOMINAL_GAP_SFEN, "--nodes", "1"]
        interrupted_baseline = run_cli(bin_path, interrupted_args)
        interrupted_enabled = run_cli(bin_path, [*interrupted_args, "--candidate-b"])
        assert_case("candidate_b_ordinary_rc_unchanged", interrupted_enabled, interrupted_baseline.returncode)
        if interrupted_enabled.stdout.count("Nominal :") != 1:
            raise AssertionError("[candidate_b_ordinary_rc_unchanged] expected exactly one candidate-B line")
        if "Verdict : UNKNOWN" in interrupted_baseline.stdout and (
            "Nominal : status=UNKNOWN lb=null ub=null" not in interrupted_enabled.stdout):
            raise AssertionError("[candidate_b_ordinary_rc_unchanged] interrupted search leaked a claim")
        passed += 1


        # KT-INSTANT-011: entire stdout must be one kagero.result.v1 JSON object.
        def assert_result_json(name: str, sfen: str, flags: List[str], expected_rc: int = 0) -> dict:
            proc = run_cli(bin_path, ["--sfen", sfen, "--json", *flags])
            assert_case(name, proc, expected_rc)
            try:
                result = json.loads(proc.stdout)
            except json.JSONDecodeError as exc:
                raise AssertionError(f"[{name}] stdout is not exactly one JSON object: {proc.stdout!r}") from exc
            if not isinstance(result, dict) or result.get("format") != "kagero.result.v1":
                raise AssertionError(f"[{name}] unexpected format: {result!r}")
            if set(result) != {"format", "verdict", "strict", "nominal", "convention", "sakui", "evidence", "stats"}:
                raise AssertionError(f"[{name}] unexpected JSON keys: {result!r}")
            stats = result["stats"]
            for key in ("nodes", "tt_hits", "mate1_hits", "mudaai_skips", "tca_bumps", "loop_cuts", "inter_nodes",
                        "search_ms", "verify_ms", "elapsed_ms", "nps", "peak_rss_kb", "threads", "tt_mb",
                        "node_limit", "time_limit_ms"):
                if not isinstance(stats.get(key), (int, float)) or isinstance(stats.get(key), bool) or stats[key] < (-1 if key == "peak_rss_kb" else 0):
                    raise AssertionError(f"[{name}] bad stats.{key}: {stats!r}")
            if stats["threads"] < 1 or stats["tt_mb"] < 1:
                raise AssertionError(f"[{name}] bad run settings in stats: {stats!r}")
            if result["verdict"] not in {"MATE", "NO_MATE", "UNKNOWN"}:
                raise AssertionError(f"[{name}] unknown verdict: {result!r}")
            for field in ("strict", "nominal", "convention", "sakui"):
                if not isinstance(result[field], dict) or "status" not in result[field] or "reason" not in result[field]:
                    raise AssertionError(f"[{name}] incomplete {field}: {result!r}")
            nominal = result["nominal"]
            if not isinstance(nominal["pairs"], dict) or set(nominal["pairs"]) != {"yes", "no", "unknown"}:
                raise AssertionError(f"[{name}] invalid pair counts: {nominal!r}")
            if not all(isinstance(n, int) and n >= 0 for n in nominal["pairs"].values()):
                raise AssertionError(f"[{name}] invalid pair count types: {nominal!r}")
            if not isinstance(nominal["pv_usi"], list) or not isinstance(result["strict"]["pv_usi"], list):
                raise AssertionError(f"[{name}] invalid PV list types: {result!r}")
            if not isinstance(result["evidence"], list):
                raise AssertionError(f"[{name}] invalid evidence: {result!r}")
            if result["convention"]["status"] not in {"OPERATIONAL", "UNKNOWN"} or result["sakui"]["status"] not in {"OPERATIONAL", "UNKNOWN"}:
                raise AssertionError(f"[{name}] operational fields made invalid proof claims: {result!r}")
            for rec in result["evidence"]:
                if not {"pair_id", "parent_sfen", "interposition", "capture", "v_base",
                        "v_pair", "verdict", "reason"} <= set(rec):
                    raise AssertionError(f"[{name}] invalid evidence record: {rec!r}")
                if not all(isinstance(rec[k], list) and len(rec[k]) == 2 for k in ("v_base", "v_pair")):
                    raise AssertionError(f"[{name}] malformed evidence bounds: {rec!r}")
            return result

        disabled = assert_result_json("json_disabled", VALID_1PLY_SFEN, [])
        if (disabled["nominal"]["status"], disabled["nominal"]["reason"]) != ("UNKNOWN", "nominal_disabled"):
            raise AssertionError(f"[json_disabled] nominal accidentally activated: {disabled!r}")
        if disabled["evidence"] or disabled["nominal"]["lb"] is not None or disabled["nominal"]["ub"] is not None:
            raise AssertionError("[json_disabled] unverified nominal claims")
        if disabled["strict"]["status"] != "UB_ONLY" or disabled["strict"]["plies"] != 1:
            raise AssertionError(f"[json_disabled] strict upper bound was overclaimed: {disabled!r}")
        passed += 1

        enabled = assert_result_json("json_candidate_enabled", VALID_1PLY_SFEN, ["--candidate-b"])
        if (enabled["nominal"]["status"], enabled["nominal"]["lb"], enabled["nominal"]["ub"]) != ("CERTIFIED", 1, 1):
            raise AssertionError(f"[json_candidate_enabled] expected independently verified value: {enabled!r}")
        if enabled["nominal"]["pairs"] != {"yes": 0, "no": 0, "unknown": 0}:
            raise AssertionError(f"[json_candidate_enabled] unexpected pair summary: {enabled!r}")
        if enabled["strict"]["status"] != disabled["strict"]["status"]:
            raise AssertionError("[json_candidate_enabled] ordinary strict status changed")
        passed += 1

        rich = assert_result_json("json_candidate_with_evidence",
                                  CANDIDATE_B_PAIRS_SFEN, ["--candidate-b"])
        if rich["nominal"]["status"] != "CERTIFIED" or (rich["nominal"]["lb"], rich["nominal"]["ub"]) != (2, 2):
            raise AssertionError(f"[json_candidate_with_evidence] unexpected nominal bounds: {rich!r}")
        if rich["nominal"]["pairs"] != {"yes": 14, "no": 0, "unknown": 0}:
            raise AssertionError(f"[json_candidate_with_evidence] unexpected pair classifications: {rich!r}")
        if len(rich["evidence"]) != 14 or any(rec["verdict"] != "YES" for rec in rich["evidence"]):
            raise AssertionError(f"[json_candidate_with_evidence] invalid verified evidence: {rich!r}")
        passed += 1


        # Exercise the same synthetic interposition position in both search
        # modes and with different thread counts. Compare proof claims rather
        # than PV order, which may legitimately depend on scheduling.
        for shortest in (False, True):
            for threads in (1, 4):
                name = f"synthetic_matrix_shortest_{shortest}_threads_{threads}"
                opts = ["--candidate-b", "--threads", str(threads)]
                if shortest:
                    opts.append("--shortest")
                result = assert_result_json(name, CANDIDATE_B_PAIRS_SFEN, opts)
                expected_strict = "CERTIFIED" if shortest else "UB_ONLY"
                if (result["verdict"] != "MATE" or
                    result["strict"]["status"] != expected_strict or
                    result["strict"]["plies"] != 3 or
                    result["nominal"]["status"] != "CERTIFIED" or
                    (result["nominal"]["lb"], result["nominal"]["ub"]) != (2, 2) or
                    result["nominal"]["pairs"] != {"yes": 14, "no": 0, "unknown": 0} or
                    len(result["evidence"]) != 14 or
                    any(rec["verdict"] != "YES" for rec in result["evidence"])):
                    raise AssertionError(f"[{name}] inconsistent proof result: {result!r}")
                passed += 1

        shortest_result = assert_result_json("json_candidate_shortest", VALID_1PLY_SFEN,
                                             ["--shortest", "--candidate-b", "--no-nominal"])
        if shortest_result["nominal"]["status"] != "CERTIFIED" or shortest_result["convention"]["status"] != "UNKNOWN":
            raise AssertionError(f"[json_candidate_shortest] nominal and convention not independent: {shortest_result!r}")
        if shortest_result["strict"]["status"] not in {"CERTIFIED", "UB_ONLY"}:
            raise AssertionError(f"[json_candidate_shortest] invalid strict status: {shortest_result!r}")
        passed += 1

        no_mate_json = assert_result_json("json_no_mate", NO_MATE_SFEN, [])
        if no_mate_json["verdict"] != "NO_MATE" or no_mate_json["strict"]["plies"] != "inf":
            raise AssertionError(f"[json_no_mate] unexpected no-mate semantics: {no_mate_json!r}")
        if no_mate_json["strict"]["pv_usi"] or no_mate_json["nominal"]["reason"] != "nominal_disabled":
            raise AssertionError(f"[json_no_mate] leaked unproven PV or activated candidate: {no_mate_json!r}")
        passed += 1

        no_mate_candidate = assert_result_json("json_no_mate_candidate", NO_MATE_SFEN, ["--candidate-b"])
        if no_mate_candidate["nominal"]["status"] != "UNKNOWN" or no_mate_candidate["nominal"]["reason"] != "out_of_scope":
            raise AssertionError(f"[json_no_mate_candidate] incorrect scope: {no_mate_candidate!r}")
        passed += 1

        interrupted_json = assert_result_json("json_interrupted", NOMINAL_GAP_SFEN,
                                               ["--nodes", "1", "--candidate-b"],
                                               interrupted_baseline.returncode)
        if interrupted_json["verdict"] == "UNKNOWN":
            if interrupted_json["strict"]["status"] != "UNKNOWN":
                raise AssertionError(f"[json_interrupted] unsupported strict claim: {interrupted_json!r}")
            if interrupted_json["nominal"]["status"] != "UNKNOWN" or interrupted_json["nominal"]["lb"] is not None or interrupted_json["evidence"]:
                raise AssertionError(f"[json_interrupted] unverified nominal claims: {interrupted_json!r}")
        passed += 1

        for cname, flags in [
            ("json_unique_rejected", ["--unique"]),
            ("json_eval_rejected", ["--eval"]),
            ("json_export_cert_rejected", ["--export-cert", str(tmpdir / "json-cert.json")]),
        ]:
            proc = run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, "--json", *flags])
            assert_case(cname, proc, 2, stderr_nonempty=True)
            if proc.stdout or "cannot be combined" not in proc.stderr:
                raise AssertionError(f"[{cname}] mixed output or unsupported mode: {proc.stdout!r} {proc.stderr!r}")
            passed += 1
        if (tmpdir / "json-cert.json").exists():
            raise AssertionError("[json_export_cert_rejected] created a file in unsupported combined mode")

        bad_json_sfen = run_cli(bin_path, ["--sfen", "invalid sfen string", "--json"])
        assert_case("json_bad_sfen_diagnostics", bad_json_sfen, 1, stderr_nonempty=True)
        if bad_json_sfen.stdout:
            raise AssertionError("[json_bad_sfen_diagnostics] diagnostics written to stdout")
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
            ("verify_completeness_missing_path", ["--verify-completeness"], 2),
            ("verify_completeness_unknown_flag", ["--verify-completeness", str(base01), "--bogus"], 2),
            ("verify_completeness_invalid_scope", ["--verify-completeness", str(base01), "--scope", "bad"], 2),
            ("verify_completeness_invalid_nodes", ["--verify-completeness", str(base01), "--max-verify-nodes", "0"], 2),
            ("verify_completeness_with_sfen", ["--sfen", VALID_1PLY_SFEN, "--verify-completeness", str(base01)], 2),
        ]

        for cname, cargs, exp_rc in abnormal_cases:
            assert_case(cname, run_cli(bin_path, cargs), exp_rc, stderr_nonempty=True)
            passed += 1

        # --- Phase 4-3: --verify-completeness standalone (Zero-Trust, TT uninitialized) ---
        def assert_verify_completeness_json(
            name: str,
            proc: subprocess.CompletedProcess[str],
            expected_rc: int,
            expected_status: str,
            expected_failure: Optional[str] = None,
            expected_verdict: Optional[str] = None,
        ) -> None:
            if proc.returncode != expected_rc:
                raise AssertionError(
                    f"[{name}] expected rc={expected_rc}, got {proc.returncode}\n"
                    f"stdout={proc.stdout!r}\nstderr={proc.stderr!r}"
                )
            lines = [ln for ln in proc.stdout.splitlines() if ln.strip()]
            if not lines:
                raise AssertionError(f"[{name}] empty stdout JSON")
            data = json.loads(lines[-1])
            if data.get("status") != expected_status:
                raise AssertionError(f"[{name}] expected status={expected_status}, got {data!r}")
            if expected_failure is not None and data.get("failure_kind") != expected_failure:
                raise AssertionError(f"[{name}] expected failure_kind={expected_failure}, got {data!r}")
            if expected_verdict is not None and data.get("verdict") != expected_verdict:
                raise AssertionError(f"[{name}] expected verdict={expected_verdict}, got {data!r}")

        dk_cert_path = tmpdir / "comp_dk.json"
        dk_cert_obj = {
            "format_version": "kagero.completeness.v1",
            "root_sfen": "8k/9/7GP/9/9/9/9/9/K8 b - 1",
            "attacker": "black",
            "ruleset": "core_v1",
            "surplus_policy": "defect",
            "main_pv": ["1c1b+"],
            "verdict": {
                "status": "Unknown",
                "reason": "unsupported_ruleset",
                "defects": 0,
                "notes": 0,
                "unknown": 3,
                "coverage": {
                    "attacker_nodes": 0,
                    "defender_nodes": 0,
                },
                "coverage_complete": False,
                "two_kings": True,
            },
            "findings": [],
            "unknown_branches": [{"path": [], "reason": "unsupported_ruleset"}],
            "evaluations": {},
            "proofs": {},
        }
        dk_cert_path.write_text(json.dumps(dk_cert_obj), encoding="utf-8")
        assert_verify_completeness_json(
            "verify_completeness_dk_valid",
            run_cli(bin_path, ["--verify-completeness", str(dk_cert_path)]),
            0,
            "VALID",
            "NONE",
            "Unknown",
        )
        tampered_dk = json.loads(json.dumps(dk_cert_obj))
        tampered_dk["verdict"]["two_kings"] = False
        tampered_dk_path = tmpdir / "comp_dk_tampered.json"
        tampered_dk_path.write_text(json.dumps(tampered_dk), encoding="utf-8")
        assert_verify_completeness_json(
            "verify_completeness_dk_tampered",
            run_cli(bin_path, ["--verify-completeness", str(tampered_dk_path)]),
            1,
            "INVALID",
        )
        bad_ver_obj = dict(dk_cert_obj)
        bad_ver_obj["format_version"] = "kagero.completeness.v99"
        bad_ver_path = tmpdir / "comp_bad_ver.json"
        bad_ver_path.write_text(json.dumps(bad_ver_obj), encoding="utf-8")
        assert_verify_completeness_json(
            "verify_completeness_unsupported_version",
            run_cli(bin_path, ["--verify-completeness", str(bad_ver_path)]),
            2,
            "UNKNOWN",
            "UNSUPPORTED_FORMAT_VERSION",
        )
        bad_rules_obj = dict(dk_cert_obj)
        bad_rules_obj["ruleset"] = "future_v2"
        bad_rules_path = tmpdir / "comp_bad_rules.json"
        bad_rules_path.write_text(json.dumps(bad_rules_obj), encoding="utf-8")
        assert_verify_completeness_json(
            "verify_completeness_unsupported_ruleset",
            run_cli(bin_path, ["--verify-completeness", str(bad_rules_path)]),
            2,
            "UNKNOWN",
            "UNSUPPORTED_PROFILE",
        )
        assert_verify_completeness_json(
            "verify_completeness_missing_file",
            run_cli(bin_path, ["--verify-completeness", str(tmpdir / "no_such_comp.json")]),
            1,
            "INVALID",
            "MALFORMED_HEADER_OR_SFEN",
        )
        assert_verify_completeness_json(
            "verify_completeness_directory",
            run_cli(bin_path, ["--verify-completeness", str(tmpdir)]),
            1,
            "INVALID",
            "MALFORMED_HEADER_OR_SFEN",
        )
        assert_verify_completeness_json(
            "verify_completeness_bytes_limit",
            run_cli(bin_path, ["--verify-completeness", str(dk_cert_path), "--max-verify-bytes", "16"]),
            2,
            "UNKNOWN",
            "VERIFY_MEMORY_LIMIT",
        )
        passed += 7

        phase4c_bin = Path(bin_path).resolve().parent / "build_test" / "test_phase4c"
        if phase4c_bin.is_file():
            comp1_path = tmpdir / "comp1_complete.json"
            gen = subprocess.run([str(phase4c_bin), "--write-cli-fixture", str(comp1_path)],
                                 capture_output=True, text=True, timeout=30)
            if gen.returncode != 0:
                raise AssertionError(f"test_phase4c --write-cli-fixture failed: {gen.stderr}")
            assert_verify_completeness_json(
                "verify_completeness_comp1_valid",
                run_cli(bin_path, ["--verify-completeness", str(comp1_path)]),
                0,
                "VALID",
                "NONE",
                "Complete",
            )
            assert_verify_completeness_json(
                "verify_completeness_comp1_internal",
                run_cli(bin_path, ["--verify-completeness", str(comp1_path), "--scope", "internal"]),
                0,
                "VALID",
                "NONE",
                "Complete",
            )
            assert_verify_completeness_json(
                "verify_completeness_dk_core_v1",
                run_cli(bin_path, ["--verify-completeness", str(dk_cert_path), "--scope", "core_v1"]),
                0,
                "VALID",
                "NONE",
                "Unknown",
            )
            assert_verify_completeness_json(
                "verify_completeness_comp1_node_limit",
                run_cli(bin_path, ["--verify-completeness", str(comp1_path), "--max-verify-nodes", "1"]),
                2,
                "UNKNOWN",
                "VERIFY_NODE_LIMIT",
            )
            comp1_tampered = tmpdir / "comp1_tampered.json"
            comp1_tampered.write_text(
                comp1_path.read_text(encoding="utf-8").replace('"Complete"', '"Incomplete"', 1),
                encoding="utf-8",
            )
            assert_verify_completeness_json(
                "verify_completeness_comp1_tampered",
                run_cli(bin_path, ["--verify-completeness", str(comp1_tampered)]),
                1,
                "INVALID",
            )
            passed += 4

    # Phase 6: ablation switches change search effort only, never a verdict (docs/PHASE6_SPEC.md §3).
    def verdict_key(proc: subprocess.CompletedProcess[str]) -> str:
        m = re.search(r"^Verdict : (\S+)(?: \(verified=(\w+), plies=(\d+)(?:, shortest=(\w+))?\))?", proc.stdout, re.M)
        if not m:
            raise AssertionError(f"[ablation] no Verdict line: {proc.stdout!r}")
        if m.group(1) == "MATE" and m.group(2) != "YES":
            raise AssertionError(f"[ablation] unverified mate: {m.group(0)}")
        return m.group(0)

    ablation_positions = [VALID_1PLY_SFEN, NO_MATE_SFEN, CANDIDATE_B_PAIRS_SFEN, NOMINAL_GAP_SFEN] + GHI_SFENS
    ablation_sets = ["tca", "mate1", "hysteresis", "portfolio", "hand-dom", "bhand-dom", "staged-inter",
                     "tca,mate1,hysteresis,portfolio,hand-dom,bhand-dom,staged-inter"]
    for sfen in ablation_positions:
        base_proc = run_cli(bin_path, ["--sfen", sfen, "--shortest", "--no-nominal"], timeout=120)
        base_key = verdict_key(base_proc)
        for opts in ablation_sets:
            for threads in ("1", "4"):
                proc = run_cli(bin_path, ["--sfen", sfen, "--shortest", "--no-nominal", "--threads", threads,
                                          "--opt-off", opts], timeout=120)
                assert_case(f"ablation_{opts}_{threads}T", proc, base_proc.returncode)
                # A budget stop (UNKNOWN, node_limit) is fail-closed and not comparable (spec §3).
                if "Verdict : UNKNOWN (reason=node_limit)" in proc.stdout and "UNKNOWN" not in base_key:
                    passed += 1
                    continue
                # A shortest search cut short by its budget reports a longer verified mate with shortest=NO.
                # That is an honest upper bound (plies >= the proven shortest), not a changed verdict (spec §3).
                bm = re.match(r"Verdict : MATE \(verified=YES, plies=(\d+), shortest=YES\)", base_key)
                pm = re.match(r"Verdict : MATE \(verified=YES, plies=(\d+), shortest=NO\)", verdict_key(proc))
                if bm and pm and int(pm.group(1)) >= int(bm.group(1)):
                    passed += 1
                    continue
                if verdict_key(proc) != base_key:
                    raise AssertionError(
                        f"[ablation_{opts}_{threads}T] verdict changed: {verdict_key(proc)!r} != {base_key!r} "
                        f"for {sfen}")
                passed += 1
    assert_case("opt_off_unknown_name", run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, "--opt-off", "bogus"]),
                2, stderr_nonempty=True)
    assert_case("opt_off_missing_value", run_cli(bin_path, ["--sfen", VALID_1PLY_SFEN, "--opt-off"]),
                2, stderr_nonempty=True)
    passed += 2

    print(f"test_cli_args: {passed}/{passed} PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
