#!/usr/bin/env python3
"""
Generate non-circular Stage C reproducibility lock (STAGE_C_REPRODUCIBILITY_LOCK.json)
and 63-case dataset union diff ledger (DATASET_47_VS_61_DIFF_LEDGER.md).

Circularity rule:
- This script hashes ONLY external immutable commits (`base_rc`, `stage_c_audit`, `oracle`,
  `dataset_61`, `stress`) extracted via `git archive`. It NEVER references the remediation
  branch's own HEAD commit inside the lock file.
- Zero host-specific absolute paths are stored in the generated lock or scripts.
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import subprocess
import tarfile
from pathlib import Path
from typing import Any, Dict, List, Tuple


DEFAULT_SHAS = {
    "base_rc": "9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1",
    "rulings": "033d1079c970313d7ca9efb491941a7ea3cbb9ab",
    "stage_c_audit": "fe3c4cab02776cfa9f91ca4d368b688d4f8da548",
    "oracle": "22f8c05751878d9e8d7901675fa65cbfeb981ff2",
    "dataset_61": "409d58efa74bbc1add999fde2584ae417834ca6a",
    "stress": "f09efea93c1b7c9ca6bc5163390de06df76253c9",
}


def git_archive_sha256_map(repo: Path, commit: str, paths: List[str]) -> Dict[str, Tuple[int, str]]:
    """Extract `paths` from `repo`@`commit` in memory via `git archive` and return {relpath: (size, sha256)}."""
    tar_bytes = subprocess.check_output(["git", "-C", str(repo), "archive", commit, *paths])
    out: Dict[str, Tuple[int, str]] = {}
    with tarfile.open(fileobj=io.BytesIO(tar_bytes), mode="r:*") as tf:
        for member in tf.getmembers():
            if not member.isfile():
                continue
            f = tf.extractfile(member)
            assert f is not None
            data = f.read()
            name = member.name.lstrip("./")
            out[name] = (len(data), hashlib.sha256(data).hexdigest())
    return out


def load_archived_json(repo: Path, commit: str, relpath: str) -> Any:
    raw = subprocess.check_output(["git", "-C", str(repo), "show", f"{commit}:{relpath}"], text=True)
    return json.loads(raw)


def hash_entries(repo: Path, commit: str, paths: List[str]) -> List[Dict[str, Any]]:
    fmap = git_archive_sha256_map(repo, commit, paths)
    entries = []
    for p in sorted(fmap):
        sz, digest = fmap[p]
        entries.append({"path": p, "size_bytes": sz, "sha256": digest})
    return entries


def build_lock(
    kt_repo: Path,
    oracle_repo: Path,
    adv_repo: Path,
    stress_repo: Path,
    audit_repo: Path,
) -> Dict[str, Any]:
    # Verify exact full SHAs exist
    resolved = {
        "base_rc": subprocess.check_output(["git", "-C", str(kt_repo), "rev-parse", f"{DEFAULT_SHAS['base_rc']}^{{commit}}"], text=True).strip(),
        "rulings": subprocess.check_output(["git", "-C", str(kt_repo), "rev-parse", f"{DEFAULT_SHAS['rulings']}^{{commit}}"], text=True).strip(),
        "stage_c_audit": subprocess.check_output(["git", "-C", str(audit_repo), "rev-parse", f"{DEFAULT_SHAS['stage_c_audit']}^{{commit}}"], text=True).strip(),
        "oracle": subprocess.check_output(["git", "-C", str(oracle_repo), "rev-parse", f"{DEFAULT_SHAS['oracle']}^{{commit}}"], text=True).strip(),
        "dataset_61": subprocess.check_output(["git", "-C", str(adv_repo), "rev-parse", f"{DEFAULT_SHAS['dataset_61']}^{{commit}}"], text=True).strip(),
        "stress": subprocess.check_output(["git", "-C", str(stress_repo), "rev-parse", f"{DEFAULT_SHAS['stress']}^{{commit}}"], text=True).strip(),
    }

    base_rc_paths = [
        "Makefile",
        "src/proof",
        "formal/KageroPhase2.lean",
        "THEOREM_ASSUMPTION_MATRIX.md",
        "docs/PROOF_MODEL.md",
        "docs/CERTIFICATE_FORMAT.md",
        "docs/PHASE2_SPEC.md",
        "docs/PHASE2_CONTRACTS.md",
        "docs/PHASE2_DECISIONS.md",
        "docs/PHASE2_RC_FINAL_RECONCILIATION.md",
        "docs/RESEARCH_ARTIFACT_LOCK.json",
        "docs/phase2_adversarial_dataset",
    ]
    rulings_paths = [
        "docs/stage_c_remediation/STAGE_C_FINAL_RULINGS.md",
        "docs/stage_c_remediation/STAGE_C_RULING_LEDGER.md",
    ]
    oracle_paths = [
        "oracle/Makefile",
        "oracle/src/tsume_oracle.cpp",
        "oracle/tests/deep_ply_35_suite.py",
        "oracle/verifier",
        "oracle/docs/ORACLE_CERTIFICATE_SPEC.md",
        "oracle/docs/CROSS_ENGINE_ORACLE_SPEC.md",
    ]
    dataset_61_paths = [
        "docs/phase2_adversarial_dataset",
        "tests/adversarial/run_stage2b_iut_audit.cpp",
        "tests/adversarial/run_stage2b_mutations.py",
    ]
    stress_paths = [
        "docs/audit/agy_independent_review/repro/tsan_stress.cpp",
    ]
    audit_paths = [
        "STAGE_C_INDEPENDENT_FINAL_AUDIT.md",
        "stage_c_acceptance_report.json",
        "UNRESOLVED_STAGE_C.md",
        "algorithm_audit.md",
        "artifact_audit/RESULTS.md",
        "regression_audit/RESULTS.md",
    ]

    return {
        "schema_version": "kagero.stage_c_repro_lock.v1",
        "circular_reference_policy": (
            "Hashes ONLY immutable ancestor/external commits archived via `git archive` "
            "(base_rc, rulings, stage_c_audit, oracle, dataset_61, stress). "
            "Never embeds any commit SHA that writes or updates this lock file to avoid self-referential circularity."
        ),
        "dataset_versions": {
            "dataset_47_bundled": {
                "repo_role": "base_rc",
                "commit": resolved["base_rc"],
                "manifest_path": "docs/phase2_adversarial_dataset/manifest.json",
                "case_count": 47,
            },
            "dataset_61_external": {
                "repo_role": "dataset_61",
                "commit": resolved["dataset_61"],
                "manifest_path": "docs/phase2_adversarial_dataset/manifest.json",
                "case_count": 61,
            },
        },
        "components": {
            "base_rc": {
                "commit": resolved["base_rc"],
                "files": hash_entries(kt_repo, resolved["base_rc"], base_rc_paths),
            },
            "rulings": {
                "commit": resolved["rulings"],
                "files": hash_entries(kt_repo, resolved["rulings"], rulings_paths),
            },
            "oracle": {
                "commit": resolved["oracle"],
                "files": hash_entries(oracle_repo, resolved["oracle"], oracle_paths),
            },
            "dataset_61": {
                "commit": resolved["dataset_61"],
                "files": hash_entries(adv_repo, resolved["dataset_61"], dataset_61_paths),
            },
            "stress": {
                "commit": resolved["stress"],
                "files": hash_entries(stress_repo, resolved["stress"], stress_paths),
            },
            "stage_c_audit": {
                "commit": resolved["stage_c_audit"],
                "files": hash_entries(audit_repo, resolved["stage_c_audit"], audit_paths),
            },
        },
    }


def observe_adv08d(kt_repo: Path, adv_repo: Path) -> Dict[str, Tuple[str, str]]:
    """Run archived 9c5b6bf verifier against ADV-08D from both manifests without mutating either dataset."""
    out: Dict[str, Tuple[str, str]] = {}
    with subprocess.Popen(["mktemp", "-d"], stdout=subprocess.PIPE, text=True) as p:
        td = Path(p.communicate()[0].strip())
    try:
        # Extract src/proof & audit runner
        tar_src = subprocess.check_output(["git", "-C", str(kt_repo), "archive", DEFAULT_SHAS["base_rc"], "src/proof"])
        subprocess.run(["tar", "-xf", "-", "-C", str(td)], input=tar_src, check=True)
        tar_run = subprocess.check_output(
            ["git", "-C", str(adv_repo), "archive", DEFAULT_SHAS["dataset_61"], "tests/adversarial/run_stage2b_iut_audit.cpp"]
        )
        subprocess.run(["tar", "-xf", "-", "-C", str(td)], input=tar_run, check=True)
        bin_p = td / "verifier_bin"
        subprocess.run(
            [
                "clang++",
                "-std=c++20",
                "-O0",
                f"-I{td / 'src'}",
                str(td / "tests/adversarial/run_stage2b_iut_audit.cpp"),
                str(td / "src/proof/verifier.cpp"),
                str(td / "src/proof/cert_json.cpp"),
                "-o",
                str(bin_p),
            ],
            check=True,
        )
        for label, repo, commit in [
            ("47_bundled", kt_repo, DEFAULT_SHAS["base_rc"]),
            ("61_external", adv_repo, DEFAULT_SHAS["dataset_61"]),
        ]:
            raw = subprocess.check_output(
                ["git", "-C", str(repo), "show", f"{commit}:docs/phase2_adversarial_dataset/cases/ADV-08D_lower_bound_uint32_max_overflow.json"],
                text=True,
            )
            obj = json.loads(raw)
            rs = obj.get("ruleset", {})
            if isinstance(rs, dict) and "defender_hand_mode" not in rs:
                rs["defender_hand_mode"] = "remaining"
            if "claim_scope" not in obj:
                hist = obj.get("initial_history_moves", [])
                obj["claim_scope"] = "conditional_on_initial_history" if hist else "positional_and_history"
            jf = td / f"adv08d_{label}.json"
            jf.write_text(json.dumps(obj, ensure_ascii=False), encoding="utf-8")
            # Raw (no budget override)
            p_raw = subprocess.run([str(bin_p), str(jf), "-", "-", "0", "0", "0", "internal"], capture_output=True, text=True, check=False)
            res_raw = json.loads(p_raw.stdout.strip())
            # With manifest budget override (simulate_sat_bound_overflow=true in 47-case)
            p_ov = subprocess.run([str(bin_p), str(jf), "-", "-", "0", "0", "1", "internal"], capture_output=True, text=True, check=False)
            res_ov = json.loads(p_ov.stdout.strip())
            out[f"{label}_raw"] = (res_raw["status"], res_raw["failure_kind"])
            out[f"{label}_sim_ovf"] = (res_ov["status"], res_ov["failure_kind"])
    finally:
        subprocess.run(["rm", "-rf", str(td)], check=False)
    return out


def build_diff_ledger(kt_repo: Path, adv_repo: Path) -> str:
    m47 = load_archived_json(kt_repo, DEFAULT_SHAS["base_rc"], "docs/phase2_adversarial_dataset/manifest.json")
    m61 = load_archived_json(adv_repo, DEFAULT_SHAS["dataset_61"], "docs/phase2_adversarial_dataset/manifest.json")

    map47 = {c["case_id"]: c for c in m47["cases"]}
    map61 = {c["case_id"]: c for c in m61["cases"]}

    fmap47 = git_archive_sha256_map(kt_repo, DEFAULT_SHAS["base_rc"], ["docs/phase2_adversarial_dataset/cases"])
    fmap61 = git_archive_sha256_map(adv_repo, DEFAULT_SHAS["dataset_61"], ["docs/phase2_adversarial_dataset/cases"])

    union_ids = sorted(set(map47) | set(map61))
    shared_ids = sorted(set(map47) & set(map61))
    only_47 = sorted(set(map47) - set(map61))
    only_61 = sorted(set(map61) - set(map47))

    adv08d_obs = observe_adv08d(kt_repo, adv_repo)

    lines: List[str] = []
    lines.append("# 敵対的データセット 47件版 vs 61件版 差分台帳（和集合 63 ケース）")
    lines.append("")
    lines.append("## 1. サマリー（期待値の統一・上書き・削除は未実施 / GMN-00 裁定 C-01 待ち）")
    lines.append("")
    lines.append(f"- **47件版（`dataset_47_bundled`）**: 基準 RC `{DEFAULT_SHAS['base_rc']}` 同梱 `docs/phase2_adversarial_dataset/manifest.json`（{len(map47)} 件）")
    lines.append(f"- **61件版（`dataset_61_external`）**: 外部固定 `{DEFAULT_SHAS['dataset_61']}` `docs/phase2_adversarial_dataset/manifest.json`（{len(map61)} 件）")
    lines.append(f"- **和集合総数**: **{len(union_ids)}** ケース（共通 {len(shared_ids)} / 47件版のみ {len(only_47)} / 61件版のみ {len(only_61)}）")
    lines.append("")
    lines.append("### 主な差異（GMN-00 裁定 `C-01` 対象）")
    lines.append("")
    lines.append("1. **`ADV-08D`（期待値および予算オーバーライドの不一致）**:")
    c47_08d = map47["ADV-08D"]
    c61_08d = map61["ADV-08D"]
    lines.append(f"   - 47件版: `expected = {c47_08d['expected_status']}/{c47_08d['expected_failure_kind']}`, `budget_override = {json.dumps(c47_08d.get('budget_override'))}`")
    lines.append(f"   - 61件版: `expected = {c61_08d['expected_status']}/{c61_08d['expected_failure_kind']}`, `budget_override = {json.dumps(c61_08d.get('budget_override'))}`")
    lines.append(f"   - 基準 RC `{DEFAULT_SHAS['base_rc'][:12]}` 実測 (`simulate_sat_bound_overflow=true`): `{adv08d_obs['47_bundled_sim_ovf'][0]}/{adv08d_obs['47_bundled_sim_ovf'][1]}`")
    lines.append(f"   - 基準 RC `{DEFAULT_SHAS['base_rc'][:12]}` 実測 (`simulate_sat_bound_overflow=false`, manifest 生値): 47側 JSON `{adv08d_obs['47_bundled_raw'][0]}/{adv08d_obs['47_bundled_raw'][1]}` / 61側 JSON `{adv08d_obs['61_external_raw'][0]}/{adv08d_obs['61_external_raw'][1]}`")
    lines.append("   - **注意**: 61件版に存在する 16 件の非共通ケース＋`ADV-08D` の期待値は `PHASE2_RC_FINAL_RECONCILIATION.md` `REC-02` および `C-01` として GMN-00 裁定待ちであり、本ファイルで期待値を変更していない。")
    lines.append(f"2. **`ADV-11F`（ケース意味の更新）**:")
    lines.append(f"   - 47件版: `{map47['ADV-11F']['file']}` -> `{map47['ADV-11F']['expected_status']}/{map47['ADV-11F']['expected_failure_kind']}`")
    lines.append(f"   - 61件版: `{map61['ADV-11F']['file']}` -> `{map61['ADV-11F']['expected_status']}/{map61['ADV-11F']['expected_failure_kind']}`")
    lines.append(f"3. **47件版のみ**: `{', '.join(only_47)}`")
    lines.append(f"4. **61件版のみ**: `{', '.join(only_61)}`")
    lines.append("")
    lines.append("## 2. 全 63 ケース和集合差分表")
    lines.append("")
    lines.append("| Case ID | 区分 | 47件版 Expected | 61件版 Expected | 47件版 File | 61件版 File | JSON SHA-256 一致 |")
    lines.append("|---|---|---|---|---|---|---|")
    for cid in union_ids:
        e47 = map47.get(cid)
        e61 = map61.get(cid)
        if e47 and e61:
            exp47 = f"`{e47['expected_status']}/{e47['expected_failure_kind']}`"
            exp61 = f"`{e61['expected_status']}/{e61['expected_failure_kind']}`"
            p47 = f"docs/phase2_adversarial_dataset/{e47['file']}"
            p61 = f"docs/phase2_adversarial_dataset/{e61['file']}"
            h47 = fmap47.get(p47, (0, ""))[1]
            h61 = fmap61.get(p61, (0, ""))[1]
            same_json = "MATCH" if (h47 and h47 == h61) else "DIFF"
            same_exp = (e47["expected_status"] == e61["expected_status"] and e47["expected_failure_kind"] == e61["expected_failure_kind"])
            kind = "SHARED" if (same_json == "MATCH" and same_exp and e47["file"] == e61["file"]) else "SHARED_DIFF"
            lines.append(f"| `{cid}` | {kind} | {exp47} | {exp61} | `{e47['file']}` | `{e61['file']}` | {same_json} |")
        elif e47:
            exp47 = f"`{e47['expected_status']}/{e47['expected_failure_kind']}`"
            lines.append(f"| `{cid}` | ONLY_47 | {exp47} | — | `{e47['file']}` | — | N/A |")
        else:
            assert e61 is not None
            exp61 = f"`{e61['expected_status']}/{e61['expected_failure_kind']}`"
            lines.append(f"| `{cid}` | ONLY_61 | — | {exp61} | — | `{e61['file']}` | N/A |")
    lines.append("")
    return "\n".join(lines)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--kt-repo", type=Path, required=True)
    ap.add_argument("--oracle-repo", type=Path, required=True)
    ap.add_argument("--adv-repo", type=Path, required=True)
    ap.add_argument("--stress-repo", type=Path, default=None)
    ap.add_argument("--audit-repo", type=Path, default=None)
    ap.add_argument("--out-lock", type=Path, required=True)
    ap.add_argument("--out-diff", type=Path, required=True)
    args = ap.parse_args()

    stress_repo = args.stress_repo or args.kt_repo
    audit_repo = args.audit_repo or args.kt_repo

    lock = build_lock(args.kt_repo, args.oracle_repo, args.adv_repo, stress_repo, audit_repo)
    args.out_lock.parent.mkdir(parents=True, exist_ok=True)
    args.out_lock.write_text(json.dumps(lock, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    diff_md = build_diff_ledger(args.kt_repo, args.adv_repo)
    args.out_diff.parent.mkdir(parents=True, exist_ok=True)
    args.out_diff.write_text(diff_md, encoding="utf-8")
    print(f"Wrote lock: {args.out_lock}")
    print(f"Wrote diff: {args.out_diff}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
