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
    "SAN_ASAN_UBSAN",
    "SAN_TSAN",
    "STRESS_4T_8T",
    "CERT_REPRO",
    "C03_PROBE",
    "MUTATIONS_35",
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

    if args.items.strip().lower() == "all":
        selected = list(ALL_ITEMS)
    else:
        selected = [s.strip() for s in args.items.split(",") if s.strip()]
        unknown = [s for s in selected if s not in ALL_ITEMS]
        if unknown:
            print(f"ERROR: unknown item IDs: {unknown}")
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
                rec(item, "PASS" if rc == 0 else "FAIL", out.strip().splitlines()[-1] if out.strip() else f"exit={rc}", lp)

            elif item == "BUILD_PLAIN":
                lp = logs_dir / "build_plain.log"
                rc_st, out_st, _ = run_cmd([str(plain_bin), "--self-test"], kt_dir, lp)
                pdir = compile_phase2_tests(kt_dir, bdir, "plain", ["-O2"])
                ok_all = (rc_st == 0 and "52/52" in out_st)
                counts = {}
                for letter in "abcdef":
                    rc_t, out_t, _ = run_cmd([str(pdir / f"test_phase2{letter}")], kt_dir, lp, env_runtime, append=True)
                    m = re.search(r"assertions_checked=(\d+)", out_t)
                    counts[f"2{letter}"] = int(m.group(1)) if m else -1
                    if rc_t != 0:
                        ok_all = False
                rec(item, "PASS" if ok_all else "FAIL", f"self-test 52/52 + phase2a..2f assertions={counts}", lp, {"assertions": counts})

            elif item == "BUILD_PGO":
                lp = logs_dir / "build_pgo.log"
                pgo_dir = td / "pgo_build"
                extract_archive(args.kt_repo, kt_sha, pgo_dir)
                rc1, _, _ = run_cmd(["make", "CXX=clang++", "pgo"], pgo_dir, lp)
                rc2, out2, _ = run_cmd([str(pgo_dir / "kagero_tsume"), "--self-test"], pgo_dir, lp, append=True) if rc1 == 0 else (rc1, "", 0.0)
                ok = (rc1 == 0 and rc2 == 0 and "52/52" in out2)
                rec(item, "PASS" if ok else "FAIL", "make pgo + --self-test 52/52" if ok else f"pgo failed rc1={rc1} rc2={rc2}", lp)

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
                ok = (rc_c == 0 and rc_st == 0 and "52/52" in out_st)
                parity: Dict[str, Tuple[int, int]] = {}
                for letter in "abcdef":
                    r1, o1, _ = run_cmd([str(p_plain / f"test_phase2{letter}")], kt_dir, lp, env_runtime, append=True)
                    r2, o2, _ = run_cmd([str(p_nd / f"test_phase2{letter}")], kt_dir, lp, env_runtime, append=True)
                    c1 = int(m1.group(1)) if (m1 := re.search(r"assertions_checked=(\d+)", o1)) else -1
                    c2 = int(m2.group(1)) if (m2 := re.search(r"assertions_checked=(\d+)", o2)) else -2
                    parity[f"2{letter}"] = (c1, c2)
                    if r1 != 0 or r2 != 0 or c1 <= 0 or c1 != c2:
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

            elif item == "SAN_ASAN_UBSAN":
                lp = logs_dir / "san_asan_ubsan.log"
                p_san = compile_phase2_tests(kt_dir, bdir, "asan", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])
                ok = True
                for letter in "abcdef":
                    rc_t, _, _ = run_cmd([str(p_san / f"test_phase2{letter}")], kt_dir, lp, env_runtime, append=True)
                    if rc_t != 0:
                        ok = False
                rec(item, "PASS" if ok else "FAIL", "Phase 2A-2F ASan+UBSan", lp)

            elif item == "SAN_TSAN":
                lp = logs_dir / "san_tsan.log"
                p_tsan = compile_phase2_tests(kt_dir, bdir, "tsan", ["-O1", "-g", "-fsanitize=thread"])
                ok = True
                for letter in "abcdef":
                    rc_t, _, _ = run_cmd([str(p_tsan / f"test_phase2{letter}")], kt_dir, lp, env_runtime, timeout=420, append=True)
                    if rc_t != 0:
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
                    rc_r, _, _ = run_cmd([str(sbin), "--rounds", "2"], kt_dir, lp, timeout=420, append=True) if rc_c == 0 else (rc_c, "", 0.0)
                    if rc_c != 0 or rc_r != 0:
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
                    rc_r, _, _ = run_cmd([str(cbin)], kt_dir, lp, append=True) if rc_c == 0 else (rc_c, "", 0.0)
                    if rc_c != 0 or rc_r != 0:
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
                    rc_r, _, _ = run_cmd([str(p3bin)], kt_dir, lp, append=True) if rc_c == 0 else (rc_c, "", 0.0)
                    if rc_c != 0 or rc_r != 0:
                        ok = False
                rec(item, "PASS" if ok else "FAIL", "probe_c03_ghi_and_verify (R3 guards) Plain + ASan+UBSan", lp)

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
                rec(item, "PASS" if rc == 0 else "FAIL", "35/35 KILLED" if rc == 0 else f"exit={rc}", lp)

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
                rec(item, "PASS" if rc == 0 else "FAIL", out.strip().splitlines()[0] if out.strip() else f"exit={rc}", lp)

            elif item in DEEP_IDS:
                assert deep_sfens is not None
                lp = logs_dir / f"deep_{item}.log"
                sfen = deep_sfens[item]
                target_plies = DEEP_IDS[item][1]
                mode_outcomes: Dict[str, Any] = {}
                overall_status = "PASS"
                for mode in ("solve", "shortest"):
                    cmd = [str(plain_bin), "--sfen", sfen, "--nodes", "3000000", "--threads", "1", "--tt-mb", "32", "--time-ms", "8000"]
                    if mode == "shortest":
                        cmd += ["--shortest", "--no-nominal"]
                    rc, out, wall_ms = run_cmd(cmd, kt_dir, lp, timeout=30, append=(mode == "shortest"))
                    if rc == 124:
                        overall_status = "TIMEOUT"
                        mode_outcomes[mode] = {"status": "TIMEOUT", "wall_ms": round(wall_ms, 1)}
                        continue
                    if rc != 0:
                        overall_status = "FAIL"
                        mode_outcomes[mode] = {"status": "FAIL", "exit": rc}
                        continue
                    vm = re.search(r"Verdict\s*:\s*(\S+)(.*)", out)
                    nm = re.search(r"Stats\s*:\s*nodes=(\d+)", out)
                    rm = re.search(r"reason=([A-Za-z0-9_]+)", out)
                    verdict_tok = vm.group(1) if vm else "MISSING"
                    reason_tok = rm.group(1) if rm else None
                    nodes_val = int(nm.group(1)) if nm else -1
                    plies_m = re.search(r"plies=(\d+)", out)
                    plies_val = int(plies_m.group(1)) if plies_m else None
                    if verdict_tok == "MATE":
                        m_status = "PASS"
                    elif verdict_tok == "UNKNOWN":
                        if item == "D59" and reason_tok != "node_limit":
                            m_status = "FAIL"
                            overall_status = "FAIL"
                        else:
                            m_status = "UNKNOWN"
                            if overall_status == "PASS":
                                overall_status = "UNKNOWN"
                    else:
                        m_status = "FAIL"
                        overall_status = "FAIL"
                    mode_outcomes[mode] = {
                        "status": m_status,
                        "verdict": verdict_tok,
                        "reason": reason_tok,
                        "plies": plies_val,
                        "nodes": nodes_val,
                        "wall_ms": round(wall_ms, 1),
                    }
                detail_str = f"target={target_plies} solve={mode_outcomes['solve']} shortest={mode_outcomes['shortest']}"
                rec(item, overall_status, detail_str, lp, {"modes": mode_outcomes})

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
