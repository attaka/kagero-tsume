#!/usr/bin/env python3
"""
tsume-lab Common Conformance Adapter Prototype (tsume-conformance-v1)
Validates the 35 RT/KT common_semantics cases across three strictly separated layers:
  1. REF-PASS      : GMN-04 Reference Verifier (dataset self-consistency ONLY, never IUT PASS)
  2. ORACLE-AGREE  : GMN-02 Independent Oracle (independent_shogi.py position/move legality + oracle.cert.v1 schema probe)
  3. IUT-PASS      : Engine-under-test CLI adapters (Kagero --verify-cert, RT rust-tsume strict verifier)
                     Unconnected / unsupported CLI is strictly tallied as INCOMPARABLE, never PASS.
"""

from __future__ import annotations

import argparse
import importlib.util
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Dict, List, Optional

REPO_ROOT = Path(__file__).resolve().parents[2]
MANIFEST_PATH = REPO_ROOT / "docs" / "phase2_adversarial_dataset" / "manifest.json"
ORACLE_DIR = Path("/Users/ataka/kagero-tsume-oracle/oracle/verifier")
RT_DIR = Path("/Users/ataka/rust-tsume/rust-tsume")


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, str(path))
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Cannot load module {name} from {path}")
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


def probe_cli_verifier(cmd_template: Optional[str]) -> bool:
    if not cmd_template:
        return False
    exe = cmd_template.split()[0]
    return os.path.isfile(exe) and os.access(exe, os.X_OK) or shutil.which(exe) is not None


def run_cli_adapter(cmd_template: str, cert_path: Path, engine_name: str, engine_commit: str, case_id: str) -> Dict[str, Any]:
    cmd = cmd_template.format(cert_path=str(cert_path))
    t0 = time.monotonic()
    proc = subprocess.run(cmd, shell=True, capture_output=True, text=True, timeout=30)
    elapsed_ms = round((time.monotonic() - t0) * 1000.0, 2)
    verdict_map = {0: "VALID", 1: "INVALID", 2: "UNKNOWN"}
    verdict = verdict_map.get(proc.returncode, "UNKNOWN")
    return {
        "case_id": case_id,
        "engine": engine_name,
        "engine_commit": engine_commit,
        "verification_role": "IUT",
        "input_mode": "native_direct",
        "exit_code": proc.returncode,
        "verdict": verdict,
        "elapsed_ms": elapsed_ms,
    }


def main() -> int:
    ap = argparse.ArgumentParser(description="tsume-conformance-v1 35-case adapter prototype")
    ap.add_argument("--kagero-cmd", default="", help="Kagero CLI verifier command template containing {cert_path}")
    ap.add_argument("--rt-cmd", default="", help="RT CLI verifier command template containing {cert_path}")
    ap.add_argument("--jsonl-out", default="", help="Optional path to write JSONL per-case adapter records")
    args = ap.parse_args()

    with open(MANIFEST_PATH, "r", encoding="utf-8") as f:
        manifest = json.load(f)

    common_cases = [c for c in manifest["cases"] if c.get("portability_class") == "common_semantics"]
    print(f"Loaded tsume-conformance-v1 common_semantics cases: {len(common_cases)}")

    # Layer 1: GMN-04 Reference Verifier (REF-PASS only)
    harness_mod = load_module("adversarial_harness", REPO_ROOT / "tests" / "adversarial" / "adversarial_harness.py")
    ref_pass = 0
    ref_fail = 0
    ref_records: List[Dict[str, Any]] = []

    for c in common_cases:
        cert_path = MANIFEST_PATH.parent / c["file"]
        t0 = time.monotonic()
        try:
            with open(cert_path, "r", encoding="utf-8") as cf:
                cert_obj = json.load(cf)
            res = harness_mod.verify_cert(cert_obj, budget=c.get("budget_override"))
            got_status = res[0]
            got_fkind = res[1]
        except json.JSONDecodeError:
            got_status = "INVALID"
            got_fkind = "MALFORMED_HEADER_OR_SFEN"
        elapsed_ms = round((time.monotonic() - t0) * 1000.0, 2)
        matched = (got_status == c["expected_status"])
        if matched:
            ref_pass += 1
        else:
            ref_fail += 1
        ref_records.append({
            "case_id": c["case_id"],
            "engine": "gmn04-reference",
            "verification_role": "REFERENCE",
            "input_mode": "legacy_compat_header_only",
            "verdict": got_status,
            "failure_kind": got_fkind,
            "expected_status": c["expected_status"],
            "matched": matched,
            "elapsed_ms": elapsed_ms,
        })

    # Layer 2: GMN-02 Independent Oracle Applicability Probe (ORACLE-AGREE)
    oracle_available = (ORACLE_DIR / "independent_shogi.py").is_file()
    oracle_sfen_agree = 0
    oracle_sfen_contradiction = 0
    oracle_incomparable = 0
    oracle_records: List[Dict[str, Any]] = []

    if oracle_available:
        ishogi = load_module("independent_shogi", ORACLE_DIR / "independent_shogi.py")
        for c in common_cases:
            sfen = c.get("oracle_sfen")
            well_formed = c.get("invariants", {}).get("initial_position_well_formed", True)
            conservation_ok = c.get("invariants", {}).get("piece_conservation_ok", True)
            if not sfen:
                oracle_incomparable += 1
                oracle_records.append({
                    "case_id": c["case_id"],
                    "engine": "gmn02-oracle",
                    "verification_role": "ORACLE",
                    "probe": "sfen_position_legality",
                    "outcome": "incomparable_no_sfen",
                })
                continue
            try:
                pos = ishogi.parse_sfen_strict(sfen, white_hand_policy="remaining")
                oracle_parsed_ok = pos is not None
            except Exception:
                oracle_parsed_ok = False

            # Compare parseability when SFEN itself is supposed to be well-formed & piece-conserved
            if well_formed and conservation_ok:
                if oracle_parsed_ok:
                    oracle_sfen_agree += 1
                    outcome = "definite_agreement"
                else:
                    oracle_sfen_contradiction += 1
                    outcome = "definite_contradiction"
            else:
                # Malformed SFEN / conservation violation: schema/cert-level check requires oracle.cert.v1 adapter
                oracle_incomparable += 1
                outcome = "incomparable_requires_cert_schema_adapter"

            oracle_records.append({
                "case_id": c["case_id"],
                "engine": "gmn02-oracle",
                "verification_role": "ORACLE",
                "probe": "sfen_position_legality",
                "oracle_parsed_ok": oracle_parsed_ok,
                "outcome": outcome,
            })
    else:
        oracle_incomparable = len(common_cases)

    # Layer 3: IUT Adapters (Kagero & RT)
    kagero_ready = probe_cli_verifier(args.kagero_cmd)
    rt_ready = probe_cli_verifier(args.rt_cmd)
    rt_lib_present = (RT_DIR / "Cargo.toml").is_file()

    print("\n=== tsume-conformance-v1 Summary (Strictly Separated 3 Layers) ===")
    print(f"[Layer 1 / REF-PASS     ] PASS={ref_pass}/{len(common_cases)} FAIL={ref_fail} (reference only; NOT IUT PASS)")
    print(f"[Layer 2 / ORACLE-AGREE ] available={oracle_available} sfen_definite_agreement={oracle_sfen_agree} "
          f"definite_contradiction={oracle_sfen_contradiction} incomparable={oracle_incomparable} "
          f"(note: GMN-02 cert_checker.py expects oracle.cert.v1; kagero.cert.v1->oracle.cert.v1 bridge needed for full DAG oracle check)")
    print(f"[Layer 3 / IUT-PASS     ] kagero_cli={'READY' if kagero_ready else 'NOT_CONNECTED (Stage 2B/2F pending)'} | "
          f"rt_cli={'READY' if rt_ready else 'NOT_CONNECTED (RT c3ead9d exposes Rust lib verify_proof_dag_strict; CLI wrapper pending Gate B)'} "
          f"(rt_repo_present={rt_lib_present})")
    print("[Governance             ] Unconnected/incomparable IUT cases counted as INCOMPARABLE=35, IUT-PASS=0 (zero fabricated PASS).")

    if args.jsonl_out:
        out_path = Path(args.jsonl_out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        with open(out_path, "w", encoding="utf-8") as f:
            for rec in ref_records + oracle_records:
                f.write(json.dumps(rec, ensure_ascii=False) + "\n")
        print(f"Wrote JSONL records to {out_path}")

    return 0 if (ref_fail == 0 and oracle_sfen_contradiction == 0) else 1


if __name__ == "__main__":
    raise SystemExit(main())
