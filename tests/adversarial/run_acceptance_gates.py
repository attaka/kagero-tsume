#!/usr/bin/env python3
"""
TASK-31: Unified Single-Command Automated Acceptance Gate Runner for Kagero Phase 2 (Stage 2A & 2B).

Executes all 5 TASK-24 acceptance gates hermetically against any fixed git commit via `git archive`:
  - G-2A      : test_phase2a_independent_audit.cpp (33 cases, ASan/UBSan, unchanged expectations)
  - G-2B-NAT  : Native direct raw JSON (11 cases: NAT-01..08, NAT-BE-01/02, NAT-09; zero adapter)
  - G-2B-JSON : Strict JSON adversarial matrix (69 cases, ASan/UBSan, zero adapter)
  - G-2B-ADV  : 61-case adversarial dataset (Confirmed 60 + Open 1, legacy header-only compat, zero repair)
  - G-2B-MUT  : 35-mutant live campaign (M01..M13, including automatic post-fix re-injection of P2-01 & 2B-P2-01)

Outputs:
  - Raw per-gate log files in --out-dir
  - Machine-readable `acceptance_report.json` with separated `verdict_match` & `reason_match`
  - Exit code 0 ONLY if ALL 5 gates PASS (APPROVE-eligible); exit code 1 otherwise (REJECT)
"""

from __future__ import annotations

import argparse
import datetime
import json
import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_KAGERO_REPO = Path("/Users/ataka/kagero-tsume")
PHASE2A_TEST_CPP = REPO_ROOT / "tests" / "adversarial" / "test_phase2a_independent_audit.cpp"
STAGE2B_RUNNER_CPP = REPO_ROOT / "tests" / "adversarial" / "run_stage2b_iut_audit.cpp"
MANIFEST_PATH = REPO_ROOT / "docs" / "phase2_adversarial_dataset" / "manifest.json"
NATIVE_MANIFEST_PATH = REPO_ROOT / "docs" / "phase2_adversarial_dataset" / "native_direct" / "native_manifest.json"


def resolve_commit(repo: Path, ref: str) -> str:
    return subprocess.run(
        ["git", "-C", str(repo), "rev-parse", "--verify", ref],
        capture_output=True, text=True, check=True,
    ).stdout.strip()


def extract_commit_src(repo: Path, commit_sha: str, dest: Path) -> Path:
    dest.mkdir(parents=True, exist_ok=True)
    tar_p = subprocess.run(
        ["git", "-C", str(repo), "archive", commit_sha, "src/proof"],
        capture_output=True, check=True,
    )
    subprocess.run(["tar", "-xf", "-", "-C", str(dest)], input=tar_p.stdout, check=True)
    return dest / "src"


def run_g_2a(src_dir: Path, work_dir: Path, log_path: Path) -> Dict[str, Any]:
    out_bin = work_dir / "bin_g_2a"
    cp = subprocess.run(
        [
            "clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined",
            f"-I{src_dir}", str(PHASE2A_TEST_CPP), "-o", str(out_bin),
        ],
        capture_output=True, text=True, timeout=60,
    )
    if cp.returncode != 0:
        log_path.write_text(f"COMPILE ERROR:\n{cp.stderr}\n", encoding="utf-8")
        return {"gate": "G-2A", "passed": False, "compile_ok": False, "exit_code": cp.returncode}

    rp = subprocess.run([str(out_bin)], capture_output=True, text=True, timeout=30)
    log_path.write_text(f"STDOUT:\n{rp.stdout}\nSTDERR:\n{rp.stderr}\n", encoding="utf-8")
    passed_cnt = rp.stdout.count("[PASS]")
    failed_cnt = rp.stdout.count("[FAIL]")
    return {
        "gate": "G-2A",
        "passed": (rp.returncode == 0 and failed_cnt == 0 and passed_cnt == 33),
        "compile_ok": True,
        "exit_code": rp.returncode,
        "pass_count": passed_cnt,
        "fail_count": failed_cnt,
        "total": passed_cnt + failed_cnt,
        "asan_ubsan_clean": ("AddressSanitizer" not in rp.stderr and "UndefinedBehaviorSanitizer" not in rp.stderr),
    }


def compile_stage2b_bin(src_dir: Path, out_bin: Path, sanitizers: bool = True) -> subprocess.CompletedProcess:
    cmd = ["clang++", "-std=c++20", "-O0"]
    if sanitizers:
        cmd.append("-fsanitize=address,undefined")
    cmd += [
        f"-I{src_dir}",
        str(STAGE2B_RUNNER_CPP),
        str(src_dir / "proof" / "verifier.cpp"),
        str(src_dir / "proof" / "cert_json.cpp"),
        "-o", str(out_bin),
    ]
    return subprocess.run(cmd, capture_output=True, text=True, timeout=60)


def invoke_2b(bin_path: Path, json_path: Path, budget: Optional[Dict[str, Any]] = None, scope: str = "internal") -> Dict[str, Any]:
    b = budget or {}
    args = [
        str(bin_path), str(json_path),
        str(b.get("max_verify_nodes", "-")),
        str(b.get("max_verify_bytes", "-")),
        "1" if b.get("force_deadline_expired") else "0",
        "1" if b.get("external_stop") else "0",
        "1" if b.get("simulate_sat_bound_overflow") else "0",
        scope,
    ]
    p = subprocess.run(args, capture_output=True, text=True, timeout=15)
    if not p.stdout.strip():
        return {"status": "CRASH", "failure_kind": "CRASH", "stderr": p.stderr}
    res = json.loads(p.stdout.strip())
    res["stderr"] = p.stderr
    return res


def run_g_2b_nat(bin_2b: Path, work_dir: Path, log_path: Path) -> Dict[str, Any]:
    nm = json.loads(NATIVE_MANIFEST_PATH.read_text(encoding="utf-8"))
    lines: List[str] = []
    v_ok = r_ok = 0
    total = 0
    mismatches: List[Dict[str, Any]] = []

    for c in nm["cases"]:
        total += 1
        p = NATIVE_MANIFEST_PATH.parent / c["file"]
        res = invoke_2b(bin_2b, p)
        st_ok = (res["status"] == c["expected_status"])
        fk_ok = (res["failure_kind"] == c["expected_failure_kind"])
        if st_ok:
            v_ok += 1
        if st_ok and fk_ok:
            r_ok += 1
        else:
            mismatches.append({"case_id": c["case_id"], "got": f"{res['status']}/{res['failure_kind']}", "exp": f"{c['expected_status']}/{c['expected_failure_kind']}"})
        lines.append(f"{c['case_id']:10} got={res['status']}/{res['failure_kind']} exp={c['expected_status']}/{c['expected_failure_kind']}")

    # Include NAT-09 (odd-length initial_history_moves) from TASK-25
    nat09_payload = {
        "format_version": "kagero.cert.v1",
        "certificate_kind": "mate",
        "ruleset": {
            "king_mode": "single_king",
            "defender_hand_mode": "remaining",
            "history_contract": "contract_b",
            "mudaai_mode": "none_base_model",
            "uchifuzume": "forbidden",
        },
        "initial_sfen": "6lk1/9/8P/9/9/9/9/9/9 w G 1",
        "initial_history_moves": ["2a1a"],
        "attacker": "black",
        "bound_plies": None,
        "claim": "forced_mate",
        "claim_scope": "conditional_on_initial_history",
        "dag": {
            "root": 0,
            "nodes": [
                {"id": 0, "kind": "attack_or", "path_dependent": False, "edges": [{"move": "G*1b", "child": 1}]},
                {"id": 1, "kind": "mated", "path_dependent": False, "edges": []},
            ],
        },
    }
    nat09_p = work_dir / "NAT-09.json"
    nat09_p.write_text(json.dumps(nat09_payload, ensure_ascii=False), encoding="utf-8")
    total += 1
    res09 = invoke_2b(bin_2b, nat09_p)
    st_ok = (res09["status"] == "VALID")
    fk_ok = (res09["failure_kind"] == "NONE")
    if st_ok:
        v_ok += 1
    if st_ok and fk_ok:
        r_ok += 1
    else:
        mismatches.append({"case_id": "NAT-09", "got": f"{res09['status']}/{res09['failure_kind']}", "exp": "VALID/NONE"})
    lines.append(f"{'NAT-09':10} got={res09['status']}/{res09['failure_kind']} exp=VALID/NONE")

    log_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return {
        "gate": "G-2B-NAT",
        "passed": (v_ok == total and r_ok == total),
        "total": total,
        "verdict_match": v_ok,
        "reason_match": r_ok,
        "mismatches": mismatches,
    }


def run_g_2b_json(log_path: Path) -> Dict[str, Any]:
    p = subprocess.run(
        ["python3", str(REPO_ROOT / "tests" / "adversarial" / "run_strict_json_audit.py")],
        capture_output=True, text=True, timeout=60,
    )
    log_path.write_text(p.stdout + "\n" + p.stderr, encoding="utf-8")
    # Parse verdict_match and reason_match from TOTAL line
    tot = v_ok = r_ok = 0
    for line in p.stdout.splitlines():
        if line.strip().startswith("TOTAL"):
            parts = line.split()
            for tok in parts:
                if tok.startswith("total="):
                    tot = int(tok.split("=")[1])
                elif tok.startswith("verdict_match="):
                    v_ok = int(tok.split("=")[1].split("/")[0])
                elif tok.startswith("reason_match="):
                    r_ok = int(tok.split("=")[1].split("/")[0])
    return {
        "gate": "G-2B-JSON",
        "passed": (tot > 0 and v_ok == tot),
        "total": tot,
        "verdict_match": v_ok,
        "reason_match": r_ok,
    }


def run_g_2b_adv(bin_2b: Path, work_dir: Path, log_path: Path) -> Dict[str, Any]:
    m = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    lines: List[str] = []
    conf_tot = conf_v = conf_r = 0
    open_tot = open_v = open_r = 0
    reason_diffs: List[Dict[str, Any]] = []

    for c in m["cases"]:
        cid = c["case_id"]
        src_p = MANIFEST_PATH.parent / c["file"]
        run_p = src_p
        if cid != "ADV-11F":
            try:
                obj = json.loads(src_p.read_text(encoding="utf-8"))
                if isinstance(obj, dict):
                    rs = obj.get("ruleset")
                    if isinstance(rs, dict) and "defender_hand_mode" not in rs:
                        rs["defender_hand_mode"] = "remaining"
                    if "claim_scope" not in obj:
                        hist = obj.get("initial_history_moves", [])
                        obj["claim_scope"] = "conditional_on_initial_history" if hist else "positional_and_history"
                    run_p = work_dir / f"adv_{cid}.json"
                    run_p.write_text(json.dumps(obj, ensure_ascii=False), encoding="utf-8")
            except Exception:
                pass
        res = invoke_2b(bin_2b, run_p, c.get("budget_override"))
        st_ok = (res["status"] == c["expected_status"])
        fk_ok = (res["failure_kind"] == c["expected_failure_kind"])
        spec_st = c.get("spec_status", c.get("status", "confirmed"))
        if spec_st == "open":
            open_tot += 1
            if st_ok:
                open_v += 1
            if st_ok and fk_ok:
                open_r += 1
        else:
            conf_tot += 1
            if st_ok:
                conf_v += 1
            if st_ok and fk_ok:
                conf_r += 1
            elif st_ok and not fk_ok:
                reason_diffs.append({"case_id": cid, "got": res["failure_kind"], "exp": c["expected_failure_kind"]})
        lines.append(f"{cid:10} [{spec_st:9}] got={res['status']}/{res['failure_kind']} exp={c['expected_status']}/{c['expected_failure_kind']}")

    log_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return {
        "gate": "G-2B-ADV",
        "passed": (conf_v == conf_tot),
        "confirmed": {"total": conf_tot, "verdict_match": conf_v, "reason_match": conf_r},
        "open": {"total": open_tot, "verdict_match": open_v, "reason_match": open_r},
        "reason_diffs": reason_diffs,
    }


def run_g_2b_mut(log_path: Path) -> Dict[str, Any]:
    p1 = subprocess.run(
        ["python3", str(REPO_ROOT / "tests" / "adversarial" / "run_stage2b_mutations.py")],
        capture_output=True, text=True, timeout=180,
    )
    p2 = subprocess.run(
        ["python3", str(REPO_ROOT / "tests" / "adversarial" / "run_task25_survivors.py")],
        capture_output=True, text=True, timeout=60,
    )
    log_path.write_text("=== BASE 35-MUTANT CAMPAIGN ===\n" + p1.stdout + "\n=== TASK-25 SURVIVORS ===\n" + p2.stdout, encoding="utf-8")
    killed_base = 0
    preexist = 0
    for line in p1.stdout.splitlines():
        if line.startswith("KILLED"):
            killed_base = int(line.split(":")[1].strip())
        elif line.startswith("PREEXISTING_DEFECT_IN_IUT"):
            preexist = int(line.split(":")[1].strip().split()[0])
    killed_surv = 0
    for line in p2.stdout.splitlines():
        if line.startswith("TASK-25 Survivor Resolution:"):
            killed_surv = int(line.split(":")[1].strip().split("/")[0])
    total_killed = killed_base + killed_surv
    return {
        "gate": "G-2B-MUT",
        "passed": (total_killed == 35 and preexist == 0),
        "total_mutants": 35,
        "killed": total_killed,
        "survived": 35 - total_killed - preexist,
        "preexisting_defect_in_iut": preexist,
        "unverifiable": 0,
        "post_fix_reinjection_ready": ["M12_SKIP_CORE_V1_EMPTY_HIST", "M13_ALLOW_MISSING_HEADER_FIELDS"],
    }


def main() -> int:
    ap = argparse.ArgumentParser(description="TASK-31 Automated 5-Gate Acceptance Runner")
    ap.add_argument("--repo", type=Path, default=DEFAULT_KAGERO_REPO)
    ap.add_argument("--commit", type=str, default="9a94a0a")
    ap.add_argument("--out-dir", type=Path, default=Path("/tmp/kagero_acceptance_gates"))
    ap.add_argument("--skip-mutants", action="store_true", help="Skip 35-mutant build for fast smoke runs")
    args = ap.parse_args()

    commit_sha = resolve_commit(args.repo, args.commit)
    args.out_dir.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory() as td_str:
        td = Path(td_str)
        src_dir = extract_commit_src(args.repo, commit_sha, td / "src_extract")
        g2a = run_g_2a(src_dir, td, args.out_dir / "gate_g_2a.log")

        bin_2b = td / "bin_2b"
        cp2b = compile_stage2b_bin(src_dir, bin_2b, sanitizers=True)
        if cp2b.returncode != 0:
            (args.out_dir / "gate_2b_compile.log").write_text(cp2b.stderr, encoding="utf-8")
            raise SystemExit(2)

        g2b_nat = run_g_2b_nat(bin_2b, td, args.out_dir / "gate_g_2b_nat.log")
        g2b_json = run_g_2b_json(args.out_dir / "gate_g_2b_json.log")
        g2b_adv = run_g_2b_adv(bin_2b, td, args.out_dir / "gate_g_2b_adv.log")
        g2b_mut = (
            {"gate": "G-2B-MUT", "passed": False, "skipped": True}
            if args.skip_mutants
            else run_g_2b_mut(args.out_dir / "gate_g_2b_mut.log")
        )

    gates = [g2a, g2b_nat, g2b_json, g2b_adv, g2b_mut]
    all_passed = all(g.get("passed", False) for g in gates)
    report = {
        "schema_version": "kagero.acceptance_gates.v1",
        "timestamp_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "target_commit": commit_sha,
        "isolation_mode": "git_archive_hermetic",
        "overall_recommendation": "APPROVE_ELIGIBLE" if all_passed else "REJECT",
        "final_authority": "GMN-00",
        "gates": gates,
    }
    report_path = args.out_dir / "acceptance_report.json"
    report_path.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")

    print(f"=== TASK-31 Automated 5-Gate Acceptance Run ({commit_sha[:7]}) ===")
    for g in gates:
        print(f"  {g['gate']:10} : {'PASS' if g.get('passed') else 'FAIL'} | {json.dumps({k: v for k, v in g.items() if k not in ('gate', 'passed', 'mismatches', 'reason_diffs')}, ensure_ascii=False)}")
    print(f"OVERALL RECOMMENDATION : {report['overall_recommendation']} (exit_code={0 if all_passed else 1})")
    print(f"REPORT JSON            : {report_path}")
    return 0 if all_passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
