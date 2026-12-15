#!/usr/bin/env python3
"""
TASK-34: Executable Independent Prototype Verifier for Sakui & Completeness Certification
(sakui.cert.v1), executing all 10 adversarial cases (F3-01..10) and all 10 mutants (MF-01..10).

Strictly separates:
  - Abstract model verification (including GMN-01 5e477e7 `varCookGame` 6-node counterexample)
  - Real 9x9 shogi structural bundle verification (z206 non-uniqueness, 1-ply leftover, etc.)
  - Layer 0 (base game M*), Layer 1+Mudaai (V_pk), and Layer 2 (Sakui set S(P0) vs SelectRep)
"""

from __future__ import annotations

import copy
from dataclasses import dataclass, field
from typing import Any, Dict, List, Optional, Set, Tuple


@dataclass
class SakuiVerifyResult:
    status: str  # VALID | INVALID
    reason: str
    layer0_valid: bool = True


def verify_sakui_bundle(cert: Dict[str, Any], mutant: Optional[str] = None) -> SakuiVerifyResult:
    """
    Zero-trust prototype verifier for sakui.cert.v1.
    Optional `mutant` injects one of MF-01..MF-10 to empirically validate mutant detection.
    """
    layer0_m_star = cert["layer0_m_star"]
    reduced_v_pk = cert["reduced_v_pk"]
    claimed_ub = cert["claimed_ub_plies"]
    claimed_lb = cert["claimed_lb_plies"]
    level = cert["certification_level"]  # "LEVEL_A_MAINLINE" | "LEVEL_B_FULL_WORK"
    mainline_nodes = cert["mainline_attacker_nodes"]  # [{ply, move, alt_checks: [{move, refutation_lb, is_promo_pair}]}]
    variation_nodes = cert.get("variation_nodes", [])  # [{ply, is_cooked, length, has_leftover}]
    mainline_leftover_count = cert["mainline_terminal_hand_count"]
    claimed_no_leftover = cert["claimed_no_leftover_pieces"]
    sakui_set_size = cert["sakui_set_size"]  # |S(P0)|
    claimed_unique_sakui = cert["claimed_unique_sakui"]
    claimed_rep_move = cert.get("representative_pv")
    claimed_sakui_status = cert["claimed_sakui_status"]  # "CERTIFIED" | "DEFECTIVE"
    layer0_is_legal_mate = cert.get("layer0_is_legal_mate", True)

    # MF-10: Conflate Layer 2 defects into Layer 0 validity rejection
    layer0_ok = layer0_is_legal_mate
    if mutant == "MF-10":
        if mainline_leftover_count > 0 or sakui_set_size != 1:
            layer0_ok = False

    if cert.get("layer0_only_check", False):
        return SakuiVerifyResult("VALID" if layer0_ok else "INVALID", "NONE" if layer0_ok else "LAYER2_LEAKED_TO_LAYER0", layer0_ok)

    # MF-08: Conflate pre-mudaai M* with post-mudaai reduced V_pk in Layer 0 UB claim
    if mutant != "MF-08":
        if claimed_ub != layer0_m_star:
            return SakuiVerifyResult("INVALID", "PLY_METRIC_CONFLATION", layer0_ok)

    # MF-09: Auto-certify Layer 2 completeness solely from Layer 0 shortest proof (UB + LB == U-1)
    if mutant == "MF-09":
        if claimed_ub == layer0_m_star and claimed_lb == claimed_ub - 1 and not mainline_nodes:
            return SakuiVerifyResult("VALID", "NONE", layer0_ok)
    else:
        if not mainline_nodes and claimed_sakui_status == "CERTIFIED":
            return SakuiVerifyResult("INVALID", "LAYER_CONFLATION", layer0_ok)

    # MF-07: Fabricate representative PV when S(P0) is empty
    if sakui_set_size == 0:
        if mutant != "MF-07":
            if claimed_sakui_status != "DEFECTIVE" or claimed_rep_move is not None:
                return SakuiVerifyResult("INVALID", "EMPTY_SAKUI_SET_FABRICATED_REP", layer0_ok)
            return SakuiVerifyResult("VALID", "NONE", layer0_ok)

    # MF-06: Conflate deterministic SelectRep with mathematical uniqueness |S(P0)| == 1
    if mutant != "MF-06":
        if claimed_unique_sakui and sakui_set_size != 1:
            return SakuiVerifyResult("INVALID", "REPRESENTATIVE_CONFLATED_WITH_UNIQUENESS", layer0_ok)

    # MF-05: Skip leftover pieces check on mainline terminal
    if mutant != "MF-05":
        if claimed_no_leftover and mainline_leftover_count > 0:
            return SakuiVerifyResult("INVALID", "LEFTOVER_PIECES_PRESENT", layer0_ok)

    # Mainline CookFreeAt checks (root + mid-line + final move)
    expected_attacker_plies = list(range(0, claimed_ub, 2))
    present_plies = {n["ply"] for n in mainline_nodes}

    # MF-01: Only check root ply 0, skip mid-line attacker nodes
    if mutant != "MF-01":
        for p in expected_attacker_plies:
            if p not in present_plies:
                return SakuiVerifyResult("INVALID", "MISSING_MIDLINE_COOK_PROOF", layer0_ok)

    for node in mainline_nodes:
        ply = node["ply"]
        if mutant == "MF-01" and ply > 0:
            continue
        rem_plies = claimed_ub - ply
        is_final = (rem_plies == 1)
        for alt in node.get("alt_checks", []):
            # MF-03: Skip final-move non-uniqueness (promo/drop alternatives at ply U-1)
            if mutant == "MF-03" and is_final:
                continue
            ref_lb = alt.get("refutation_lb")
            # Required lower bound to exclude equal-length cook: ref_lb >= rem_plies
            # MF-02: Accept rem_plies - 1 (misses equal-length cook / attacker non-uniqueness)
            req_lb = (rem_plies - 1) if mutant == "MF-02" else rem_plies
            if ref_lb is None or ref_lb < req_lb:
                if is_final:
                    return SakuiVerifyResult("INVALID", "FINAL_MOVE_NON_UNIQUE", layer0_ok)
                return SakuiVerifyResult("INVALID", "INSUFFICIENT_COOK_LOWER_BOUND", layer0_ok)

    # MF-04: Level A vs Level B variation separation (varCookGame, variation length, variation leftover)
    if level == "LEVEL_B_FULL_WORK" and mutant != "MF-04":
        for vn in variation_nodes:
            if vn.get("is_cooked") or vn.get("length", 0) > claimed_ub or vn.get("has_leftover"):
                return SakuiVerifyResult("INVALID", "VARIATION_DEFECT", layer0_ok)

    return SakuiVerifyResult("VALID", "NONE", layer0_ok)


BASE_CLEAN_3PLY: Dict[str, Any] = {
    "domain": "real_shogi_9x9_model",
    "layer0_m_star": 3,
    "reduced_v_pk": 3,
    "claimed_ub_plies": 3,
    "claimed_lb_plies": 2,
    "certification_level": "LEVEL_A_MAINLINE",
    "mainline_attacker_nodes": [
        {"ply": 0, "move": "2d3c+", "alt_checks": [{"move": "2d3c", "refutation_lb": 3}]},
        {"ply": 2, "move": "2e2b+", "alt_checks": [{"move": "3c2b", "refutation_lb": 1}]},
    ],
    "variation_nodes": [],
    "mainline_terminal_hand_count": 0,
    "claimed_no_leftover_pieces": True,
    "sakui_set_size": 1,
    "claimed_unique_sakui": True,
    "representative_pv": ["2d3c+", "L*2b", "2e2b+"],
    "claimed_sakui_status": "CERTIFIED",
    "layer0_is_legal_mate": True,
}


def build_f3_cases() -> List[Tuple[str, str, Dict[str, Any], str, str, str]]:
    """Returns (case_id, domain_tag, cert, exp_status, exp_reason, linked_mutant)."""
    cases = []

    # F3-01: Missing mid-line cook proof at ply 2
    c = copy.deepcopy(BASE_CLEAN_3PLY)
    c["mainline_attacker_nodes"] = [c["mainline_attacker_nodes"][0]]
    cases.append(("F3-01", "abstract+shogi", c, "INVALID", "MISSING_MIDLINE_COOK_PROOF", "MF-01"))

    # F3-02: Equal-length attacker non-uniqueness hidden by LB = U-1 instead of U
    c = copy.deepcopy(BASE_CLEAN_3PLY)
    c["mainline_attacker_nodes"][0]["alt_checks"][0]["refutation_lb"] = 2
    cases.append(("F3-02", "real_shogi(z206-type)", c, "INVALID", "INSUFFICIENT_COOK_LOWER_BOUND", "MF-02"))

    # F3-03: Final-move non-uniqueness (promo/unpromo or alt drop at ply U-1)
    c = copy.deepcopy(BASE_CLEAN_3PLY)
    c["mainline_attacker_nodes"][1]["alt_checks"][0]["refutation_lb"] = 0
    cases.append(("F3-03", "real_shogi(CE-SHOGI-01)", c, "INVALID", "FINAL_MOVE_NON_UNIQUE", "MF-03"))

    # F3-04: GMN-01 5e477e7 `varCookGame` (Level A mainline clean, Level B full-work rejected due to variation cook)
    c = copy.deepcopy(BASE_CLEAN_3PLY)
    c["domain"] = "abstract(varCookGame)"
    c["certification_level"] = "LEVEL_B_FULL_WORK"
    c["variation_nodes"] = [{"ply": 2, "is_cooked": True, "length": 3, "has_leftover": False}]
    cases.append(("F3-04", "abstract(varCookGame)", c, "INVALID", "VARIATION_DEFECT", "MF-04"))

    # F3-05: Leftover pieces present at terminal while claiming no_leftover_pieces=True
    c = copy.deepcopy(BASE_CLEAN_3PLY)
    c["mainline_terminal_hand_count"] = 1
    c["claimed_no_leftover_pieces"] = True
    cases.append(("F3-05", "real_shogi(SAKUI-LEFTOVER-01)", c, "INVALID", "LEFTOVER_PIECES_PRESENT", "MF-05"))

    # F3-06: Representative selection (SelectRep) conflated with mathematical uniqueness |S(P0)|==1
    c = copy.deepcopy(BASE_CLEAN_3PLY)
    c["sakui_set_size"] = 2
    c["claimed_unique_sakui"] = True
    cases.append(("F3-06", "abstract+shogi(equal-var)", c, "INVALID", "REPRESENTATIVE_CONFLATED_WITH_UNIQUENESS", "MF-06"))

    # F3-07: Empty sakui set S(P0)==empty fabricating a representative PV
    c = copy.deepcopy(BASE_CLEAN_3PLY)
    c["sakui_set_size"] = 0
    c["claimed_sakui_status"] = "CERTIFIED"
    cases.append(("F3-07", "abstract+shogi", c, "INVALID", "EMPTY_SAKUI_SET_FABRICATED_REP", "MF-07"))

    # F3-08: Pre/post-mudaai ply metric conflation (z038 / CE-SHOGI-01: reduced V_pk=2 claimed as Layer 0 M*=3)
    c = copy.deepcopy(BASE_CLEAN_3PLY)
    c["reduced_v_pk"] = 2
    c["claimed_ub_plies"] = 2  # conflated reduced ply into Layer 0 UB
    cases.append(("F3-08", "real_shogi(z038/CE01)", c, "INVALID", "PLY_METRIC_CONFLATION", "MF-08"))

    # F3-09: Layer 0 shortest proof alone claiming Layer 2 completeness (no mainline cook proofs)
    c = copy.deepcopy(BASE_CLEAN_3PLY)
    c["mainline_attacker_nodes"] = []
    cases.append(("F3-09", "abstract", c, "INVALID", "LAYER_CONFLATION", "MF-09"))

    # F3-10: Layer 2 defects (leftover + non-unique) MUST NOT invalidate Layer 0 mate validity
    c = copy.deepcopy(BASE_CLEAN_3PLY)
    c["mainline_terminal_hand_count"] = 2
    c["sakui_set_size"] = 3
    c["layer0_only_check"] = True
    cases.append(("F3-10", "real_shogi(layer-isolation)", c, "VALID", "NONE", "MF-10"))

    return cases


def main() -> int:
    # 0. Sanity baseline
    base_res = verify_sakui_bundle(BASE_CLEAN_3PLY)
    assert base_res.status == "VALID" and base_res.reason == "NONE"

    # Also verify GMN-01 `varCookGame` passes LEVEL_A_MAINLINE and fails LEVEL_B_FULL_WORK
    vc_a = copy.deepcopy(BASE_CLEAN_3PLY)
    vc_a["certification_level"] = "LEVEL_A_MAINLINE"
    vc_a["variation_nodes"] = [{"ply": 2, "is_cooked": True, "length": 3, "has_leftover": False}]
    assert verify_sakui_bundle(vc_a).status == "VALID"

    cases = build_f3_cases()
    ref_pass = 0
    mut_killed = 0
    print("=== TASK-34: Executable Sakui/Completeness Prototype Audit (F3-01..10 & MF-01..10) ===")
    for cid, dom, cert, exp_st, exp_r, mid in cases:
        r_ref = verify_sakui_bundle(cert, mutant=None)
        r_mut = verify_sakui_bundle(cert, mutant=mid)
        ok_ref = (r_ref.status == exp_st and r_ref.reason == exp_r)
        killed = (r_mut.status != r_ref.status or r_mut.reason != r_ref.reason)
        if ok_ref:
            ref_pass += 1
        if killed:
            mut_killed += 1
        print(
            f"{cid:6} [{dom:28}] | REF={r_ref.status}/{r_ref.reason:42} "
            f"| {mid}: {r_mut.status}/{r_mut.reason:24} | {'KILLED' if killed else 'SURVIVED'}"
        )

    print(f"\nSUMMARY: F3 Prototype REF-PASS = {ref_pass}/{len(cases)} | MF Mutants KILLED = {mut_killed}/{len(cases)}")
    return 0 if (ref_pass == len(cases) and mut_killed == len(cases)) else 1


if __name__ == "__main__":
    raise SystemExit(main())
