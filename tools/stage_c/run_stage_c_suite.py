#!/usr/bin/env python3
"""
Stage C Independent Per-ID Re-Verification Runner (C-06).
- Extracts all inputs via `git archive` (zero reliance on untracked files or hardcoded host paths).
- Supports per-ID execution via `--items <comma-separated IDs | all>`.
- Strict classification: ONLY verified zero-error completions are `PASS`.
  `UNKNOWN`, `TIMEOUT`, `SKIP`, `NOT_RUN` are NEVER mapped to `PASS`.
"""

from __future__ import annotations

import argparse
import ast
import json
import os
import re
import shutil
import subprocess
import tempfile
import time
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple


ALL_ITEMS = [
    "REPRO_LOCK",
    "CLI_ARGS",
    "BUILD_PLAIN",
    "BUILD_PGO",
    "BUILD_NDEBUG",
    "ORACLE_SPECIAL_PATH",
    "SAN_ASAN_UBSAN",
    "SAN_TSAN",
    "STRESS_4T_8T",
    "CERT_REPRO",
    "C03_PROBE",
    "MUTATIONS_35",
    "CDX_NEG_TESTS",
    "AGY-03",
    "AGY-04",
    "AGY-06",
    "AGY-10",
    "AGY-11",
    "AGY-12",
    "RULING-01",
    "RULING-02",
    "RULING-03",
    "RULING-04",
    "RULING-05",
    "RULING-06",
    "RULING-07",
    "RULING-08",
    "RULING-09",
    "RULING-10",
    "D27",
    "D35",
    "D43",
    "D59",
]

DEEP_IDS = {
    "D27": ("D27_corridor_3G4SP", 27),
    "D35": ("D35_corridor_frontier", 35),
    "D43": ("D43_z206", 43),
    "D59": ("D59_okamura_2004", 59),
}

EXPECTED_PHASE2_MIN_ASSERTIONS = {
    "2a": 179,
    "2b": 237,
    "2c": 44,
    "2d": 81,
    "2e": 36,
    "2f": 51,
}


def check_phase2_output(letter: str, rc: int, out: str, expected_mode: str) -> Tuple[bool, int]:
    key = f"2{letter}"
    min_cnt = EXPECTED_PHASE2_MIN_ASSERTIONS[key]
    m_sum = re.search(
        rf"\[TEST_SUMMARY\]\s+suite=test_phase2{letter}\s+build_mode={expected_mode}\s+assertions_checked=(\d+)",
        out,
    )
    cnt = int(m_sum.group(1)) if m_sum else -1
    ok = (rc == 0 and cnt >= min_cnt)
    m_fail = re.search(r"\bfail=(\d+)", out)
    if m_fail and int(m_fail.group(1)) != 0:
        ok = False
    if letter in ("a", "b"):
        if "ALL PASSED" not in out:
            ok = False
    else:
        if "FAIL=0" not in out:
            ok = False
    return ok, cnt


def check_cpp_suite_summary(rc: int, out: str, suite_name: str, expected_mode: str = "PLAIN") -> bool:
    m_sum = re.search(
        rf"\[TEST_SUMMARY\]\s+suite={re.escape(suite_name)}\s+build_mode={expected_mode}\s+assertions_checked=(\d+)",
        out,
    )
    return rc == 0 and "ALL PASSED" in out and m_sum is not None and int(m_sum.group(1)) > 0


TOTAL_SHOGI_PIECES = {"P": 18, "L": 4, "N": 4, "S": 4, "G": 4, "B": 2, "R": 2}
PIECE_ORDER = ("R", "B", "G", "S", "N", "L", "P")


def canonical_remaining_position(sfen: str) -> Optional[Tuple[str, str, Tuple[int, ...], Tuple[int, ...]]]:
    parts = sfen.strip().split()
    if len(parts) < 3 or len(parts) > 4:
        return None
    board_str, turn_str, hand_str = parts[0], parts[1], parts[2]
    if turn_str not in ("b", "w"):
        return None
    ranks = board_str.split("/")
    if len(ranks) != 9:
        return None
    board_cnt = {p: 0 for p in PIECE_ORDER}
    for rank in ranks:
        files = 0
        i = 0
        while i < len(rank):
            ch = rank[i]
            if ch == "+":
                i += 1
                if i >= len(rank):
                    return None
                ch = rank[i]
                if ch.upper() not in ("P", "L", "N", "S", "B", "R"):
                    return None
                board_cnt[ch.upper()] += 1
                files += 1
            elif "1" <= ch <= "9":
                files += int(ch)
            elif ch.upper() in TOTAL_SHOGI_PIECES or ch.upper() == "K":
                if ch.upper() in board_cnt:
                    board_cnt[ch.upper()] += 1
                files += 1
            else:
                return None
            i += 1
        if files != 9:
            return None

    black_hand = {p: 0 for p in PIECE_ORDER}
    explicit_white = {p: 0 for p in PIECE_ORDER}
    if hand_str != "-":
        num_buf = ""
        for ch in hand_str:
            if ch.isdigit():
                num_buf += ch
            elif ch.upper() in TOTAL_SHOGI_PIECES:
                cnt = int(num_buf) if num_buf else 1
                if cnt <= 0:
                    return None
                num_buf = ""
                if ch.isupper():
                    black_hand[ch] += cnt
                else:
                    explicit_white[ch.upper()] += cnt
            else:
                return None
        if num_buf:
            return None

    rem_white = []
    for p in PIECE_ORDER:
        if board_cnt[p] + black_hand[p] + explicit_white[p] > TOTAL_SHOGI_PIECES[p]:
            return None
        rem_white.append(TOTAL_SHOGI_PIECES[p] - board_cnt[p] - black_hand[p])
    return (board_str, turn_str, tuple(black_hand[p] for p in PIECE_ORDER), tuple(rem_white))


def verify_exported_cert_binding(
    cert_path: Path,
    expected_sfen: str,
    expected_kind: str,
    expected_claim: str,
    expected_plies: int,
    verify_payload: Dict[str, Any],
) -> Tuple[bool, str]:
    if not cert_path.is_file():
        return False, f"missing exported cert: {cert_path}"
    try:
        cert_obj = json.loads(cert_path.read_text(encoding="utf-8"))
    except Exception as exc:
        return False, f"invalid exported cert JSON: {exc}"
    if not isinstance(cert_obj, dict):
        return False, "exported cert JSON root is not object"
    ruleset = cert_obj.get("ruleset")
    if not isinstance(ruleset, dict) or ruleset.get("defender_hand_mode") != "remaining":
        return False, f"unexpected defender_hand_mode in cert ruleset: {ruleset!r}"
    if cert_obj.get("attacker") != "black":
        return False, f"unexpected attacker in cert: {cert_obj.get('attacker')!r}"
    got_pos = canonical_remaining_position(str(cert_obj.get("initial_sfen", "")))
    exp_pos = canonical_remaining_position(expected_sfen)
    if got_pos is None or exp_pos is None or got_pos != exp_pos:
        return False, (
            f"cert initial_sfen mismatch: got={cert_obj.get('initial_sfen')!r} "
            f"expected={expected_sfen!r}"
        )
    if cert_obj.get("initial_history_moves") != []:
        return False, f"non-empty initial_history_moves: {cert_obj.get('initial_history_moves')!r}"
    if cert_obj.get("certificate_kind") != expected_kind:
        return False, (
            f"cert certificate_kind mismatch: got={cert_obj.get('certificate_kind')!r} "
            f"expected={expected_kind!r}"
        )
    if verify_payload.get("certificate_kind") != expected_kind:
        return False, (
            f"verifier certificate_kind mismatch: got={verify_payload.get('certificate_kind')!r} "
            f"expected={expected_kind!r}"
        )
    if cert_obj.get("claim") != expected_claim:
        return False, f"cert claim mismatch: got={cert_obj.get('claim')!r} expected={expected_claim!r}"
    if verify_payload.get("status") != "VALID" or verify_payload.get("failure_kind") != "NONE":
        return False, (
            f"verifier rejected cert: status={verify_payload.get('status')!r} "
            f"failure_kind={verify_payload.get('failure_kind')!r}"
        )
    if expected_kind == "mate":
        if cert_obj.get("bound_plies") is not None:
            return False, f"mate cert must have bound_plies=null, got {cert_obj.get('bound_plies')!r}"
    elif expected_kind == "value_upper_bound":
        if cert_obj.get("bound_plies") != expected_plies:
            return False, (
                f"ub cert bound_plies mismatch: got={cert_obj.get('bound_plies')!r} "
                f"expected={expected_plies!r}"
            )
    if verify_payload.get("proven_upper_bound") != expected_plies:
        return False, (
            f"verifier proven_upper_bound mismatch: got={verify_payload.get('proven_upper_bound')!r} "
            f"expected={expected_plies!r}"
        )
    return True, "OK"


DEEP_STATUS_PRIORITY = ("FAIL", "TIMEOUT", "UNKNOWN", "PASS")


def aggregate_deep_statuses(mate_status: str, shortest_status: str) -> str:
    for st in DEEP_STATUS_PRIORITY:
        if mate_status == st or shortest_status == st:
            return st
    return "FAIL"


def extract_archive(repo: Path, commit: str, dest: Path) -> None:
    dest.mkdir(parents=True, exist_ok=True)
    tar_bytes = subprocess.check_output(["git", "-C", str(repo), "archive", commit])
    subprocess.run(["tar", "-xf", "-", "-C", str(dest)], input=tar_bytes, check=True)


def run_cmd(
    cmd: List[str],
    cwd: Path,
    log_path: Path,
    env_extra: Optional[Dict[str, str]] = None,
    timeout: int = 300,
    append: bool = False,
) -> Tuple[int, str, float]:
    env = os.environ.copy()
    if env_extra:
        env.update(env_extra)
    t0 = time.perf_counter()
    mode = "a" if append else "w"
    try:
        p = subprocess.run(cmd, cwd=str(cwd), env=env, capture_output=True, text=True, timeout=timeout)
        elapsed_ms = (time.perf_counter() - t0) * 1000.0
        combined = p.stdout + p.stderr
        log_path.parent.mkdir(parents=True, exist_ok=True)
        with log_path.open(mode, encoding="utf-8") as f:
            f.write(f"$ {' '.join(cmd)}\n")
            f.write(combined)
            f.write(f"\n[exit={p.returncode} elapsed_ms={elapsed_ms:.1f}]\n\n")
        return p.returncode, combined, elapsed_ms
    except subprocess.TimeoutExpired as e:
        elapsed_ms = (time.perf_counter() - t0) * 1000.0
        out = (e.stdout or "") if isinstance(e.stdout, str) else ""
        err = (e.stderr or "") if isinstance(e.stderr, str) else ""
        log_path.parent.mkdir(parents=True, exist_ok=True)
        with log_path.open(mode, encoding="utf-8") as f:
            f.write(f"$ {' '.join(cmd)}\n{out}{err}\n[TIMEOUT after {timeout}s]\n\n")
        return 124, out + err, elapsed_ms


def parse_deep_sfens(oracle_dir: Path) -> Dict[str, str]:
    suite_py = oracle_dir / "oracle" / "tests" / "deep_ply_35_suite.py"
    tree = ast.parse(suite_py.read_text(encoding="utf-8"))
    target_names = {v[0]: k for k, v in DEEP_IDS.items()}
    found: Dict[str, str] = {}
    for node in ast.walk(tree):
        if isinstance(node, ast.Dict):
            keys = [k.value if isinstance(k, ast.Constant) else None for k in node.keys]
            if "id" in keys and "sfen" in keys:
                id_node = node.values[keys.index("id")]
                id_val = id_node.value if isinstance(id_node, ast.Constant) else None
                if id_val in target_names:
                    sfen_val = ast.literal_eval(node.values[keys.index("sfen")])
                    found[target_names[id_val]] = sfen_val
    if set(found) != set(DEEP_IDS):
        raise RuntimeError(f"Failed to extract all 4 deep-ply SFENs from {suite_py}: {found.keys()}")
    return found


def compile_phase2_tests(kt_dir: Path, build_dir: Path, tag: str, extra_flags: List[str]) -> Path:
    out_dir = build_dir / f"phase2_{tag}"
    out_dir.mkdir(parents=True, exist_ok=True)
    proof_srcs = sorted(str(p) for p in (kt_dir / "src" / "proof").glob("*.cpp"))
    for letter in "abcdef":
        cmd = [
            "clang++",
            "-std=c++20",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-pthread",
            *extra_flags,
            f"-I{kt_dir / 'src'}",
            f"-I{kt_dir / 'tests'}",
            str(kt_dir / "tests" / f"test_phase2{letter}.cpp"),
            *proof_srcs,
            "-o",
            str(out_dir / f"test_phase2{letter}"),
        ]
        subprocess.run(cmd, check=True)
    return out_dir


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--kt-repo", type=Path, required=True)
    ap.add_argument("--kt-commit", type=str, required=True)
    ap.add_argument("--oracle-repo", type=Path, required=True)
    ap.add_argument("--oracle-commit", type=str, default="22f8c05751878d9e8d7901675fa65cbfeb981ff2")
    ap.add_argument("--adv-repo", type=Path, required=True)
    ap.add_argument("--adv-commit", type=str, default="409d58efa74bbc1add999fde2584ae417834ca6a")
    ap.add_argument("--audit-repo", type=Path, default=None)
    ap.add_argument("--stress-repo", type=Path, default=None)
    ap.add_argument("--items", type=str, default="all", help="Comma-separated item IDs or 'all'")
    ap.add_argument("--out-dir", type=Path, required=True)
    args = ap.parse_args()

    kt_sha = subprocess.check_output(["git", "-C", str(args.kt_repo), "rev-parse", f"{args.kt_commit}^{{commit}}"], text=True).strip()
    oracle_sha = subprocess.check_output(["git", "-C", str(args.oracle_repo), "rev-parse", f"{args.oracle_commit}^{{commit}}"], text=True).strip()
    adv_sha = subprocess.check_output(["git", "-C", str(args.adv_repo), "rev-parse", f"{args.adv_commit}^{{commit}}"], text=True).strip()

    items_raw = args.items.strip()
    if not items_raw:
        print("ERROR: --items cannot be empty")
        return 2
    if items_raw.lower() == "all":
        selected = list(ALL_ITEMS)
    else:
        raw_parts = items_raw.split(",")
        if any(not p.strip() for p in raw_parts):
            print(f"ERROR: malformed empty token in --items: {args.items!r}")
            return 2
        selected = [p.strip() for p in raw_parts]
        unknown = [s for s in selected if s not in ALL_ITEMS]
        if unknown:
            print(f"ERROR: unknown item IDs: {unknown}")
            return 2
    if not selected:
        print("ERROR: zero items selected")
        return 2

    out_dir = args.out_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    logs_dir = out_dir / "logs"
    logs_dir.mkdir(parents=True, exist_ok=True)

    results: List[Dict[str, Any]] = []
    audit_repo = args.audit_repo or args.adv_repo
    stress_repo = args.stress_repo or args.adv_repo

    with tempfile.TemporaryDirectory(prefix="stage-c-suite-") as td_str:
        td = Path(td_str)
        kt_dir = td / "kt"
        oracle_dir = td / "oracle"
        adv_dir = td / "adv"
        bdir = td / "bin"
        bdir.mkdir(parents=True, exist_ok=True)

        extract_archive(args.kt_repo, kt_sha, kt_dir)
        extract_archive(args.oracle_repo, oracle_sha, oracle_dir)
        extract_archive(args.adv_repo, adv_sha, adv_dir)

        # Build isolated Oracle
        rc_o, _, _ = run_cmd(["make", "-C", str(oracle_dir / "oracle"), "CXX=clang++", "-j4"], oracle_dir, logs_dir / "oracle_build.log")
        if rc_o != 0:
            raise SystemExit("Oracle archive build failed")
        oracle_bin = oracle_dir / "oracle" / "tsume_oracle"

        # Build isolated Plain kagero_tsume if needed
        need_plain_bin = any(i in selected for i in ["CLI_ARGS", "BUILD_PLAIN", "D27", "D35", "D43", "D59"])
        plain_bin = bdir / "kagero_tsume_plain"
        proof_srcs = sorted(str(p) for p in (kt_dir / "src" / "proof").glob("*.cpp"))
        if need_plain_bin:
            rc_p, _, _ = run_cmd(
                [
                    "clang++", "-O3", "-std=c++20", "-mcpu=apple-m2", "-flto=thin",
                    "-Wall", "-Wextra", "-Werror", "-pthread",
                    f"-I{kt_dir / 'src'}", str(kt_dir / "src" / "kagero_tsume.cpp"), *proof_srcs,
                    "-o", str(plain_bin),
                ],
                kt_dir,
                logs_dir / "plain_bin_build.log",
            )
            if rc_p != 0:
                raise SystemExit("Plain binary build failed")

        # Compile probe_agy_rulings if needed
        probe_bin = bdir / "probe_agy_rulings"
        if any(i.startswith("AGY-") and i != "AGY-12" or i.startswith("RULING-") for i in selected):
            rc_pr, _, _ = run_cmd(
                [
                    "clang++", "-std=c++20", "-O2", "-Wall", "-Wextra", "-Werror", "-pthread",
                    f"-I{kt_dir / 'src'}", f"-I{kt_dir / 'tests'}",
                    str(kt_dir / "tools" / "stage_c" / "probe_agy_rulings.cpp"),
                    *proof_srcs, "-o", str(probe_bin),
                ],
                kt_dir,
                logs_dir / "probe_build.log",
            )
            if rc_pr != 0:
                raise SystemExit("probe_agy_rulings build failed")

        env_runtime = {
            "KAGERO_ORACLE_BIN": str(oracle_bin),
        }

        deep_sfens: Optional[Dict[str, str]] = None
        if any(i in DEEP_IDS for i in selected):
            deep_sfens = parse_deep_sfens(oracle_dir)

        def rec(item_id: str, status: str, detail: str, log_file: Optional[Path] = None, extra: Optional[Dict[str, Any]] = None) -> None:
            entry: Dict[str, Any] = {
                "id": item_id,
                "status": status,
                "detail": detail,
                "log": str(log_file.relative_to(out_dir)) if log_file and log_file.exists() else "",
            }
            if extra:
                entry.update(extra)
            results.append(entry)
            print(f"[{status:8}] {item_id:15} : {detail}")

        for item in selected:
            if item == "REPRO_LOCK":
                lp = logs_dir / "repro_lock.log"
                rc, out, _ = run_cmd(
                    [
                        "python3",
                        str(kt_dir / "tools" / "stage_c" / "verify_repro_lock.py"),
                        "--lock", str(kt_dir / "docs" / "stage_c_remediation" / "STAGE_C_REPRODUCIBILITY_LOCK.json"),
                        "--kt-repo", str(args.kt_repo),
                        "--oracle-repo", str(args.oracle_repo),
                        "--adv-repo", str(args.adv_repo),
                        "--stress-repo", str(stress_repo),
                        "--audit-repo", str(audit_repo),
                    ],
                    kt_dir, lp,
                )
                rec(item, "PASS" if rc == 0 else "FAIL", out.strip().splitlines()[-1] if out.strip() else f"exit={rc}", lp)

            elif item == "CLI_ARGS":
                lp = logs_dir / "cli_args.log"
                rc, out, _ = run_cmd(
                    [
                        "python3",
                        str(kt_dir / "tests" / "test_cli_args.py"),
                        "--bin", str(plain_bin),
                        "--dataset-dir", str(kt_dir / "docs" / "phase2_adversarial_dataset"),
                        "--skip-self-test",
                    ],
                    kt_dir, lp,
                )
                m_cli = re.search(r"test_cli_args:\s*(\d+)/(\d+)\s+PASSED", out)
                ok_cli = (
                    rc == 0
                    and m_cli is not None
                    and int(m_cli.group(1)) == int(m_cli.group(2))
                    and int(m_cli.group(1)) >= 78
                )
                rec(item, "PASS" if ok_cli else "FAIL", out.strip().splitlines()[-1] if out.strip() else f"exit={rc}", lp)

            elif item == "BUILD_PLAIN":
                lp = logs_dir / "build_plain.log"
                rc_st, out_st, _ = run_cmd([str(plain_bin), "--self-test"], kt_dir, lp)
                pdir = compile_phase2_tests(kt_dir, bdir, "plain", ["-O2"])
                ok_all = (rc_st == 0 and "Summary: 52/52 passed" in out_st)
                counts = {}
                for letter in "abcdef":
                    rc_t, out_t, _ = run_cmd([str(pdir / f"test_phase2{letter}")], kt_dir, lp, env_runtime, append=True)
                    ok_t, cnt = check_phase2_output(letter, rc_t, out_t, "PLAIN")
                    counts[f"2{letter}"] = cnt
                    if not ok_t:
                        ok_all = False
                rec(item, "PASS" if ok_all else "FAIL", f"self-test 52/52 + phase2a..2f assertions={counts}", lp, {"assertions": counts})

            elif item == "BUILD_PGO":
                lp = logs_dir / "build_pgo.log"
                pgo_dir = td / "pgo_build"
                extract_archive(args.kt_repo, kt_sha, pgo_dir)
                rc1, _, _ = run_cmd(["make", "CXX=clang++", "pgo"], pgo_dir, lp)
                rc2, out2, _ = run_cmd([str(pgo_dir / "kagero_tsume"), "--self-test"], pgo_dir, lp, append=True) if rc1 == 0 else (rc1, "", 0.0)
                ok = (rc1 == 0 and rc2 == 0 and "Summary: 52/52 passed" in out2)
                pgo_counts: Dict[str, int] = {}
                if ok:
                    pgo_proof_srcs = sorted(str(p) for p in (pgo_dir / "src" / "proof").glob("*.cpp"))
                    for letter in "abcdef":
                        profraw_pat = str(pgo_dir / f"pgo_2{letter}_%p.profraw")
                        profdata = pgo_dir / f"pgo_2{letter}.profdata"
                        profgen_bin = bdir / f"pgo_profgen_2{letter}"
                        pgo_bin = bdir / f"pgo_use_2{letter}"
                        rc_g, _, _ = run_cmd(
                            [
                                "clang++", "-O3", "-std=c++20", "-mcpu=apple-m2", "-flto=thin",
                                "-Wall", "-Wextra", "-Werror", "-pthread",
                                f"-I{pgo_dir / 'src'}", f"-I{pgo_dir / 'tests'}",
                                f"-fprofile-instr-generate={profraw_pat}",
                                str(pgo_dir / "tests" / f"test_phase2{letter}.cpp"),
                                *pgo_proof_srcs, "-o", str(profgen_bin),
                            ],
                            pgo_dir, lp, append=True,
                        )
                        rc_prun, _, _ = (
                            run_cmd(
                                [str(profgen_bin)],
                                pgo_dir,
                                lp,
                                {**env_runtime, "LLVM_PROFILE_FILE": profraw_pat},
                                append=True,
                            )
                            if rc_g == 0
                            else (rc_g, "", 0.0)
                        )
                        raw_files = sorted(str(p) for p in pgo_dir.glob(f"pgo_2{letter}_*.profraw"))
                        if rc_g == 0 and rc_prun == 0 and raw_files:
                            rc_m, _, _ = run_cmd(
                                ["xcrun", "llvm-profdata", "merge", "-output", str(profdata), *raw_files],
                                pgo_dir, lp, append=True,
                            )
                        else:
                            rc_m = 1
                        rc_u, _, _ = (
                            run_cmd(
                                [
                                    "clang++", "-O3", "-std=c++20", "-mcpu=apple-m2", "-flto=thin",
                                    "-Wall", "-Wextra", "-Werror", "-pthread",
                                    "-Wno-profile-instr-unprofiled",
                                    f"-fprofile-instr-use={profdata}",
                                    f"-I{pgo_dir / 'src'}", f"-I{pgo_dir / 'tests'}",
                                    str(pgo_dir / "tests" / f"test_phase2{letter}.cpp"),
                                    *pgo_proof_srcs, "-o", str(pgo_bin),
                                ],
                                pgo_dir, lp, append=True,
                            )
                            if rc_m == 0 and profdata.is_file()
                            else (rc_m, "", 0.0)
                        )
                        rc_t, out_t, _ = (
                            run_cmd([str(pgo_bin)], pgo_dir, lp, env_runtime, append=True)
                            if rc_u == 0
                            else (rc_u, "", 0.0)
                        )
                        ok_t, cnt = check_phase2_output(letter, rc_t, out_t, "PLAIN")
                        pgo_counts[f"2{letter}"] = cnt
                        if not ok_t:
                            ok = False
                rec(item, "PASS" if ok else "FAIL", f"make pgo + --self-test 52/52 + phase2a..2f assertions={pgo_counts}", lp, {"assertions": pgo_counts})

            elif item == "BUILD_NDEBUG":
                lp = logs_dir / "build_ndebug.log"
                # 1. --self-test under -DNDEBUG
                nd_bin = bdir / "kagero_tsume_ndebug"
                rc_c, _, _ = run_cmd(
                    [
                        "clang++", "-O2", "-DNDEBUG", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pthread",
                        f"-I{kt_dir / 'src'}", str(kt_dir / "src" / "kagero_tsume.cpp"), *proof_srcs,
                        "-o", str(nd_bin),
                    ],
                    kt_dir, lp,
                )
                rc_st, out_st, _ = run_cmd([str(nd_bin), "--self-test"], kt_dir, lp, append=True)
                p_plain = compile_phase2_tests(kt_dir, bdir, "nd_ref_plain", ["-O2"])
                p_nd = compile_phase2_tests(kt_dir, bdir, "ndebug", ["-O2", "-DNDEBUG"])
                ok = (rc_c == 0 and rc_st == 0 and "Summary: 52/52 passed" in out_st)
                parity: Dict[str, Tuple[int, int]] = {}
                for letter in "abcdef":
                    r1, o1, _ = run_cmd([str(p_plain / f"test_phase2{letter}")], kt_dir, lp, env_runtime, append=True)
                    r2, o2, _ = run_cmd([str(p_nd / f"test_phase2{letter}")], kt_dir, lp, env_runtime, append=True)
                    ok1, c1 = check_phase2_output(letter, r1, o1, "PLAIN")
                    ok2, c2 = check_phase2_output(letter, r2, o2, "NDEBUG")
                    parity[f"2{letter}"] = (c1, c2)
                    if not ok1 or not ok2 or c1 != c2:
                        ok = False
                # 2. Intentional wrong-result injection under -DNDEBUG must fail
                bad_dir = td / "bad_nd_tests"
                shutil.copytree(kt_dir / "tests", bad_dir)
                p2a = bad_dir / "test_phase2a.cpp"
                p2a.write_text(p2a.read_text().replace("KAGERO_TEST_REQUIRE(a == b);", "KAGERO_TEST_REQUIRE(a != b);", 1))
                bad_bin = bdir / "bad_2a_ndebug"
                rc_bc, _, _ = run_cmd(
                    [
                        "clang++", "-O2", "-DNDEBUG", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pthread",
                        f"-I{kt_dir / 'src'}", f"-I{bad_dir}", str(p2a), *proof_srcs, "-o", str(bad_bin),
                    ],
                    kt_dir, lp, append=True,
                )
                rc_br, _, _ = run_cmd([str(bad_bin)], kt_dir, lp, append=True)
                if rc_bc != 0 or rc_br == 0:
                    ok = False
                rec(item, "PASS" if ok else "FAIL", f"parity={parity} bad_inject_ndebug_rc={rc_br}", lp, {"parity": parity})

            elif item == "ORACLE_SPECIAL_PATH":
                lp = logs_dir / "oracle_special_path.log"
                sp_dir = td / "spaced dir"
                sp_dir.mkdir(parents=True, exist_ok=True)
                sp_oracle = sp_dir / "tsume oracle;a$b!"
                shutil.copy2(oracle_bin, sp_oracle)
                sp_oracle.chmod(0o755)
                sp_bins = bdir / "phase2_special"
                sp_bins.mkdir(parents=True, exist_ok=True)
                ok_sp = True
                sp_counts: Dict[str, int] = {}
                for letter in ("b", "f"):
                    sp_bin = sp_bins / f"test_phase2{letter}"
                    rc_c, _, _ = run_cmd(
                        [
                            "clang++", "-std=c++20", "-O2", "-Wall", "-Wextra", "-Werror", "-pthread",
                            f"-I{kt_dir / 'src'}", f"-I{kt_dir / 'tests'}",
                            str(kt_dir / "tests" / f"test_phase2{letter}.cpp"), *proof_srcs, "-o", str(sp_bin),
                        ],
                        kt_dir, lp, append=(letter == "f"),
                    )
                    if rc_c != 0:
                        ok_sp = False
                        sp_counts[f"2{letter}"] = -1
                        continue
                    rc_t, out_t, _ = run_cmd(
                        [str(sp_bin)],
                        kt_dir,
                        lp,
                        {"KAGERO_ORACLE_BIN": str(sp_oracle)},
                        append=True,
                    )
                    ok_t, cnt = check_phase2_output(letter, rc_t, out_t, "PLAIN")
                    sp_counts[f"2{letter}"] = cnt
                    if not ok_t:
                        ok_sp = False
                rec(
                    item,
                    "PASS" if ok_sp else "FAIL",
                    f"spaced/symbol KAGERO_ORACLE_BIN ('tsume oracle;a$b!') phase2b+2f assertions={sp_counts}",
                    lp,
                    {"assertions": sp_counts},
                )

            elif item == "SAN_ASAN_UBSAN":
                lp = logs_dir / "san_asan_ubsan.log"
                p_san = compile_phase2_tests(kt_dir, bdir, "asan", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])
                ok = True
                for letter in "abcdef":
                    rc_t, out_t, _ = run_cmd([str(p_san / f"test_phase2{letter}")], kt_dir, lp, env_runtime, append=True)
                    ok_t, _ = check_phase2_output(letter, rc_t, out_t, "PLAIN")
                    if not ok_t:
                        ok = False
                rec(item, "PASS" if ok else "FAIL", "Phase 2A-2F ASan+UBSan", lp)

            elif item == "SAN_TSAN":
                lp = logs_dir / "san_tsan.log"
                p_tsan = compile_phase2_tests(kt_dir, bdir, "tsan", ["-O1", "-g", "-fsanitize=thread"])
                ok = True
                for letter in "abcdef":
                    rc_t, out_t, _ = run_cmd([str(p_tsan / f"test_phase2{letter}")], kt_dir, lp, env_runtime, timeout=420, append=True)
                    ok_t, _ = check_phase2_output(letter, rc_t, out_t, "PLAIN")
                    if not ok_t:
                        ok = False
                rec(item, "PASS" if ok else "FAIL", "Phase 2A-2F TSan", lp)

            elif item == "STRESS_4T_8T":
                lp = logs_dir / "stress_4t_8t.log"
                ok = True
                for mode, flags in [
                    ("plain", ["-O2"]),
                    ("asan_ubsan", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"]),
                    ("tsan", ["-O1", "-g", "-fsanitize=thread"]),
                ]:
                    sbin = bdir / f"tsan_stress_verified_{mode}"
                    rc_c, _, _ = run_cmd(
                        [
                            "clang++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pthread", *flags,
                            f"-I{kt_dir / 'src'}", f"-I{kt_dir / 'tests'}",
                            str(kt_dir / "tools" / "stage_c" / "tsan_stress_verified.cpp"),
                            *proof_srcs, "-o", str(sbin),
                        ],
                        kt_dir, lp, append=True,
                    )
                    rc_r, out_r, _ = run_cmd([str(sbin), "--rounds", "2"], kt_dir, lp, timeout=420, append=True) if rc_c == 0 else (rc_c, "", 0.0)
                    if rc_c != 0 or not check_cpp_suite_summary(rc_r, out_r, "tsan_stress_verified"):
                        ok = False
                rec(item, "PASS" if ok else "FAIL", "1T/4T/8T verdict+shortest+cert checked across Plain, ASan+UBSan, TSan", lp)

            elif item == "CERT_REPRO":
                lp = logs_dir / "cert_repro.log"
                ok = True
                for mode, flags in [
                    ("plain", ["-O2"]),
                    ("asan_ubsan", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"]),
                ]:
                    cbin = bdir / f"cert_repro_{mode}"
                    rc_c, _, _ = run_cmd(
                        [
                            "clang++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pthread", *flags,
                            f"-I{kt_dir / 'src'}", f"-I{kt_dir / 'tests'}",
                            str(kt_dir / "tools" / "stage_c" / "cert_repro_updated.cpp"),
                            *proof_srcs, "-o", str(cbin),
                        ],
                        kt_dir, lp, append=True,
                    )
                    rc_r, out_r, _ = run_cmd([str(cbin)], kt_dir, lp, append=True) if rc_c == 0 else (rc_c, "", 0.0)
                    if rc_c != 0 or not check_cpp_suite_summary(rc_r, out_r, "cert_repro_updated"):
                        ok = False
                rec(item, "PASS" if ok else "FAIL", "cert_repro_updated (RULING-06 API) Plain + ASan+UBSan", lp)

            elif item == "C03_PROBE":
                lp = logs_dir / "c03_probe.log"
                ok = True
                for mode, flags in [
                    ("plain", ["-O2"]),
                    ("asan_ubsan", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"]),
                ]:
                    p3bin = bdir / f"c03_probe_{mode}"
                    rc_c, _, _ = run_cmd(
                        [
                            "clang++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-pthread", *flags,
                            f"-I{kt_dir / 'src'}", f"-I{kt_dir / 'tests'}",
                            str(kt_dir / "tools" / "stage_c" / "probe_c03_ghi_and_verify.cpp"),
                            *proof_srcs, "-o", str(p3bin),
                        ],
                        kt_dir, lp, append=True,
                    )
                    rc_r, out_r, _ = run_cmd([str(p3bin)], kt_dir, lp, append=True) if rc_c == 0 else (rc_c, "", 0.0)
                    if rc_c != 0 or not check_cpp_suite_summary(rc_r, out_r, "probe_c03_ghi_and_verify"):
                        ok = False
                rec(item, "PASS" if ok else "FAIL", "probe_c03_ghi_and_verify (R3+R5 guards/probes) Plain + ASan+UBSan", lp)

            elif item == "MUTATIONS_35":
                lp = logs_dir / "mutations_35.log"
                mjson = out_dir / "mutations_35.json"
                rc, out, _ = run_cmd(
                    [
                        "python3", str(kt_dir / "tools" / "stage_c" / "run_35_mutations.py"),
                        "--kt-repo", str(args.kt_repo),
                        "--kt-commit", kt_sha,
                        "--adv-repo", str(args.adv_repo),
                        "--adv-commit", adv_sha,
                        "--out-json", str(mjson),
                    ],
                    kt_dir, lp, timeout=420,
                )
                ok_m = False
                if rc == 0 and mjson.is_file():
                    try:
                        mdata = json.loads(mjson.read_text(encoding="utf-8"))
                        mc = mdata.get("counts", {})
                        ok_m = (
                            mc.get("KILLED") == 35
                            and mc.get("SURVIVED", 1) == 0
                            and mc.get("INVALID", 1) == 0
                            and mc.get("CRASH", 1) == 0
                            and mc.get("TIMEOUT", 1) == 0
                            and mc.get("NOT_RUN", 1) == 0
                        )
                    except Exception:
                        ok_m = False
                rec(item, "PASS" if ok_m else "FAIL", "35/35 KILLED" if ok_m else f"exit={rc}", lp)

            elif item == "CDX_NEG_TESTS":
                lp = logs_dir / "cdx_neg_tests.log"
                rc, out, _ = run_cmd(
                    [
                        "python3", str(kt_dir / "tools" / "stage_c" / "test_cdx_negative_cases.py"),
                        "--kt-root", str(kt_dir),
                        "--kt-repo", str(args.kt_repo),
                        "--oracle-repo", str(args.oracle_repo),
                        "--adv-repo", str(args.adv_repo),
                        "--stress-repo", str(stress_repo),
                        "--audit-repo", str(audit_repo),
                    ],
                    kt_dir, lp,
                )
                ok_neg = check_cpp_suite_summary(rc, out, "test_cdx_negative_cases", expected_mode="PYTHON")
                rec(item, "PASS" if ok_neg else "FAIL", out.strip().splitlines()[-1] if out.strip() else f"exit={rc}", lp)

            elif item == "AGY-12":
                lp = logs_dir / "agy_12_lean.log"
                lean_bin = shutil.which("lean")
                if not lean_bin:
                    rec(item, "NOT_RUN", "lean binary not found on PATH", lp)
                else:
                    rc, out, _ = run_cmd([lean_bin, "formal/KageroPhase2.lean"], kt_dir, lp)
                    lean_raw = (kt_dir / "formal" / "KageroPhase2.lean").read_text(encoding="utf-8")
                    # Strip /- ... -/ block comments and -- line comments before checking for `sorry`
                    lean_code = re.sub(r'/-.*?-/', '', lean_raw, flags=re.S)
                    lean_lines = lean_code.splitlines()
                    code_sorry = any(
                        re.search(r'\bsorry\b', ln.split("--")[0]) for ln in lean_lines
                    ) or ("sorryAx" in out) or ("declaration uses 'sorry'" in out)
                    ok = (rc == 0 and not code_sorry)
                    rec(
                        item,
                        "PASS" if ok else "FAIL",
                        "lean KageroPhase2.lean exit=0 (C++ refinement separated per GMN-00 AGY-12 ruling)" if ok else f"exit={rc} sorry={code_sorry}",
                        lp,
                    )

            elif item.startswith("AGY-") or item.startswith("RULING-"):
                lp = logs_dir / f"probe_{item}.log"
                rc, out, _ = run_cmd([str(probe_bin), "--id", item, "--root", str(kt_dir)], kt_dir, lp)
                ok_p = (rc == 0 and f"[PROBE_PASS] {item}" in out)
                rec(item, "PASS" if ok_p else "FAIL", out.strip().splitlines()[0] if out.strip() else f"exit={rc}", lp)

            elif item in DEEP_IDS:
                assert deep_sfens is not None
                lp = logs_dir / f"deep_{item}.log"
                sfen = deep_sfens[item]
                target_plies = DEEP_IDS[item][1]
                mode_outcomes: Dict[str, Any] = {}
                export_cert_modes = item in ("D27", "D35")
                mate_status = "FAIL"
                shortest_status = "FAIL"
                for mode in ("solve", "shortest"):
                    cmd = [str(plain_bin), "--sfen", sfen, "--nodes", "3000000", "--threads", "1", "--tt-mb", "32", "--time-ms", "8000"]
                    cert_out: Optional[Path] = None
                    if mode == "shortest":
                        cmd += ["--shortest", "--no-nominal"]
                    if export_cert_modes:
                        cert_out = bdir / f"{item.lower()}_{mode}.json"
                        cmd += ["--export-cert", str(cert_out), "--force"]
                    rc, out, wall_ms = run_cmd(cmd, kt_dir, lp, timeout=60, append=(mode == "shortest"))
                    if rc == 124:
                        m_status = "TIMEOUT"
                        mode_outcomes[mode] = {
                            "status": m_status,
                            "exit_code": rc,
                            "wall_ms": round(wall_ms, 1),
                            "cert_status": None,
                            "proven_upper_bound": None,
                            "cert_binding": None,
                            "consistency_error": None,
                        }
                    elif rc != 0:
                        m_status = "FAIL"
                        mode_outcomes[mode] = {
                            "status": m_status,
                            "exit_code": rc,
                            "wall_ms": round(wall_ms, 1),
                            "cert_status": None,
                            "proven_upper_bound": None,
                            "cert_binding": None,
                            "consistency_error": None,
                        }
                    else:
                        vm = re.search(r"Verdict\s*:\s*(\S+)(.*)", out)
                        nm = re.search(r"Stats\s*:\s*nodes=(\d+)", out)
                        rm = re.search(r"reason=([A-Za-z0-9_]+)", out)
                        sm = re.search(r"\bshortest=(YES|NO)\b", out)
                        cm = re.search(r"\bclaim=([^\s)]+)", out)
                        verdict_tok = vm.group(1) if vm else "MISSING"
                        reason_tok = rm.group(1) if rm else None
                        shortest_flag = sm.group(1) if sm else None
                        strict_claim = cm.group(1) if cm else None
                        nodes_val = int(nm.group(1)) if nm else -1
                        plies_m = re.search(r"plies=(\d+)", out)
                        plies_val = int(plies_m.group(1)) if plies_m else None
                        cert_status: Optional[str] = None
                        cert_binding: Optional[str] = None
                        proven_ub: Optional[int] = None

                        if item == "D59":
                            m_status = "UNKNOWN" if (verdict_tok == "UNKNOWN" and reason_tok == "node_limit") else "FAIL"
                        else:
                            base_ok = (
                                verdict_tok == "MATE"
                                and "verified=YES" in out
                                and plies_val is not None
                                and plies_val >= 1
                                and (plies_val % 2 == 1)
                                and (item != "D27" or plies_val == target_plies)
                            )
                            if base_ok and export_cert_modes:
                                assert cert_out is not None
                                vrc, vout, _ = run_cmd([str(plain_bin), "--verify-cert", str(cert_out)], kt_dir, lp, append=True)
                                if vrc != 0:
                                    base_ok = False
                                    cert_binding = f"verify_cli_rc={vrc}"
                                else:
                                    try:
                                        vp = json.loads(vout.strip())
                                        cert_status = vp.get("status")
                                        proven_ub = vp.get("proven_upper_bound")
                                        exp_kind = "mate" if mode == "solve" else "value_upper_bound"
                                        exp_claim = "forced_mate" if mode == "solve" else "mate_upper_bound"
                                        bind_ok, bind_msg = verify_exported_cert_binding(
                                            cert_out, sfen, exp_kind, exp_claim, plies_val, vp
                                        )
                                        cert_binding = bind_msg
                                        if not bind_ok:
                                            base_ok = False
                                    except Exception as exc:
                                        base_ok = False
                                        cert_binding = f"verify_parse_error: {exc}"

                            if not base_ok:
                                m_status = "FAIL"
                            elif mode == "solve":
                                m_status = "PASS"
                            elif shortest_flag == "YES" and strict_claim == "strict_mate_exact":
                                m_status = "PASS"
                            elif shortest_flag == "NO" and strict_claim == "strict_mate_upper_bound":
                                m_status = "FAIL" if item == "D27" else "UNKNOWN"
                            else:
                                m_status = "FAIL"

                        mode_outcomes[mode] = {
                            "status": m_status,
                            "exit_code": rc,
                            "verdict": verdict_tok,
                            "reason": reason_tok,
                            "plies": plies_val,
                            "nodes": nodes_val,
                            "wall_ms": round(wall_ms, 1),
                            "shortest_flag": shortest_flag,
                            "strict_claim": strict_claim,
                            "cert_status": cert_status,
                            "proven_upper_bound": proven_ub,
                            "cert_binding": cert_binding,
                            "consistency_error": None,
                        }

                    if mode == "solve":
                        mate_status = m_status
                    else:
                        shortest_status = m_status

                consistency_err: Optional[str] = None
                if (
                    item != "D59"
                    and mate_status == "PASS"
                    and shortest_status in ("PASS", "UNKNOWN")
                ):
                    sp = mode_outcomes.get("solve", {}).get("plies")
                    shp = mode_outcomes.get("shortest", {}).get("plies")
                    if isinstance(sp, int) and isinstance(shp, int) and shp > sp:
                        consistency_err = (
                            f"ply_consistency_violation: shortest_plies({shp}) > solve_plies({sp})"
                        )
                        mode_outcomes["shortest"]["consistency_error"] = consistency_err
                        mode_outcomes["shortest"]["status"] = "FAIL"
                        shortest_status = "FAIL"

                overall_status = aggregate_deep_statuses(mate_status, shortest_status)

                detail_str = (
                    f"target={target_plies} mate_status={mate_status} shortest_status={shortest_status} "
                    f"solve={mode_outcomes.get('solve')} shortest={mode_outcomes.get('shortest')}"
                )
                rec(
                    item,
                    overall_status,
                    detail_str,
                    lp,
                    {
                        "mate_status": mate_status,
                        "shortest_status": shortest_status,
                        "consistency_error": consistency_err,
                        "modes": mode_outcomes,
                    },
                )

    if not results or len(results) != len(selected) or {r["id"] for r in results} != set(selected):
        print("ERROR: incomplete suite execution")
        return 2

    summary_counts: Dict[str, int] = {}
    for st in ("PASS", "FAIL", "UNKNOWN", "TIMEOUT", "SKIP", "NOT_RUN"):
        summary_counts[st] = sum(1 for r in results if r["status"] == st)

    summary = {
        "kt_commit": kt_sha,
        "oracle_commit": oracle_sha,
        "adv_commit": adv_sha,
        "counts": summary_counts,
        "items": results,
    }
    (out_dir / "summary.json").write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print("\n=== Stage C Re-Verification Suite Summary ===")
    print(json.dumps(summary_counts, indent=2))
    # Exit non-zero if any FAIL, TIMEOUT, or NOT_RUN (UNKNOWN such as D59 stays explicit and is reported without promoting to PASS)
    bad = summary_counts["FAIL"] + summary_counts["TIMEOUT"] + summary_counts["NOT_RUN"] + summary_counts["SKIP"]
    return 0 if bad == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
