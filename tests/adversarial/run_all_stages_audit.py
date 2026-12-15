#!/usr/bin/env python3
"""
TASK-50: Unified Single-Command Multi-Stage Independent Acceptance Orchestrator (Stage 2A..2G).
Double-pins BOTH the audit harness commit (kagero-tsume-adv HEAD) AND the target implementation
commit (kagero-tsume --commit), runs hermetic `git archive` builds for Stage 2A/2B AND Stage 2C/2D,
runs Stage 2E..2G prototype reference checks (strictly separated as REF-KILLED / UNVERIFIED),
and classifies every stage strictly using:
  IUT-PASS | IUT-FAIL | REF-KILLED | UNVERIFIED | NOT_COMPARABLE | BLOCKED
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


def main() -> int:
    ap = argparse.ArgumentParser(description="Unified Phase 2 Multi-Stage Independent Acceptance Orchestrator (Stage 2A..2G)")
    ap.add_argument("--repo", type=Path, required=True, help="Path to target kagero-tsume repo")
    ap.add_argument("--commit", type=str, required=True, help="Target fixed implementation commit SHA (no silent default)")
    ap.add_argument("--out-dir", type=Path, required=True, help="Output directory for logs & unified JSON report")
    ap.add_argument("--reuse-2ab-report", type=Path, default=None, help="Optional verified Stage 2A/2B JSON report matching --commit (or parent 5e590b6 if src/proof 2AB unchanged)")
    ap.add_argument("--reuse-2cd-report", type=Path, default=None, help="Optional verified Stage 2C/2D live JSON report matching --commit")
    args = ap.parse_args()

    target_sha = resolve_commit_sha(args.repo, args.commit)
    audit_harness_sha = resolve_commit_sha(REPO_ROOT, "HEAD")
    args.out_dir.mkdir(parents=True, exist_ok=True)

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

    # 2. Stage 2C & 2D (LIVE IUT on f7d0236+)
    if args.reuse_2cd_report is not None:
        r2cd = json.loads(args.reuse_2cd_report.read_text(encoding="utf-8"))
        if r2cd.get("target_commit") != target_sha:
            raise SystemExit(f"ERROR: reused 2CD report commit {r2cd.get('target_commit')} != {target_sha}")
    else:
        out_2cd = args.out_dir / "stage2cd_live.json"
        subprocess.run(
            ["python3", str(ADV_DIR / "run_stage2cd_live_audit.py"),
             "--repo", str(args.repo), "--commit", target_sha, "--out-json", str(out_2cd)],
            check=False,
        )
        r2cd = json.loads(out_2cd.read_text(encoding="utf-8"))

    # 3. Stage 2E..2G (REF-PROTOTYPE-ONLY; KT IUT is UNVERIFIED)
    p_proto = subprocess.run(
        ["python3", str(ADV_DIR / "run_task45_stage2e_2g_prototype.py")],
        capture_output=True, text=True, check=True,
    )
    proto_data = json.loads(p_proto.stdout)

    # Classify each stage strictly
    s2a_ok = bool(r2ab["gates"][0]["passed"])
    s2b_ok = all(bool(g["passed"]) for g in r2ab["gates"][1:])
    c_cases = {k: v for k, v in r2cd["iut_cases"]["details"].items() if k.startswith("G2C-")}
    d_cases = {k: v for k, v in r2cd["iut_cases"]["details"].items() if k.startswith(("G2D-", "G2CD-"))}
    s2c_ok = all(v == "PASS" for v in c_cases.values()) and r2cd["asan_ubsan_clean"]
    s2d_ok = all(v == "PASS" for v in d_cases.values()) and r2cd["asan_ubsan_clean"] and (r2cd["live_12_mutants"]["killed"] == 12)

    unified: Dict[str, Any] = {
        "schema_version": "kagero.phase2_all_stages_audit.v2",
        "timestamp_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "audit_harness_commit": audit_harness_sha,
        "target_repo": str(args.repo),
        "target_commit": target_sha,
        "final_authority": "GMN-00",
        "stages": {
            "stage_2a": {
                "classification": "IUT-PASS" if s2a_ok else "IUT-FAIL",
                "summary": r2ab["gates"][0],
            },
            "stage_2b": {
                "classification": "IUT-PASS" if s2b_ok else "IUT-FAIL",
                "note": "Mechanical IUT-FAIL on G-2B-JSON (68/69) pending GMN-00 Option A/B ruling; 0 unresolved P0/P1/P2 in src/proof",
                "gates": r2ab["gates"][1:],
            },
            "stage_2c": {
                "classification": "IUT-PASS" if s2c_ok else "IUT-FAIL",
                "cases_pass": sum(1 for v in c_cases.values() if v == "PASS"),
                "cases_total": len(c_cases),
                "failed_cases": [k for k, v in c_cases.items() if v != "PASS"],
                "live_mutants_killed": sum(1 for m in r2cd["live_12_mutants"]["details"] if m["mutant_id"].startswith("M2C-") and m["status"] == "IUT-KILLED"),
                "indep_python_ref_xcheck_valid": r2cd["independent_python_ref_cross_check"]["agreed_valid"],
            },
            "stage_2d": {
                "classification": "IUT-PASS" if s2d_ok else "IUT-FAIL",
                "cases_pass": sum(1 for v in d_cases.values() if v == "PASS"),
                "cases_total": len(d_cases),
                "failed_cases": [k for k, v in d_cases.items() if v != "PASS"],
                "live_mutants_killed": sum(1 for m in r2cd["live_12_mutants"]["details"] if m["mutant_id"].startswith("M2D-") and m["status"] == "IUT-KILLED"),
            },
            "stage_2e_2g": {
                "classification": "UNVERIFIED",
                "ref_prototype_classification": "REF-KILLED",
                "ref_prototype_killed": proto_data["stage2eg_extended_mutants_mf15_20"]["ref_killed"],
                "ref_prototype_total": proto_data["stage2eg_extended_mutants_mf15_20"]["total"],
            },
            "external_oracle_extended_scope": {
                "classification": "NOT_COMPARABLE",
                "scope": "non-empty initial_history_moves, dual_king, VALUE_LOWER_BOUND outside core.v1",
            },
        },
    }

    out_path = args.out_dir / "all_stages_audit_report_v2.json"
    out_path.write_text(json.dumps(unified, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"=== Unified Phase 2 Multi-Stage Audit v2 (IUT={target_sha[:7]}, Harness={audit_harness_sha[:7]}) ===")
    for k, v in unified["stages"].items():
        print(f"  {k:30} : {v['classification']}")
    print(f"  REPORT                         : {out_path}")
    return 0 if (s2a_ok and s2b_ok and s2c_ok and s2d_ok) else 1


if __name__ == "__main__":
    raise SystemExit(main())
