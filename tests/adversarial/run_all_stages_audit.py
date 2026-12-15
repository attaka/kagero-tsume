#!/usr/bin/env python3
"""
TASK-45: Unified Single-Command Multi-Stage Acceptance Orchestrator (Stage 2A..2G).
- Executes Stage 2A & 2B live against any fixed --commit via hermetic `git archive` (`run_acceptance_gates.py`).
- Executes Stage 2C..2G prototype reference checks (strictly tagged REF-PROTOTYPE-ONLY; KT IUT status is
  explicitly reported as NOT_IMPLEMENTED_UNVERIFIED until KT Stage 2C..2G commits exist).
- Never conflates REF-PASS with IUT-PASS and never inflates overall PASS counts.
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
    p = subprocess.run(
        ["git", "-C", str(repo), "rev-parse", f"{rev}^{{commit}}"],
        capture_output=True, text=True, check=True,
    )
    return p.stdout.strip()


def main() -> int:
    ap = argparse.ArgumentParser(description="Unified Phase 2 Multi-Stage Independent Acceptance Orchestrator")
    ap.add_argument("--repo", type=Path, required=True, help="Path to target kagero-tsume repo")
    ap.add_argument("--commit", type=str, required=True, help="Target fixed commit SHA (no silent default)")
    ap.add_argument("--out-dir", type=Path, required=True, help="Output directory for logs & JSON report")
    ap.add_argument("--reuse-2ab-report", type=Path, default=None, help="Optional verified Stage 2A/2B JSON report matching --commit")
    args = ap.parse_args()

    full_sha = resolve_commit_sha(args.repo, args.commit)
    args.out_dir.mkdir(parents=True, exist_ok=True)

    # 1. Stage 2A & 2B (LIVE IUT)
    if args.reuse_2ab_report is not None:
        r2ab = json.loads(args.reuse_2ab_report.read_text(encoding="utf-8"))
        if r2ab.get("target_commit") != full_sha:
            raise SystemExit(f"ERROR: reused report commit {r2ab.get('target_commit')} != resolved {full_sha}")
    else:
        sub_out = args.out_dir / "stage2ab"
        subprocess.run(
            [
                "python3", str(ADV_DIR / "run_acceptance_gates.py"),
                "--repo", str(args.repo),
                "--commit", full_sha,
                "--out-dir", str(sub_out),
            ],
            check=False,
        )
        r2ab = json.loads((sub_out / "acceptance_report.json").read_text(encoding="utf-8"))

    # 2. Stage 2C..2G (REF-PROTOTYPE-ONLY until KT implements them)
    p_proto = subprocess.run(
        ["python3", str(ADV_DIR / "run_task45_stage2e_2g_prototype.py")],
        capture_output=True, text=True, check=True,
    )
    proto_data = json.loads(p_proto.stdout)

    unified: Dict[str, Any] = {
        "schema_version": "kagero.phase2_all_stages_audit.v1",
        "timestamp_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "target_repo": str(args.repo),
        "target_commit": full_sha,
        "final_authority": "GMN-00",
        "stages": {
            "stage_2a": {
                "iut_status": "MEASURED",
                "gate_result": "PASS" if r2ab["gates"][0]["passed"] else "FAIL",
                "summary": r2ab["gates"][0],
            },
            "stage_2b": {
                "iut_status": "MEASURED",
                "gate_result": "PASS" if all(g["passed"] for g in r2ab["gates"][1:]) else "FAIL",
                "gates": r2ab["gates"][1:],
            },
            "stage_2c_2d": {
                "iut_status": "NOT_IMPLEMENTED_UNVERIFIED",
                "ref_prototype_mutants_killed": proto_data["stage2cd_shared_defect_mutants"]["ref_killed"],
                "ref_prototype_mutants_total": proto_data["stage2cd_shared_defect_mutants"]["total"],
            },
            "stage_2e_2g": {
                "iut_status": "NOT_IMPLEMENTED_UNVERIFIED",
                "ref_prototype_mutants_killed": proto_data["stage2eg_extended_mutants_mf15_20"]["ref_killed"],
                "ref_prototype_mutants_total": proto_data["stage2eg_extended_mutants_mf15_20"]["total"],
            },
        },
        "overall_iut_stage2ab_recommendation": r2ab["overall_recommendation"],
    }

    out_path = args.out_dir / "all_stages_audit_report.json"
    out_path.write_text(json.dumps(unified, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"=== Unified Phase 2 Multi-Stage Audit ({full_sha[:7]}) ===")
    print(f"  Stage 2A (IUT)      : {unified['stages']['stage_2a']['gate_result']}")
    print(f"  Stage 2B (IUT)      : {unified['stages']['stage_2b']['gate_result']}")
    print(f"  Stage 2C/2D         : {unified['stages']['stage_2c_2d']['iut_status']} (REF prototype {unified['stages']['stage_2c_2d']['ref_prototype_mutants_killed']}/{unified['stages']['stage_2c_2d']['ref_prototype_mutants_total']} KILLED)")
    print(f"  Stage 2E..2G        : {unified['stages']['stage_2e_2g']['iut_status']} (REF prototype {unified['stages']['stage_2e_2g']['ref_prototype_mutants_killed']}/{unified['stages']['stage_2e_2g']['ref_prototype_mutants_total']} KILLED)")
    print(f"  REPORT              : {out_path}")
    return 0 if unified["overall_iut_stage2ab_recommendation"] == "APPROVE" else 1


if __name__ == "__main__":
    raise SystemExit(main())
