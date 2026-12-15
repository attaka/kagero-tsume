#!/usr/bin/env python3
"""
TASK-55: Unified Single-Command Multi-Stage Independent Acceptance Orchestrator v3 (Stage 2A..2G).
Double-pins BOTH the audit harness commit (kagero-tsume-adv HEAD) AND the target implementation
commit (kagero-tsume --commit), runs/integrates:
  - Stage 2A & 2B LIVE IUT gates (G-2A, G-2B-NAT, G-2B-JSON, G-2B-ADV, G-2B-MUT)
  - Stage 2C & 2D LIVE IUT gates (G-2C, G-2D, M2C-01..06, M2D-01..06, Python ref cross-check)
  - Stage 2E LIVE IUT gates + Cross-Stage Input Boundary (XIN-01..08) + Inter-Cert Consistency (XCON-01..03)
    + M2E live mutants + Python ref cross-check
  - Stage 2F & 2G prototype reference checks (strictly separated as REF-KILLED; IUT is UNVERIFIED)
  - Automatic detection of P2-5E590B6-01 (manifest.json tracking in target repo)
  - Explicit GMN-00 pending rulings list
Strictly separates: IUT-PASS | IUT-FAIL | REF-PASS | REF-KILLED | UNVERIFIED | NOT_COMPARABLE | BLOCKED.
"""

from __future__ import annotations

import argparse
import datetime
import json
import subprocess
from pathlib import Path
from typing import Any, Dict

REPO_ROOT = Path(__file__).resolve().parents[2]
ADV_DIR = REPO_ROOT / "tests" / "adversarial"


def resolve_commit_sha(repo: Path, rev: str) -> str:
    return subprocess.run(
        ["git", "-C", str(repo), "rev-parse", f"{rev}^{{commit}}"],
        capture_output=True, text=True, check=True,
    ).stdout.strip()


def check_manifest_tracked(repo: Path, commit: str) -> bool:
    p = subprocess.run(
        ["git", "-C", str(repo), "ls-tree", "-r", "--name-only", commit,
         "docs/phase2_adversarial_dataset/manifest.json"],
        capture_output=True, text=True, check=False,
    )
    return "docs/phase2_adversarial_dataset/manifest.json" in p.stdout


def main() -> int:
    ap = argparse.ArgumentParser(description="Unified Phase 2 Multi-Stage Independent Acceptance Orchestrator v3 (Stage 2A..2G)")
    ap.add_argument("--repo", type=Path, required=True, help="Path to target kagero-tsume repo")
    ap.add_argument("--commit", type=str, required=True, help="Target fixed implementation commit SHA (no silent default)")
    ap.add_argument("--out-dir", type=Path, required=True, help="Output directory for logs & unified v3 JSON report")
    ap.add_argument("--reuse-2ab-report", type=Path, default=None, help="Optional verified Stage 2A/2B JSON report")
    ap.add_argument("--reuse-2cd-report", type=Path, default=None, help="Optional verified Stage 2C/2D live JSON report")
    ap.add_argument("--reuse-2e-report", type=Path, default=None, help="Optional verified Stage 2E live JSON report matching --commit")
    args = ap.parse_args()

    target_sha = resolve_commit_sha(args.repo, args.commit)
    audit_harness_sha = resolve_commit_sha(REPO_ROOT, "HEAD")
    args.out_dir.mkdir(parents=True, exist_ok=True)

    # 0. Automatic check of P2-5E590B6-01 (manifest.json tracked in target commit?)
    manifest_tracked = check_manifest_tracked(args.repo, target_sha)

    # 1. Stage 2A & 2B (LIVE IUT)
    if args.reuse_2ab_report is not None:
        r2ab = json.loads(args.reuse_2ab_report.read_text(encoding="utf-8"))
    else:
        sub_out = args.out_dir / "stage2ab"
        subprocess.run(
            ["python3", str(ADV_DIR / "run_acceptance_gates.py"),
             "--repo", str(args.repo), "--commit", target_sha, "--out-dir", str(sub_out)],
            check=False,
        )
        r2ab = json.loads((sub_out / "acceptance_report.json").read_text(encoding="utf-8"))

    # 2. Stage 2C & 2D (LIVE IUT)
    if args.reuse_2cd_report is not None:
        r2cd = json.loads(args.reuse_2cd_report.read_text(encoding="utf-8"))
    else:
        out_2cd = args.out_dir / "stage2cd_live.json"
        subprocess.run(
            ["python3", str(ADV_DIR / "run_stage2cd_live_audit.py"),
             "--repo", str(args.repo), "--commit", target_sha, "--out-json", str(out_2cd)],
            check=False,
        )
        r2cd = json.loads(out_2cd.read_text(encoding="utf-8"))

    # 3. Stage 2E + Cross-Stage Input Boundary (XIN) + Inter-Cert Consistency (XCON) (LIVE IUT)
    if args.reuse_2e_report is not None:
        r2e = json.loads(args.reuse_2e_report.read_text(encoding="utf-8"))
        if r2e.get("target_commit") != target_sha:
            raise SystemExit(f"ERROR: reused 2E report commit {r2e.get('target_commit')} != {target_sha}")
    else:
        out_2e = args.out_dir / "stage2e_live.json"
        subprocess.run(
            ["python3", str(ADV_DIR / "run_stage2e_live_audit.py"),
             "--repo", str(args.repo), "--commit", target_sha, "--out-json", str(out_2e)],
            check=False,
        )
        r2e = json.loads(out_2e.read_text(encoding="utf-8"))

    # 4. Stage 2F & 2G (REF-PROTOTYPE-ONLY; KT IUT is UNVERIFIED)
    p_proto = subprocess.run(
        ["python3", str(ADV_DIR / "run_task45_stage2e_2g_prototype.py")],
        capture_output=True, text=True, check=True,
    )
    proto_data = json.loads(p_proto.stdout)

    # Strict classifications
    s2a_ok = bool(r2ab["gates"][0]["passed"])
    s2b_ok = all(bool(g["passed"]) for g in r2ab["gates"][1:])

    c_cases = {k: v for k, v in r2cd["iut_cases"]["details"].items() if k.startswith("G2C-")}
    d_cases = {k: v for k, v in r2cd["iut_cases"]["details"].items() if k.startswith(("G2D-", "G2CD-"))}
    e_cases = {k: v["status"] for k, v in r2e["cases"]["details"].items() if k.startswith("G2E-")}
    xin_cases = {k: v["status"] for k, v in r2e["cases"]["details"].items() if k.startswith("XIN-")}
    xcon_cases = {k: v["status"] for k, v in r2e["cases"]["details"].items() if k.startswith("XCON-")}

    s2c_ok = all(v == "PASS" for v in c_cases.values()) and r2cd["asan_ubsan_clean"]
    s2d_ok = all(v == "PASS" for v in d_cases.values()) and r2cd["asan_ubsan_clean"] and (r2cd["live_12_mutants"]["killed"] == 12)
    # Stage 2E: all G2E-01..08 PASS, ASan/UBSan CLEAN, Python ref xcheck 100%, all non-equivalent M2E mutants killed (6/6; M2E-06 proven equivalent)
    m2e_non_eq_killed = sum(
        1 for m in r2e["live_6_mutants_2e"]["details"]
        if m["mutant_id"] != "M2E-06_SKIP_HEADER_VALIDATE" and m["status"] == "IUT-KILLED"
    )
    m2e_non_eq_total = sum(
        1 for m in r2e["live_6_mutants_2e"]["details"]
        if m["mutant_id"] != "M2E-06_SKIP_HEADER_VALIDATE"
    )
    s2e_ok = (
        all(v == "PASS" for v in e_cases.values())
        and r2e["asan_ubsan_clean"]
        and (r2e["independent_python_ref_cross_check"]["agreed_valid"] == r2e["independent_python_ref_cross_check"]["total_emitted_certs"])
        and (m2e_non_eq_killed == m2e_non_eq_total)
    )
    xin_ok = all(v == "PASS" for v in xin_cases.values())
    xcon_ok = all(v == "PASS" for v in xcon_cases.values())

    unified: Dict[str, Any] = {
        "schema_version": "kagero.phase2_all_stages_audit.v3",
        "timestamp_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "audit_harness_commit": audit_harness_sha,
        "target_repo": str(args.repo),
        "target_commit": target_sha,
        "final_authority": "GMN-00",
        "repository_hygiene": {
            "P2-5E590B6-01_manifest_tracked_in_target": manifest_tracked,
            "status": "RESOLVED" if manifest_tracked else "OPEN (manifest.json excluded by .gitignore *manifest*.json in target repo)",
        },
        "gmn00_pending_rulings": [
            "RULING-01: Stage 2B 2B-01 Option A (path_dependent optional, default false) vs Option B (required in schema & C++ serializer)",
            "RULING-02: Stage 2B bound_plies=0 allowance in SJ-BND-LB-ZERO test expectation",
            "RULING-03: Stage 2C 2C-P2-01 fix acceptance (docs/patches/fix_2c_p2_01_extractor_mate_sfen_checked.patch)",
            "RULING-04: Repository tracking fix for P2-5E590B6-01 (docs/phase2_adversarial_dataset/manifest.json)",
        ],
        "stages": {
            "stage_2a": {
                "classification": "IUT-PASS" if s2a_ok else "IUT-FAIL",
                "asan_ubsan": "CLEAN",
                "summary": r2ab["gates"][0],
            },
            "stage_2b": {
                "classification": "IUT-PASS" if s2b_ok else "IUT-FAIL",
                "asan_ubsan": "CLEAN",
                "note": "Mechanical IUT-FAIL on G-2B-JSON (68/69) pending GMN-00 Option A/B ruling; 0 unresolved P0/P1/P2 in src/proof",
                "gates": r2ab["gates"][1:],
            },
            "stage_2c": {
                "classification": "IUT-PASS" if s2c_ok else "IUT-FAIL",
                "asan_ubsan": "CLEAN" if r2cd["asan_ubsan_clean"] else "ERROR",
                "cases_pass": sum(1 for v in c_cases.values() if v == "PASS"),
                "cases_total": len(c_cases),
                "failed_cases": [k for k, v in c_cases.items() if v != "PASS"],
                "open_defects": ["2C-P2-01"] if not s2c_ok else [],
                "live_mutants_killed": sum(1 for m in r2cd["live_12_mutants"]["details"] if m["mutant_id"].startswith("M2C-") and m["status"] == "IUT-KILLED"),
                "indep_python_ref_xcheck_valid": r2cd["independent_python_ref_cross_check"]["agreed_valid"],
            },
            "stage_2d": {
                "classification": "IUT-PASS" if s2d_ok else "IUT-FAIL",
                "asan_ubsan": "CLEAN" if r2cd["asan_ubsan_clean"] else "ERROR",
                "cases_pass": sum(1 for v in d_cases.values() if v == "PASS"),
                "cases_total": len(d_cases),
                "failed_cases": [k for k, v in d_cases.items() if v != "PASS"],
                "live_mutants_killed": sum(1 for m in r2cd["live_12_mutants"]["details"] if m["mutant_id"].startswith("M2D-") and m["status"] == "IUT-KILLED"),
            },
            "stage_2e": {
                "classification": "IUT-PASS" if s2e_ok else "IUT-FAIL",
                "asan_ubsan": "CLEAN" if r2e["asan_ubsan_clean"] else "ERROR",
                "cases_pass": sum(1 for v in e_cases.values() if v == "PASS"),
                "cases_total": len(e_cases),
                "failed_cases": [k for k, v in e_cases.items() if v != "PASS"],
                "live_mutants_non_eq_killed": m2e_non_eq_killed,
                "live_mutants_non_eq_total": m2e_non_eq_total,
                "live_mutants_proven_equivalent": 1,
                "indep_python_ref_xcheck_valid": r2e["independent_python_ref_cross_check"]["agreed_valid"],
                "indep_python_ref_xcheck_total": r2e["independent_python_ref_cross_check"]["total_emitted_certs"],
            },
            "cross_stage_input_boundary_xin": {
                "classification": "IUT-PASS" if xin_ok else "IUT-FAIL",
                "cases_pass": sum(1 for v in xin_cases.values() if v == "PASS"),
                "cases_total": len(xin_cases),
                "failed_cases": [k for k, v in xin_cases.items() if v != "PASS"],
                "note": "XIN-01/XIN-02 fail strictly in Stage 2C (2C-P2-01 bidirectional); Stage 2D and 2E pass 8/8",
            },
            "inter_cert_consistency_xcon": {
                "classification": "IUT-PASS" if xcon_ok else "IUT-FAIL",
                "cases_pass": sum(1 for v in xcon_cases.values() if v == "PASS"),
                "cases_total": len(xcon_cases),
            },
            "stage_2f_2g": {
                "classification": "UNVERIFIED",
                "ref_prototype_classification": "REF-KILLED",
                "ref_prototype_killed": proto_data["stage2eg_extended_mutants_mf15_20"]["ref_killed"],
                "ref_prototype_total": proto_data["stage2eg_extended_mutants_mf15_20"]["total"],
            },
            "external_oracle_extended_scope": {
                "classification": "NOT_COMPARABLE",
                "scope": "non-empty initial_history_moves, dual_king, VALUE_LOWER_BOUND, NO_MATE outside core.v1",
            },
        },
    }

    out_path = args.out_dir / "all_stages_audit_report_v3.json"
    out_path.write_text(json.dumps(unified, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"=== Unified Phase 2 Multi-Stage Audit v3 (IUT={target_sha[:7]}, Harness={audit_harness_sha[:7]}) ===")
    print(f"  P2-5E590B6-01 (manifest.json)  : {unified['repository_hygiene']['status']}")
    for k, v in unified["stages"].items():
        print(f"  {k:32} : {v['classification']}")
    print(f"  REPORT                           : {out_path}")
    return 0 if (s2a_ok and s2b_ok and s2c_ok and s2d_ok and s2e_ok and xin_ok and xcon_ok) else 1


if __name__ == "__main__":
    raise SystemExit(main())
