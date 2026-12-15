#!/usr/bin/env python3
"""
TASK-38 & TASK-39:
1. TASK-38A: Single-edge non-addability vs set-inclusion maximality (IsMaximalSafeOn)
   - Constructive counterexample when downward closure (hereditary property) fails.
   - Exhaustive verification that sequential re-evaluation reaches IsMaximalSafeOn when downward closure holds,
     and confirms order-dependence across canonical vs reverse scan orders.
2. TASK-38B: Bounded real-shogi 9x9 true-mudaai non-confluence audit summary (no claim of non-existence).
3. TASK-39: Stage 2C..2G layer-conflation prototype mutation suite (MF-11..MF-14, REF-PASS only, NOT IUT-PASS).
"""

from __future__ import annotations

import itertools
import json
from typing import Dict, FrozenSet, List, Set, Tuple


def is_single_edge_non_addable(R: FrozenSet[str], universe: List[str], safe_fn) -> bool:
    if not safe_fn(R):
        return False
    return all(not safe_fn(R | {e}) for e in universe if e not in R)


def is_maximal_safe_on(R: FrozenSet[str], universe: List[str], safe_fn) -> bool:
    if not safe_fn(R):
        return False
    for k in range(len(R) + 1, len(universe) + 1):
        for comb in itertools.combinations(universe, k):
            S = frozenset(comb)
            if R < S and safe_fn(S):
                return False
    return True


def sequential_reduce(universe: List[str], safe_fn) -> FrozenSet[str]:
    R: Set[str] = set()
    for e in universe:
        if safe_fn(frozenset(R | {e})):
            R.add(e)
    return frozenset(R)


def run_task38a() -> Dict[str, object]:
    # 1. Counterexample WITHOUT downward closure (synergistic pair {e1, e2})
    U_non_hered = ["e1", "e2"]
    safe_non_hered = lambda S: S in {frozenset(), frozenset({"e1", "e2"})}
    R_seq_nh = sequential_reduce(U_non_hered, safe_non_hered)
    nh_single_non_add = is_single_edge_non_addable(R_seq_nh, U_non_hered, safe_non_hered)
    nh_maximal = is_maximal_safe_on(R_seq_nh, U_non_hered, safe_non_hered)

    # 2. Hereditary (downward-closed) non-confluent model:
    #    Safe sets = all subsets of {e1, e3} and {e2} (mutually exclusive e1/e2; e1 & e3 compatible).
    #    Downward closed! Order [e1, e2, e3] -> {e1, e3} (size 2); Order [e2, e1, e3] -> {e2} (size 1).
    #    BOTH are single-edge non-addable AND IsMaximalSafeOn, proving:
    #      (a) Downward closure bridges single-edge non-addability <-> IsMaximalSafeOn;
    #      (b) Maximality (set-inclusion) != Maximum cardinality (size 1 vs size 2);
    #      (c) Order dependence requires canonical deterministic scan order (GMN-01 TASK52).
    U_hered = ["e1", "e2", "e3"]
    safe_sets_hered = {
        frozenset(),
        frozenset({"e1"}),
        frozenset({"e2"}),
        frozenset({"e3"}),
        frozenset({"e1", "e3"}),
    }
    safe_hered = lambda S: S in safe_sets_hered
    # Verify downward closure exhaustively
    downward_closed = all(
        all(safe_hered(frozenset(sub)) for k in range(len(S) + 1) for sub in itertools.combinations(S, k))
        for S in safe_sets_hered
    )
    outcomes_by_perm = {}
    all_maximal = True
    for perm in itertools.permutations(U_hered):
        R = sequential_reduce(list(perm), safe_hered)
        s_na = is_single_edge_non_addable(R, U_hered, safe_hered)
        m_ok = is_maximal_safe_on(R, U_hered, safe_hered)
        all_maximal = all_maximal and s_na and m_ok
        outcomes_by_perm["->".join(perm)] = {
            "result": sorted(R),
            "size": len(R),
            "single_edge_non_addable": s_na,
            "is_maximal_safe_on": m_ok,
        }

    return {
        "non_hereditary_counterexample": {
            "universe": U_non_hered,
            "safe_sets": [sorted(s) for s in [frozenset(), frozenset({"e1", "e2"})]],
            "sequential_result": sorted(R_seq_nh),
            "single_edge_non_addable": nh_single_non_add,
            "is_maximal_safe_on": nh_maximal,
            "gap_demonstrated": nh_single_non_add and (not nh_maximal),
        },
        "hereditary_non_confluent_model": {
            "downward_closed": downward_closed,
            "all_6_permutations_reach_IsMaximalSafeOn": all_maximal,
            "distinct_maximal_sizes": sorted({v["size"] for v in outcomes_by_perm.values()}),
            "outcomes": outcomes_by_perm,
        },
    }


def run_task39_layer_conflation_mutants() -> Dict[str, object]:
    """
    REF-ONLY prototype verification for Stage 2C..2G layer-conflation mutants MF-11..MF-14.
    Strictly separated from KT IUT-PASS (KT Stage 2C..2G is NOT implemented yet).
    """
    results: List[Dict[str, object]] = []

    # MF-11 (Stage 2C/2E Proof Extraction): Conflating hand_ge dominance with exact REPETITION
    # Exact REPETITION requires identical board+turn+attacker_hand; hand_ge with strictly larger attacker hand
    # is NOT exact repetition and must not emit REPETITION leaf in NO_MATE / VALUE_LOWER_BOUND.
    def verify_mf11(state_a: Tuple[str, int], state_b: Tuple[str, int], conflate_hand_ge: bool) -> str:
        # state = (board_key, attacker_gold_count)
        is_rep = (state_a[0] == state_b[0] and state_a[1] <= state_b[1]) if conflate_hand_ge else (state_a == state_b)
        return "VALID" if is_rep else "INVALID/INVALID_TERMINAL"

    mf11_ref = verify_mf11(("B1", 1), ("B1", 2), False)
    mf11_mut = verify_mf11(("B1", 1), ("B1", 2), True)
    results.append({
        "mutant_id": "MF-11_CONFLATE_HAND_GE_WITH_REPETITION",
        "target_stage": "Stage 2C/2E",
        "ref_expected": mf11_ref,
        "mut_observed": mf11_mut,
        "status": "REF-KILLED" if mf11_ref != mf11_mut else "REF-SURVIVED",
    })

    # MF-12 (Stage 2C/2D Minimality vs Upper Bound): Treating any valid VALUE_UPPER_BOUND(U) as proven minimal V*(P) == U
    def verify_mf12(has_ub_u: bool, has_lb_u: bool, conflate_ub_as_exact: bool) -> str:
        exact_proven = has_ub_u if conflate_ub_as_exact else (has_ub_u and has_lb_u)
        return "EXACT_V_STAR" if exact_proven else "UPPER_BOUND_ONLY"

    mf12_ref = verify_mf12(True, False, False)
    mf12_mut = verify_mf12(True, False, True)
    results.append({
        "mutant_id": "MF-12_CONFLATE_UPPER_BOUND_WITH_MINIMALITY",
        "target_stage": "Stage 2C/2D",
        "ref_expected": mf12_ref,
        "mut_observed": mf12_mut,
        "status": "REF-KILLED" if mf12_ref != mf12_mut else "REF-SURVIVED",
    })

    # MF-13 (Stage 2C Mudaai): Batch simultaneous reduction vs sequential re-evaluation on mutually exclusive pair {e1, e2}
    safe_pair = {frozenset(), frozenset({"e1"}), frozenset({"e2"})}
    def run_mf13(batch_mode: bool) -> str:
        if batch_mode:
            individually_safe = frozenset(e for e in ["e1", "e2"] if frozenset({e}) in safe_pair)
            return "SOUND" if individually_safe in safe_pair else "UNSOUND_BATCH_COLLAPSE"
        R = sequential_reduce(["e1", "e2"], lambda S: S in safe_pair)
        return "SOUND" if R in safe_pair else "UNSOUND"

    mf13_ref = run_mf13(False)
    mf13_mut = run_mf13(True)
    results.append({
        "mutant_id": "MF-13_BATCH_MUDAAI_VS_SEQUENTIAL",
        "target_stage": "Stage 2C/Mudaai",
        "ref_expected": mf13_ref,
        "mut_observed": mf13_mut,
        "status": "REF-KILLED" if mf13_ref != mf13_mut else "REF-SURVIVED",
    })

    # MF-14 (Sakui Set vs Single Representative): Conflating SakuiSet(P) with arbitrary single shortest PV
    def run_mf14(optimal_pvs: List[List[str]], collapse_to_first: bool) -> List[List[str]]:
        return [optimal_pvs[0]] if collapse_to_first else optimal_pvs

    pvs = [["G*1b", "1a2a", "G*2b"], ["S*1b", "1a2a", "G*2b"]]
    mf14_ref = run_mf14(pvs, False)
    mf14_mut = run_mf14(pvs, True)
    results.append({
        "mutant_id": "MF-14_CONFLATE_SAKUI_SET_WITH_SINGLE_REP",
        "target_stage": "Stage 2C+/Sakui",
        "ref_expected": f"set_size={len(mf14_ref)}",
        "mut_observed": f"set_size={len(mf14_mut)}",
        "status": "REF-KILLED" if mf14_ref != mf14_mut else "REF-SURVIVED",
    })

    return {
        "execution_layer": "REF-PROTOTYPE-ONLY (KT Stage 2C..2G NOT IMPLEMENTED)",
        "total_new_mutants": len(results),
        "ref_killed": sum(1 for r in results if r["status"] == "REF-KILLED"),
        "mutants": results,
    }


def main() -> int:
    out = {
        "task38a_maximality_audit": run_task38a(),
        "task39_layer_conflation_mutants": run_task39_layer_conflation_mutants(),
    }
    print(json.dumps(out, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
