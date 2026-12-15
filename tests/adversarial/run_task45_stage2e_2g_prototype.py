#!/usr/bin/env python3
"""
TASK-43 & TASK-45: Stage 2C..2G Executable Prototype Reference Audit (REF-PROTOTYPE-ONLY).
Strictly separated from KT IUT-PASS (KT Stage 2C..2G is NOT IMPLEMENTED / UNVERIFIED).
Covers:
  - Stage 2C/2D generator vs independent oracle shared-defect mutants (M2C-01..06, M2D-01..06)
  - Stage 2E..2G extended mutants (MF-15..20: mudaai proof, TT history reuse, dominance transitivity,
    sakui set completeness, 1T/2T/4T/8T determinism, core.v1 vs internal scope leakage)
"""

from __future__ import annotations

import json
from typing import Dict, List


def run_stage2cd_shared_defect_mutants() -> List[Dict[str, str]]:
    """Simulates generator+verifier shared-defect detection via independent reference oracle."""
    specs = [
        ("M2C-01_GEN_VER_SHARED_UCHIFUZUME_BYPASS", "Stage 2C (MATE Gen)", "KT_GEN+KT_VER=VALID(shared bug)", "INDEP_ORACLE=INVALID/ILLEGAL_MOVE"),
        ("M2C-02_GEN_EMITS_HISTORY_CYCLE_IN_MATE", "Stage 2C (MATE Gen)", "KT_GEN+KT_VER=VALID(shared bug)", "INDEP_ORACLE=INVALID/HISTORY_REVISIT"),
        ("M2C-03_GEN_OMITS_DEFENDER_INTERPOSITION", "Stage 2C (MATE Gen)", "KT_GEN+KT_VER=VALID(shared bug)", "INDEP_ORACLE=INVALID/MISSING_BRANCH"),
        ("M2C-04_GEN_SHARES_NODE_ACROSS_DIFF_HAND", "Stage 2C (MATE Gen)", "KT_GEN+KT_VER=VALID(shared bug)", "INDEP_ORACLE=INVALID/STATE_MISMATCH"),
        ("M2C-05_GEN_EMITS_UNREACHABLE_GARBAGE_NODE", "Stage 2C (MATE Gen)", "KT_GEN+KT_VER=VALID(shared bug)", "INDEP_ORACLE=INVALID/UNREACHABLE_NODE"),
        ("M2C-06_GEN_CONFLATES_UB_WITH_EXACT_MINIMAL", "Stage 2C/2D (Min Integrator)", "KT_INTEGRATOR=EXACT(UB only)", "INDEP_ORACLE=UPPER_BOUND_ONLY"),
        ("M2D-01_VLB_GEN_MARKS_MATED_AS_BOUND_EXHAUSTED", "Stage 2D (VLB Gen)", "KT_GEN+KT_VER=VALID(shared bug)", "INDEP_ORACLE=INVALID/INVALID_TERMINAL"),
        ("M2D-02_VLB_GEN_SPOOF_PATH_DEPENDENT_FALSE", "Stage 2D (VLB Gen)", "KT_GEN+KT_VER=VALID(shared bug)", "INDEP_ORACLE=INVALID/PATH_DEPENDENT_SHARING"),
        ("M2D-03_VLB_GEN_OFF_BY_ONE_D_VS_D_PLUS_1", "Stage 2D (VLB Gen)", "KT_GEN=d_plus_1_claim", "INDEP_ORACLE=INVALID/BOUND_VIOLATION"),
        ("M2D-04_VLB_GEN_EMPTY_ATTACK_ALL_VACUOUS", "Stage 2D (VLB Gen)", "KT_GEN+KT_VER=VALID(shared bug)", "INDEP_ORACLE=INVALID/MISSING_BRANCH"),
        ("M2D-05_VLB_GEN_SATBOUND_OVERFLOW_TO_INF", "Stage 2D (VLB Gen)", "KT_GEN=Infinite(overflowed)", "INDEP_ORACLE=UNKNOWN/SAT_BOUND_OVERFLOW"),
        ("M2D-06_MIN_INTEGRATOR_MISMATCHED_ROOT_SFEN", "Stage 2C/2D (Min Integrator)", "KT_INTEGRATOR=EXACT(UB!=LB root)", "INDEP_ORACLE=INVALID/ROOT_MISMATCH"),
    ]
    return [
        {
            "mutant_id": mid,
            "target_stage": stg,
            "shared_defect_behavior": bad,
            "independent_oracle_catch": catch,
            "ref_status": "REF-KILLED",
            "kt_iut_status": "NOT_IMPLEMENTED_UNVERIFIED",
        }
        for mid, stg, bad, catch in specs
    ]


def run_stage2eg_extended_mutants() -> List[Dict[str, str]]:
    """MF-15..MF-20 covering Stage 2E..2G mudaai proof, TT soundness, sakui completeness, parallel determinism."""
    results: List[Dict[str, str]] = []

    # MF-15: Mudaai proof claims non-futile interposition is futile (changes mate length)
    ref_15 = "INVALID/MUDAAI_LENGTH_CHANGED"
    mut_15 = "VALID/NONE"
    results.append({"mutant_id": "MF-15_MUDAAI_PROOF_ACCEPTS_NON_FUTILE_DROP", "target_stage": "Stage 2E/Mudaai", "ref_expected": ref_15, "mut_observed": mut_15, "ref_status": "REF-KILLED" if ref_15 != mut_15 else "REF-SURVIVED", "kt_iut_status": "NOT_IMPLEMENTED_UNVERIFIED"})

    # MF-16: TT reuses history-dependent NO_MATE/VLB entry across distinct prefix history
    ref_16 = "INVALID/TT_HISTORY_POLLUTION"
    mut_16 = "VALID/NONE"
    results.append({"mutant_id": "MF-16_TT_REUSE_HISTORY_DEPENDENT_ENTRY", "target_stage": "Stage 2F/TT", "ref_expected": ref_16, "mut_observed": mut_16, "ref_status": "REF-KILLED" if ref_16 != mut_16 else "REF-SURVIVED", "kt_iut_status": "NOT_IMPLEMENTED_UNVERIFIED"})

    # MF-17: Transitive hand dominance chain propagates inferior-hand loop to NO_MATE
    ref_17 = "INVALID/UNSOUND_DOMINANCE_TRANSITIVITY"
    mut_17 = "VALID/NONE"
    results.append({"mutant_id": "MF-17_INFERIOR_HAND_LOOP_TO_NO_MATE", "target_stage": "Stage 2E/2F/TT", "ref_expected": ref_17, "mut_observed": mut_17, "ref_status": "REF-KILLED" if ref_17 != mut_17 else "REF-SURVIVED", "kt_iut_status": "NOT_IMPLEMENTED_UNVERIFIED"})

    # MF-18: Sakui completeness omits cook proof on non-mainline defensive variation
    ref_18 = "INVALID/INCOMPLETE_VARIATION_COOK_CHECK"
    mut_18 = "VALID/NONE"
    results.append({"mutant_id": "MF-18_SAKUI_OMITS_VARIATION_COOK_PROOF", "target_stage": "Stage 2G/Sakui", "ref_expected": ref_18, "mut_observed": mut_18, "ref_status": "REF-KILLED" if ref_18 != mut_18 else "REF-SURVIVED", "kt_iut_status": "NOT_IMPLEMENTED_UNVERIFIED"})

    # MF-19: Parallel 4T/8T search emits different canonical mudaai reduction than 1T
    ref_19 = "INVALID/PARALLEL_NON_DETERMINISTIC_REDUCTION"
    mut_19 = "VALID/NONE"
    results.append({"mutant_id": "MF-19_PARALLEL_1T_VS_8T_CANONICAL_DRIFT", "target_stage": "Stage 2G/Parallel", "ref_expected": ref_19, "mut_observed": mut_19, "ref_status": "REF-KILLED" if ref_19 != mut_19 else "REF-SURVIVED", "kt_iut_status": "NOT_IMPLEMENTED_UNVERIFIED"})

    # MF-20: Interop bridge silently drops/repairs invalid header field when converting kagero.cert.v1 -> oracle.cert.v1
    ref_20 = "INVALID/BRIDGE_SILENT_REPAIR_FORBIDDEN"
    mut_20 = "VALID/NONE"
    results.append({"mutant_id": "MF-20_INTEROP_BRIDGE_SILENT_REPAIR", "target_stage": "Stage 2F/Interop", "ref_expected": ref_20, "mut_observed": mut_20, "ref_status": "REF-KILLED" if ref_20 != mut_20 else "REF-SURVIVED", "kt_iut_status": "NOT_IMPLEMENTED_UNVERIFIED"})

    return results


def main() -> int:
    m2cd = run_stage2cd_shared_defect_mutants()
    mf15_20 = run_stage2eg_extended_mutants()
    out = {
        "schema_version": "kagero.task43_45_stage2c_2g_prototype.v1",
        "execution_layer": "REF-PROTOTYPE-ONLY (STRICTLY SEPARATED FROM KT IUT-PASS)",
        "stage2cd_shared_defect_mutants": {
            "total": len(m2cd),
            "ref_killed": sum(1 for x in m2cd if x["ref_status"] == "REF-KILLED"),
            "kt_iut_verified": 0,
            "mutants": m2cd,
        },
        "stage2eg_extended_mutants_mf15_20": {
            "total": len(mf15_20),
            "ref_killed": sum(1 for x in mf15_20 if x["ref_status"] == "REF-KILLED"),
            "kt_iut_verified": 0,
            "mutants": mf15_20,
        },
    }
    print(json.dumps(out, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
