#!/usr/bin/env python3
"""
TASK-51, TASK-52 & TASK-53: Live Independent Implementation Audit of Stage 2E (NoMateDagExtractor)
+ Cross-Stage Input Validation Matrix (2C/2D/2E) + Inter-Certificate Consistency Audit
+ 6 Live Implementation Mutants (M2E-01..06) on fixed commit d352ab70de424604a955ffd2f3e5a3625498800c.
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
import adversarial_harness as ref_harness

HARNESS_CPP = REPO_ROOT / "tests" / "adversarial" / "test_stage2e_and_cross_stage_audit.cpp"

LIVE_2E_MUTANTS: List[Tuple[str, str, List[Tuple[str, str]], List[str]]] = [
    ("M2E-01_ALLOW_MATED_AS_NOMATE", "proof/extractor_nomate.cpp",
     [("if (evasions.empty()) {\n                visiting_.erase(st);\n                failed_nodes_.insert(st);\n                return {false, false, VerificationFailureKind::INVALID_TERMINAL,\n                        \"position is mated; cannot prove NO_MATE\", 0, UINT32_MAX};",
       "if (evasions.empty()) {\n                visiting_.erase(st);\n                return {true, false, VerificationFailureKind::NONE, {}, my_id, UINT32_MAX};")],
     ["G2E-03", "G2E-04"]),
    ("M2E-02_SKIP_SFEN_CHECKED", "proof/extractor_nomate.cpp",
     [("if (sfen_res.status.status != VerificationStatus::VALID) {",
       "if (false && sfen_res.status.status != VerificationStatus::VALID) {")],
     ["XIN-03", "XIN-06"]),
    ("M2E-03_SKIP_DEADLINE_BUDGET", "proof/extractor_nomate.cpp",
     [("if (req_.budget.force_deadline_expired) {",
       "if (false && req_.budget.force_deadline_expired) {")],
     ["G2E-05"]),
    ("M2E-04_SKIP_EXTERNAL_STOP", "proof/extractor_nomate.cpp",
     [("if (req_.budget.external_stop &&\n            req_.budget.external_stop->load(std::memory_order_relaxed)) {",
       "if (false && req_.budget.external_stop) {")],
     ["G2E-05"]),
    ("M2E-05_SKIP_ATTACK_ALL_COMPLETENESS", "proof/extractor_nomate.cpp",
     [("for (const auto& mv : checks) {",
       "for (size_t _i = 0; _i < 0 && _i < checks.size(); ++_i) { const auto& mv = checks[_i];")],
     ["G2E-03", "G2E-04"]),
    ("M2E-06_SKIP_HEADER_VALIDATE", "proof/extractor_nomate.cpp",
     [("if (auto hres = validate_header_metadata(hdr, ProfileScope::KAGERO_INTERNAL);\n            hres.status != VerificationStatus::VALID) {",
       "if (auto hres = validate_header_metadata(hdr, ProfileScope::KAGERO_INTERNAL);\n            false && hres.status != VerificationStatus::VALID) {")],
     ["XIN-07", "XIN-08"]),
    ("M2E-07_DISABLE_CYCLE_BACK_EDGE", "proof/extractor_nomate.cpp",
     [("if (auto vit = visiting_.find(st); vit != visiting_.end()) {",
       "if (auto vit = visiting_.find(st); false && vit != visiting_.end()) {")],
     ["G2E-08"]),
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
        str(src_dir / "proof" / "extractor_nomate.cpp"),
        "-o", str(out_bin),
    ])
    return subprocess.run(cmd, capture_output=True, text=True, timeout=90)


def parse_case_results(stdout: str) -> Dict[str, Tuple[str, str]]:
    res: Dict[str, Tuple[str, str]] = {}
    for line in stdout.splitlines():
        m = re.match(r"^\[(PASS|FAIL)\]\s+(\S+)\s+:\s+(.*)$", line)
        if m:
            res[m.group(2)] = (m.group(1), m.group(3))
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

        # Cross-check every dumped NO_MATE JSON cert with independent Python Reference Verifier
        cross_checks: List[Dict[str, Any]] = []
        for jf in sorted(dump_dir.glob("*.json")):
            obj = json.loads(jf.read_text(encoding="utf-8"))
            ref_st, ref_fk, ref_plies = ref_harness.verify_cert(obj)
            cross_checks.append({
                "cert_file": jf.name,
                "certificate_kind": obj.get("certificate_kind"),
                "python_ref_status": ref_st,
                "python_ref_failure_kind": ref_fk,
                "independent_agreement": (ref_st == "VALID"),
            })

        # Live 6-mutant injection campaign (M2E-01..06)
        mut_results: List[Dict[str, Any]] = []
        killed = survived = preexisting = unverifiable = 0
        for mid, rel_file, patterns, killers in LIVE_2E_MUTANTS:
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
            # A mutant is killed if any killer case transitions from PASS->FAIL or changes 2E output from UNKNOWN->VALID
            killed_by = []
            for k in killers:
                b_st, b_det = base_cases.get(k, ("MISSING", ""))
                m_st, m_det = mcases.get(k, ("MISSING", ""))
                if (b_st == "PASS" and m_st != "PASS") or ("2E=UNKNOWN" in b_det and "2E=VALID" in m_det):
                    killed_by.append(k)
            if killed_by:
                killed += 1
                mut_results.append({"mutant_id": mid, "status": "IUT-KILLED", "killed_by": killed_by})
            else:
                survived += 1
                mut_results.append({"mutant_id": mid, "status": "SURVIVED", "tested_killers": killers})

        report = {
            "schema_version": "kagero.stage2e_and_cross_stage_audit.v1",
            "target_commit": full_sha,
            "isolation_mode": "git_archive_hermetic",
            "asan_ubsan_clean": asan_clean,
            "cases": {
                "total": len(base_cases),
                "pass": sum(1 for st, _ in base_cases.values() if st == "PASS"),
                "fail": sum(1 for st, _ in base_cases.values() if st == "FAIL"),
                "details": {k: {"status": st, "detail": det} for k, (st, det) in base_cases.items()},
                "raw_stdout": run_p.stdout,
            },
            "independent_python_ref_cross_check": {
                "total_emitted_certs": len(cross_checks),
                "agreed_valid": sum(1 for c in cross_checks if c["independent_agreement"]),
                "details": cross_checks,
            },
            "live_6_mutants_2e": {
                "total": len(LIVE_2E_MUTANTS),
                "killed": killed,
                "survived": survived,
                "preexisting": preexisting,
                "unverifiable": unverifiable,
                "details": mut_results,
            },
        }
        args.out_json.parent.mkdir(parents=True, exist_ok=True)
        args.out_json.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")

        print(f"=== Stage 2E & Cross-Stage Live Audit ({full_sha[:7]}, ASan/UBSan={'CLEAN' if asan_clean else 'ERROR'}) ===")
        print(f"  All Cases (G2E/XIN/XCON) : {report['cases']['pass']}/{report['cases']['total']} PASS (FAIL={report['cases']['fail']})")
        for cid, (st, det) in base_cases.items():
            if st != "PASS":
                print(f"    [IUT-FAIL] {cid} : {det}")
        print(f"  Indep Python Ref XCheck  : {report['independent_python_ref_cross_check']['agreed_valid']}/{report['independent_python_ref_cross_check']['total_emitted_certs']} VALID")
        print(f"  Live 6 Mutants (M2E)     : {killed}/{len(LIVE_2E_MUTANTS)} KILLED (survived={survived}, unverif={unverifiable})")
        return 0 if (report["cases"]["fail"] == 0 and killed == len(LIVE_2E_MUTANTS) and asan_clean) else 1


if __name__ == "__main__":
    raise SystemExit(main())
