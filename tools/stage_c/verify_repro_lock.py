#!/usr/bin/env python3
"""
Verify STAGE_C_REPRODUCIBILITY_LOCK.json against `git archive` extractions of pinned commits.
- Zero hardcoded host paths.
- Fails explicitly with non-zero exit if any repo, commit, file, size, or SHA-256 is missing/mismatched.
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import subprocess
import tarfile
from pathlib import Path
from typing import Dict, Tuple


def archive_hashes(repo: Path, commit: str) -> Dict[str, Tuple[int, str]]:
    tar_bytes = subprocess.check_output(["git", "-C", str(repo), "archive", commit])
    out: Dict[str, Tuple[int, str]] = {}
    with tarfile.open(fileobj=io.BytesIO(tar_bytes), mode="r:*") as tf:
        for member in tf.getmembers():
            if not member.isfile():
                continue
            f = tf.extractfile(member)
            assert f is not None
            data = f.read()
            out[member.name.lstrip("./")] = (len(data), hashlib.sha256(data).hexdigest())
    return out


EXPECTED_COMPONENTS_MANIFEST_SHA256 = "f00b861c601ea8441ab46914be27df221937726620831983a23438d94979c3ea"
EXPECTED_COMPONENT_COUNTS = {
    "base_rc": 73,
    "rulings": 2,
    "oracle": 13,
    "dataset_61": 78,
    "stress": 1,
    "stage_c_audit": 6,
}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--lock", type=Path, required=True)
    ap.add_argument("--kt-repo", type=Path, required=True)
    ap.add_argument("--oracle-repo", type=Path, required=True)
    ap.add_argument("--adv-repo", type=Path, default=None, help="Defaults to --kt-repo if omitted")
    ap.add_argument("--stress-repo", type=Path, default=None, help="Defaults to --kt-repo if omitted")
    ap.add_argument("--audit-repo", type=Path, default=None, help="Defaults to --kt-repo if omitted")
    args = ap.parse_args()

    if not args.lock.is_file():
        print(f"ERROR: lock file missing: {args.lock}")
        return 2

    lock = json.loads(args.lock.read_text(encoding="utf-8"))
    if lock.get("schema_version") != "kagero.stage_c_repro_lock.v1":
        print(f"ERROR: unexpected lock schema_version: {lock.get('schema_version')}")
        return 2

    components = lock.get("components")
    if not isinstance(components, dict) or set(components.keys()) != set(EXPECTED_COMPONENT_COUNTS.keys()):
        print("ERROR: incomplete or unexpected component manifest")
        return 2
    for comp_name, exp_cnt in EXPECTED_COMPONENT_COUNTS.items():
        comp_obj = components.get(comp_name)
        if not isinstance(comp_obj, dict) or not isinstance(comp_obj.get("files"), list) or len(comp_obj["files"]) != exp_cnt:
            print(f"ERROR: incomplete or unexpected component manifest ({comp_name})")
            return 2
    manifest_bytes = json.dumps(components, sort_keys=True, separators=(",", ":")).encode("utf-8")
    if hashlib.sha256(manifest_bytes).hexdigest() != EXPECTED_COMPONENTS_MANIFEST_SHA256:
        print("ERROR: incomplete or unexpected component manifest")
        return 2

    repos = {
        "base_rc": args.kt_repo,
        "rulings": args.kt_repo,
        "oracle": args.oracle_repo,
        "dataset_61": args.adv_repo or args.kt_repo,
        "stress": args.stress_repo or args.kt_repo,
        "stage_c_audit": args.audit_repo or args.kt_repo,
    }

    total_checked = 0
    mismatches = 0
    for comp, cdata in lock["components"].items():
        repo = repos[comp]
        commit = cdata["commit"]
        if not repo.exists():
            print(f"ERROR: repo path missing for {comp}: {repo}")
            return 2
        try:
            resolved = subprocess.check_output(
                ["git", "-C", str(repo), "rev-parse", f"{commit}^{{commit}}"], text=True, stderr=subprocess.PIPE
            ).strip()
        except subprocess.CalledProcessError as e:
            print(f"ERROR: commit {commit} not found in repo {repo} for {comp}: {e.stderr.strip()}")
            return 2
        if resolved != commit:
            print(f"ERROR: resolved commit mismatch for {comp}: {resolved} != {commit}")
            return 2

        amap = archive_hashes(repo, commit)
        comp_files = cdata["files"]
        for entry in comp_files:
            relp = entry["path"]
            total_checked += 1
            if relp not in amap:
                print(f"MISSING: [{comp}@{commit[:12]}] {relp}")
                mismatches += 1
                continue
            got_sz, got_sha = amap[relp]
            if got_sz != entry["size_bytes"] or got_sha != entry["sha256"]:
                print(
                    f"MISMATCH: [{comp}@{commit[:12]}] {relp} "
                    f"(got {got_sz}/{got_sha[:12]} expected {entry['size_bytes']}/{entry['sha256'][:12]})"
                )
                mismatches += 1
        print(f"[LOCK_OK] {comp:15} commit={commit} files_verified={len(comp_files)}")

    print(f"verify_repro_lock: total_files={total_checked} mismatches={mismatches}")
    return 0 if mismatches == 0 and total_checked > 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
