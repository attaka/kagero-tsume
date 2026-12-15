#!/usr/bin/env python3
"""
TASK-46 & TASK-47: Live Independent Implementation Audit of Stage 2C (MateDagExtractor)
and Stage 2D (LowerBoundDagExtractor + ShortestProofIntegrator) on fixed commit (e.g. f7d0236).

1. Hermetically extracts src/proof from --commit via `git archive` (ASan/UBSan enabled).
2. Runs all 18 live IUT audit cases (G2C-01..08, G2D-01..04, G2CD-01..06).
3. Cross-checks every emitted JSON certificate with the completely independent Python
   reference verifier (`adversarial_harness.py`) to detect shared generator-verifier defects.
4. Performs LIVE 12-mutant injection (M2C-01..06, M2D-01..06) directly on extracted C++ code.
"""

from __future__ import annotations

import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any, Dict, List, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "tests" / "adversarial"))
import adversarial_harness as ref_harness  # independent Python reference verifier

HARNESS_CPP = REPO_ROOT / "tests" / "adversarial" / "test_stage2cd_independent_audit.cpp"

# (mutant_id, rel_file, [(old_substr, new_substr)], expected_killer_case_ids)
LIVE_MUTANTS: List[Tuple[str, str, List[Tuple[str, str]], List[str]]] = [
    ("M2C-01_SKIP_DEPTH_LIMIT", "proof/extractor_mate.cpp",
     [("max_allowed_depth = std::min(max_allowed_depth, *hdr.bound_plies);",
       "// MUTATED: skip bound_plies depth clamp")], ["G2C-03"]),
    ("M2C-02_SKIP_DEADLINE_BUDGET", "proof/extractor_mate.cpp",
     [("if (req.budget.force_deadline_expired) {", "if (false && req.budget.force_deadline_expired) {")], ["G2C-08"]),
    ("M2C-03_SKIP_EXTERNAL_STOP", "proof/extractor_mate.cpp",
     [("if (req.budget.external_stop && req.budget.external_stop->load(std::memory_order_relaxed)) {",
       "if (false && req.budget.external_stop && req.budget.external_stop->load(std::memory_order_relaxed)) {")], ["G2C-08"]),
    ("M2C-04_SHARED_UCHIFUZUME_BYPASS", "proof/verifier.cpp",
     [("if (r.uchifuzume == UchifuzumeMode::FORBIDDEN &&", "if (false && r.uchifuzume == UchifuzumeMode::FORBIDDEN &&")], ["G2C-04"]),
    ("M2C-05_SKIP_ATOMIC_SAVE_SIM_FAIL", "proof/extractor_mate.cpp",
     [("if (simulate_failure) {", "if (false && simulate_failure) {")], ["G2C-07"]),
    ("M2C-06_CONFLATE_ODD_HIST_START_TURN", "proof/extractor_mate.cpp",
     [("const Color start_turn = ((hdr.initial_history_moves.size() % 2u) == 0u)\n                                 ? hdr.attacker\n                                 : opp(hdr.attacker);",
       "const Color start_turn = hdr.attacker;")], ["G2C-05"]),
    ("M2D-01_ALLOW_MATED_AS_BOUND_EXHAUSTED", "proof/extractor_lb.cpp",
     [("if (evasions.empty()) {\n                // Mated terminal: BOUND_EXHAUSTED is strictly forbidden here!",
       "if (false && evasions.empty()) {\n                // MUTATED")], ["G2D-02", "G2D-03"]),
    ("M2D-02_SKIP_BOUND_MAX_FINITE_CHECK", "proof/extractor_lb.cpp",
     [("if (auto hres = validate_header_metadata(hdr, ProfileScope::KAGERO_INTERNAL);\n            hres.status != VerificationStatus::VALID) {",
       "if (auto hres = validate_header_metadata(hdr, ProfileScope::KAGERO_INTERNAL);\n            false && hres.status != VerificationStatus::VALID) {")], ["G2D-04"]),
    ("M2D-03_CONFLATE_UB_ONLY_AS_SHORTEST", "proof/extractor_lb.cpp",
     [("out.status = ShortestProofStatus::UB_ONLY;",
       "out.status = ShortestProofStatus::SHORTEST_CERTIFIED; out.shortest_certified = true;")], ["G2CD-02"]),
    ("M2D-04_SKIP_HEADERS_COMPATIBLE", "proof/extractor_lb.cpp",
     [("if (!headers_compatible(ub_cert->header, lb_cert->header, scope, compat_err)) {",
       "if (false && !headers_compatible(ub_cert->header, lb_cert->header, scope, compat_err)) {")], ["G2CD-05"]),
    ("M2D-05_ALLOW_GAP_AS_SHORTEST", "proof/extractor_lb.cpp",
     [("out.status = ShortestProofStatus::UNDETERMINED_GAP;",
       "out.status = ShortestProofStatus::SHORTEST_CERTIFIED; out.shortest_certified = true;")], ["G2CD-04"]),
    ("M2D-06_CONFLATE_LB_ONLY_AS_SHORTEST", "proof/extractor_lb.cpp",
     [("out.status = ShortestProofStatus::LB_ONLY;",
       "out.status = ShortestProofStatus::SHORTEST_CERTIFIED; out.shortest_certified = true;")], ["G2CD-03"]),
]


def extract_src(repo: Path, commit: str, dest: Path) -> Path:
    dest.mkdir(parents=True, exist_ok=True)
    tar_p = subprocess.run(["git", "-C", str(repo), "archive", commit, "src/proof"], capture_output=True, check=True)
    subprocess.run(["tar", "-xf", "-", "-C", str(dest)], input=tar_p.stdout, check=True)
    return dest / "src"


def compile_harness(src_dir: Path, out_bin: Path, sanitize: bool = True) -> subprocess.CompletedProcess:
    cmd = ["clang++", "-std=c++20", "-O0"]
    if sanitize:
        cmd.append("-fsanitize=address,undefined")
    cmd.extend([
        f"-I{src_dir}",
        str(HARNESS_CPP),
        str(src_dir / "proof" / "verifier.cpp"),
        str(src_dir / "proof" / "cert_json.cpp"),
        str(src_dir / "proof" / "extractor_mate.cpp"),
        str(src_dir / "proof" / "extractor_lb.cpp"),
        "-o", str(out_bin),
    ])
    return subprocess.run(cmd, capture_output=True, text=True, timeout=90)


def parse_case_results(stdout: str) -> Dict[str, str]:
    res: Dict[str, str] = {}
    for line in stdout.splitlines():
        m = re.match(r"^\[(PASS|FAIL)\]\s+(\S+)\s+:\s+(.*)$", line)
        if m:
            res[m.group(2)] = m.group(1)
    return res


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", type=Path, required=True)
    ap.add_argument("--commit", type=str, required=True)
    ap.add_argument("--out-json", type=Path, required=True)
    args = ap.parse_args()

    full_sha = subprocess.run(
        ["git", "-C", str(args.repo), "rev-parse", f"{args.commit}^{{commit}}"],
        capture_output=True, text=True, check=True,
    ).stdout.strip()

    with tempfile.TemporaryDirectory() as td_str:
        td = Path(td_str)
        base_src = extract_src(args.repo, full_sha, td / "base")
        base_bin = td / "bin_base"
        cp = compile_harness(base_src, base_bin, sanitize=True)
        if cp.returncode != 0:
            raise SystemExit(f"BASE COMPILE ERROR:\n{cp.stderr}")

        dump_dir = td / "dumped_certs"
        dump_dir.mkdir()
        run_p = subprocess.run([str(base_bin), str(dump_dir)], capture_output=True, text=True, timeout=60)
        asan_clean = ("AddressSanitizer" not in run_p.stderr) and ("UndefinedBehaviorSanitizer" not in run_p.stderr)
        base_cases = parse_case_results(run_p.stdout)

        # Cross-check every dumped JSON certificate with completely independent Python Reference Verifier!
        cross_checks: List[Dict[str, Any]] = []
        for jf in sorted(dump_dir.glob("*.json")):
            obj = json.loads(jf.read_text(encoding="utf-8"))
            ref_st, ref_fk, ref_plies = ref_harness.verify_cert(obj)
            cross_checks.append({
                "cert_file": jf.name,
                "certificate_kind": obj.get("certificate_kind"),
                "kt_extractor_emitted": True,
                "python_ref_status": ref_st,
                "python_ref_failure_kind": ref_fk,
                "python_ref_derived_plies": ref_plies,
                "independent_agreement": (ref_st == "VALID"),
            })

        # Live 12-mutant injection campaign
        mut_results: List[Dict[str, Any]] = []
        killed = survived = preexisting = unverifiable = 0
        for mid, rel_file, patterns, killers in LIVE_MUTANTS:
            if not all(base_cases.get(k) == "PASS" for k in killers):
                preexisting += 1
                mut_results.append({"mutant_id": mid, "status": "PREEXISTING_DEFECT_IN_IUT", "killers": killers})
                continue

            work_src = td / f"src_{mid}"
            shutil.copytree(base_src / "proof", work_src / "proof")
            tf = work_src / rel_file
            txt = tf.read_text(encoding="utf-8")
            patched = False
            for old_s, new_s in patterns:
                if old_s in txt:
                    tf.write_text(txt.replace(old_s, new_s, 1), encoding="utf-8")
                    patched = True
                    break
            if not patched:
                unverifiable += 1
                mut_results.append({"mutant_id": mid, "status": "UNVERIFIABLE_PATTERN_MISS", "killers": killers})
                continue

            mbin = td / f"bin_{mid}"
            mcp = compile_harness(work_src, mbin, sanitize=False)
            if mcp.returncode != 0:
                unverifiable += 1
                mut_results.append({"mutant_id": mid, "status": "UNVERIFIABLE_COMPILE_ERR", "error": mcp.stderr[:160]})
                continue

            mr = subprocess.run([str(mbin)], capture_output=True, text=True, timeout=60)
            mcases = parse_case_results(mr.stdout)
            failed_killers = [k for k in killers if mcases.get(k) != "PASS"]
            if failed_killers:
                killed += 1
                mut_results.append({"mutant_id": mid, "status": "IUT-KILLED", "killed_by": failed_killers})
            else:
                survived += 1
                mut_results.append({"mutant_id": mid, "status": "SURVIVED", "tested_killers": killers})

        report = {
            "schema_version": "kagero.stage2cd_live_audit.v1",
            "target_commit": full_sha,
            "isolation_mode": "git_archive_hermetic",
            "asan_ubsan_clean": asan_clean,
            "iut_cases": {
                "total": len(base_cases),
                "pass": sum(1 for v in base_cases.values() if v == "PASS"),
                "fail": sum(1 for v in base_cases.values() if v == "FAIL"),
                "details": base_cases,
                "raw_stdout": run_p.stdout,
            },
            "independent_python_ref_cross_check": {
                "total_emitted_certs": len(cross_checks),
                "agreed_valid": sum(1 for c in cross_checks if c["independent_agreement"]),
                "details": cross_checks,
            },
            "live_12_mutants": {
                "total": len(LIVE_MUTANTS),
                "killed": killed,
                "survived": survived,
                "preexisting": preexisting,
                "unverifiable": unverifiable,
                "details": mut_results,
            },
        }
        args.out_json.parent.mkdir(parents=True, exist_ok=True)
        args.out_json.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")

        print(f"=== Stage 2C/2D Live Independent Audit ({full_sha[:7]}, ASan/UBSan={'CLEAN' if asan_clean else 'ERROR'}) ===")
        print(f"  IUT Cases (G2C/G2D/G2CD) : {report['iut_cases']['pass']}/{report['iut_cases']['total']} PASS (FAIL={report['iut_cases']['fail']})")
        for cid, st in base_cases.items():
            if st != "PASS":
                print(f"    [IUT-FAIL] {cid}")
        print(f"  Indep Python Ref XCheck  : {report['independent_python_ref_cross_check']['agreed_valid']}/{report['independent_python_ref_cross_check']['total_emitted_certs']} VALID")
        print(f"  Live 12 Mutants (M2C/2D) : {killed}/{len(LIVE_MUTANTS)} KILLED (survived={survived}, preexist={preexisting}, unverif={unverifiable})")
        return 0 if (report["iut_cases"]["fail"] == 0 and killed == len(LIVE_MUTANTS) and asan_clean) else 1


if __name__ == "__main__":
    raise SystemExit(main())
